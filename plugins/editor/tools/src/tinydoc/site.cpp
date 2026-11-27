// tinydoc render / serve: the static site. The cooked DocDatabase files of
// a config's build are the only input; every page is the same Markdown the
// editor's Help panel shows (assetio::doc's PageMarkdown / IndexMarkdown /
// HomeMarkdown), parsed by the same parser (Wisp/Doc/Markdown.h) and
// written as HTML into the committed shell (site/template.html, style.css,
// search.js), code coloured by the editor's LuauTokenizer. A doc link that
// resolves nowhere is an error (exit 1).

#include "site.h"

#include "assetio/DocModel.h"
#include "Wisp/Code/Tokenizer.h"
#include "Wisp/Doc/Markdown.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace tinydoc {

	namespace {

		std::string ReadText(const fs::path& path)
		{
			std::ifstream in(path, std::ios::binary);
			std::stringstream ss;
			ss << in.rdbuf();
			return ss.str();
		}

		bool WriteText(const fs::path& path, const std::string& text)
		{
			std::error_code ec;
			fs::create_directories(path.parent_path(), ec);
			std::ofstream out(path, std::ios::binary);
			out << text;
			return (bool)out;
		}

		std::string Escape(std::string_view text)
		{
			std::string out;
			out.reserve(text.size());
			for (char c : text)
			{
				switch (c)
				{
				case '&': out += "&amp;"; break;
				case '<': out += "&lt;"; break;
				case '>': out += "&gt;"; break;
				case '"': out += "&quot;"; break;
				default: out += c; break;
				}
			}
			return out;
		}

		std::string JsonString(std::string_view text)
		{
			std::string out = "\"";
			for (char c : text)
			{
				switch (c)
				{
				case '"': out += "\\\""; break;
				case '\\': out += "\\\\"; break;
				case '\n': out += "\\n"; break;
				case '\t': out += "\\t"; break;
				default:
					if ((unsigned char)c < 0x20)
					{
						char buf[8];
						std::snprintf(buf, sizeof(buf), "\\u%04x", c);
						out += buf;
					}
					else
						out += c;
				}
			}
			return out + "\"";
		}

		const char* TokenClass(wisp::code::TokenKind kind)
		{
			using K = wisp::code::TokenKind;
			switch (kind)
			{
			case K::Keyword: return "tk-keyword";
			case K::Literal: return "tk-literal";
			case K::Number: return "tk-number";
			case K::String: return "tk-string";
			case K::Comment: return "tk-comment";
			case K::Operator: return "tk-operator";
			case K::Function: return "tk-function";
			case K::Global: return "tk-global";
			default: return nullptr;
			}
		}

		struct Site
		{
			assetio::doc::Database Db;
			std::vector<assetio::doc::Section> Sections;
			std::string Footer;
			std::vector<std::string> Errors;
			std::string CurrentPage; // the page being rendered (its errors)
			std::string Root;        // "../" per folder level of the current page

			std::string Href(const std::string& id) const { return Root + assetio::doc::SitePath(id); }

			bool Resolves(const std::string& id) const
			{
				if (id == "home" || Db.Find(id))
					return true;
				for (const auto& page : assetio::doc::IndexPages())
					if (page.Id == id)
						return true;
				return false;
			}

			std::string LabelOf(const std::string& id) const
			{
				if (id == "home")
					return "Home";
				for (const auto& page : assetio::doc::IndexPages())
					if (page.Id == id)
						return page.Title;
				const assetio::doc::Entry* e = Db.Find(id);
				return e ? assetio::doc::DisplayName(*e) : id;
			}

			std::string Inlines(const std::vector<wisp::doc::Inline>& inlines)
			{
				std::string out;
				for (const wisp::doc::Inline& in : inlines)
				{
					using K = wisp::doc::InlineKind;
					switch (in.Kind)
					{
					case K::Text: out += Escape(in.Text); break;
					case K::Emphasis: out += "<em>" + Inlines(in.Children) + "</em>"; break;
					case K::Strong: out += "<strong>" + Inlines(in.Children) + "</strong>"; break;
					case K::Code: out += "<code>" + Escape(in.Text) + "</code>"; break;
					case K::Link: out += "<a href=\"" + Escape(in.Target) + "\">" + Inlines(in.Children) + "</a>"; break;
					case K::Image: out += "<img src=\"" + Escape(in.Target) + "\" alt=\"" + Escape(in.Text) + "\">"; break;
					case K::DocLink:
					{
						const std::string label = in.Text.empty() ? LabelOf(in.Target) : in.Text;
						if (Resolves(in.Target))
							out += "<a href=\"" + Escape(Href(in.Target)) + "\">" + Escape(label) + "</a>";
						else
						{
							Errors.push_back(CurrentPage + ": the link [[" + in.Target + "]] names no doc entry");
							out += "<a class=\"dead\" title=\"no such page\">" + Escape(label) + "</a>";
						}
						break;
					}
					}
				}
				return out;
			}

			std::string Code(const wisp::doc::Block& block)
			{
				std::unique_ptr<wisp::code::ITokenizer> tokenizer;
				if (block.Info == "cluau")
					tokenizer = std::make_unique<wisp::code::LuauTokenizer>(std::unordered_set<std::string>{}, wisp::code::LuauSyntax::Cluau);
				else if (block.Info == "luau" || block.Info == "lua")
					tokenizer = std::make_unique<wisp::code::LuauTokenizer>();
				std::string out = "<pre><code" + (block.Info.empty() ? std::string() : " class=\"language-" + Escape(block.Info) + "\"") + ">";
				uint32_t state = 0;
				std::vector<wisp::code::Token> tokens;
				size_t at = 0;
				while (at <= block.Text.size())
				{
					const size_t nl = block.Text.find('\n', at);
					const std::string line = block.Text.substr(at, nl == std::string::npos ? std::string::npos : nl - at);
					if (tokenizer)
					{
						tokens.clear();
						state = tokenizer->TokenizeLine(line, state, tokens);
						int col = 0;
						for (const wisp::code::Token& t : tokens)
						{
							out += Escape(line.substr(col, t.Start - col));
							const char* cls = TokenClass(t.Kind);
							const std::string text = Escape(line.substr(t.Start, t.Length));
							out += cls ? "<span class=\"" + std::string(cls) + "\">" + text + "</span>" : text;
							col = t.Start + t.Length;
						}
						out += Escape(line.substr(std::min<size_t>(col, line.size())));
					}
					else
						out += Escape(line);
					if (nl == std::string::npos)
						break;
					out += "\n";
					at = nl + 1;
				}
				return out + "</code></pre>\n";
			}

			std::string Blocks(const std::vector<wisp::doc::Block>& blocks, bool tight = false)
			{
				std::string out;
				for (const wisp::doc::Block& b : blocks)
				{
					using K = wisp::doc::BlockKind;
					switch (b.Kind)
					{
					case K::Heading:
					{
						const int level = std::clamp(b.Level, 1, 6);
						const std::string tag = "h" + std::to_string(level);
						out += "<" + tag + " id=\"" + wisp::doc::Slug(wisp::doc::PlainText(b.Inlines)) + "\">" + Inlines(b.Inlines) + "</" + tag + ">\n";
						break;
					}
					case K::Paragraph:
						out += tight ? Inlines(b.Inlines) + "\n" : "<p>" + Inlines(b.Inlines) + "</p>\n";
						break;
					case K::Code: out += Code(b); break;
					case K::Rule: out += "<hr>\n"; break;
					case K::List:
					{
						const std::string tag = b.Ordered ? "ol" : "ul";
						out += "<" + tag + (b.Ordered && b.Start != 1 ? " start=\"" + std::to_string(b.Start) + "\"" : std::string()) + ">\n";
						for (const wisp::doc::Block& item : b.Children)
							out += "<li>" + Blocks(item.Children, b.Tight) + "</li>\n";
						out += "</" + tag + ">\n";
						break;
					}
					case K::ListItem: out += Blocks(b.Children, tight); break;
					case K::Quote:
						if (b.Info.empty())
							out += "<blockquote>\n" + Blocks(b.Children) + "</blockquote>\n";
						else
						{
							std::string title = b.Info;
							title[0] = (char)std::toupper((unsigned char)title[0]);
							out += "<div class=\"callout " + Escape(b.Info) + "\"><div class=\"title\">" + Escape(title) + "</div>\n" + Blocks(b.Children) + "</div>\n";
						}
						break;
					case K::Table:
					{
						out += "<div class=\"table-wrap\"><table>\n";
						for (size_t r = 0; r < b.Rows.size(); r++)
						{
							out += "<tr>";
							for (size_t c = 0; c < b.Rows[r].size(); c++)
							{
								const char* align = c < b.Aligns.size() && b.Aligns[c] == wisp::doc::Align::Right ? " style=\"text-align:right\""
									: c < b.Aligns.size() && b.Aligns[c] == wisp::doc::Align::Centre ? " style=\"text-align:center\"" : "";
								const char* tag = r == 0 ? "th" : "td";
								out += std::string("<") + tag + align + ">" + Inlines(b.Rows[r][c]) + "</" + tag + ">";
							}
							out += "</tr>\n";
						}
						out += "</table></div>\n";
						break;
					}
					}
				}
				return out;
			}

			std::string Sidebar(const std::string& current)
			{
				std::string out;
				auto link = [&](const std::string& id, const std::string& label) {
					out += "    <a href=\"" + Escape(Href(id)) + "\"" + (id == current ? " class=\"current\"" : "") + ">" + Escape(label) + "</a>\n";
				};
				for (const assetio::doc::Section& section : Sections)
				{
					const auto pages = assetio::doc::SectionPages(Db, section.Id);
					if (pages.empty())
						continue;
					out += "    <h2>" + Escape(section.Title) + "</h2>\n";
					for (const assetio::doc::Entry* page : pages)
						link(page->Id, page->Name);
				}
				out += "    <h2>Reference</h2>\n";
				for (const auto& page : assetio::doc::IndexPages())
					link(page.Id, page.Title);
				return out;
			}
		};

		void ReplaceAll(std::string& text, const std::string& from, const std::string& to)
		{
			for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
				text.replace(at, from.size(), to);
		}

		std::string RootFor(const std::string& sitePath)
		{
			std::string root;
			for (char c : sitePath)
				if (c == '/')
					root += "../";
			return root;
		}

		std::string Arg(const std::vector<std::string>& args, const std::string& flag, const std::string& fallback)
		{
			for (size_t i = 0; i + 1 < args.size(); i++)
				if (args[i] == flag)
					return args[i + 1];
			return fallback;
		}

	} // namespace

	int Render(const std::vector<std::string>& args)
	{
		const std::string config = Arg(args, "--config", "linux-dev");
		const fs::path root = fs::current_path();
		const fs::path assets = root / ".kiln/out" / config / "assets";
		const fs::path out = Arg(args, "--out", (root / ".kiln/out" / config / "docs/site").string());
		const fs::path shell = root / "plugins/editor/tools/src/tinydoc/site";

		Site site;
		std::vector<fs::path> databases;
		std::error_code ec;
		for (auto it = fs::recursive_directory_iterator(assets, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
			if (it->is_regular_file(ec) && it->path().filename().string().ends_with(".docdb.ctasset"))
				databases.push_back(it->path());
		std::sort(databases.begin(), databases.end());
		if (databases.empty())
		{
			std::fprintf(stderr, "tinydoc render: no doc databases under %s (build the editor: kiln build tinyeditor)\n", assets.string().c_str());
			return 2;
		}
		std::string build;
		for (const fs::path& path : databases)
		{
			const std::string bytes = ReadText(path);
			assetio::doc::DatabaseFile file;
			std::string error;
			if (!assetio::doc::LoadDatabaseAsset(std::vector<uint8_t>(bytes.begin(), bytes.end()), file, error))
			{
				std::fprintf(stderr, "tinydoc render: %s: %s\n", path.string().c_str(), error.c_str());
				return 1;
			}
			if (site.Sections.empty())
				site.Sections = file.Sections;
			if (build.empty())
				build = file.Build;
			site.Db.Add(std::move(file.Entries));
		}
		std::sort(site.Sections.begin(), site.Sections.end(), [](const auto& a, const auto& b) { return a.Order < b.Order; });
		site.Footer = "TinyEngine documentation" + (build.empty() ? std::string() : " · build " + Escape(build)) + " · " +
			std::to_string(site.Db.All().size()) + " entries · the editor's Help panel shows the same pages.";

		const std::string shellHtml = ReadText(shell / "template.html");
		if (shellHtml.empty())
		{
			std::fprintf(stderr, "tinydoc render: the site shell is missing (%s)\n", (shell / "template.html").string().c_str());
			return 2;
		}
		fs::remove_all(out, ec);
		fs::create_directories(out, ec);

		size_t pages = 0;
		auto emit = [&](const std::string& id, const std::string& title, const std::string& markdown) {
			const std::string path = assetio::doc::SitePath(id);
			site.CurrentPage = id;
			site.Root = RootFor(path);
			const wisp::doc::Document doc = wisp::doc::Parse(markdown);
			std::string html = shellHtml;
			ReplaceAll(html, "{{title}}", Escape(title));
			ReplaceAll(html, "{{root}}", site.Root);
			ReplaceAll(html, "{{sidebar}}", site.Sidebar(id));
			ReplaceAll(html, "{{content}}", "<article>\n" + site.Blocks(doc.Blocks) + "</article>");
			ReplaceAll(html, "{{footer}}", site.Footer);
			if (!WriteText(out / path, html))
				site.Errors.push_back(id + ": cannot write " + (out / path).string());
			pages++;
		};

		emit("home", "Home", assetio::doc::HomeMarkdown(site.Db, site.Sections,
			"The manual and the reference of the engine, the editor and the script API. The editor's Help panel (F1) shows the same pages."));
		for (const auto& page : assetio::doc::IndexPages())
			emit(page.Id, page.Title, assetio::doc::IndexMarkdown(page.Id, site.Db));
		std::string search = "[\n";
		bool first = true;
		for (const assetio::doc::Entry& e : site.Db.All())
		{
			std::string md = assetio::doc::PageMarkdown(e, site.Db);
			const auto backlinks = site.Db.Backlinks(e.Id);
			if (!backlinks.empty() && e.Kind != "type")
			{
				md += "## Linked from\n\n";
				for (size_t i = 0; i < backlinks.size() && i < 20; i++)
					md += "- [[" + backlinks[i]->Id + "]]\n";
			}
			emit(e.Id, assetio::doc::DisplayName(e), md);
			search += std::string(first ? "" : ",\n") + "{\"i\":" + JsonString(e.Id) + ",\"n\":" + JsonString(e.Name) + ",\"d\":" +
				JsonString(assetio::doc::DisplayName(e)) + ",\"c\":" + JsonString(e.Kind) + ",\"k\":" + JsonString(assetio::doc::KindLabel(e)) +
				",\"b\":" + JsonString(e.Brief) + ",\"p\":" + JsonString(assetio::doc::SitePath(e.Id)) + "}";
			first = false;
		}
		search += "\n]\n";
		WriteText(out / "search.json", search);

		// The shell's static files and the fonts (the repo's own).
		for (const char* file : { "style.css", "search.js" })
			fs::copy_file(shell / file, out / file, fs::copy_options::overwrite_existing, ec);
		fs::create_directories(out / "fonts", ec);
		const fs::path fonts = root / "plugins/engine/engine/content/fonts";
		for (const char* font : { "jetbrains/JetBrainsMono-Regular.ttf", "jetbrains/JetBrainsMono-Medium.ttf",
				 "jetbrains/JetBrainsMono-SemiBold.ttf", "jetbrains/LICENSE.txt" })
		{
			const fs::path from = fonts / font;
			const fs::path to = out / "fonts" / (std::string(font).ends_with("LICENSE.txt") ? std::string("JetBrainsMono-LICENSE.txt") : from.filename().string());
			fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
		}

		std::sort(site.Errors.begin(), site.Errors.end());
		site.Errors.erase(std::unique(site.Errors.begin(), site.Errors.end()), site.Errors.end());
		for (const std::string& e : site.Errors)
			std::fprintf(stderr, "%s\n", e.c_str());
		std::printf("tinydoc render: %zu page(s), %zu database(s) -> %s%s\n", pages, databases.size(), out.string().c_str(),
			site.Errors.empty() ? "" : (" - " + std::to_string(site.Errors.size()) + " dead link(s)").c_str());
		if (!site.Errors.empty())
			return 1;
		// `--serve [--port N]`: serve what was just rendered.
		if (std::find(args.begin(), args.end(), "--serve") != args.end())
		{
			std::fflush(stdout);
			return Serve({ "--dir", out.string(), "--port", Arg(args, "--port", "8040") });
		}
		return 0;
	}

	int Serve(const std::vector<std::string>& args)
	{
		const fs::path dir = fs::absolute(Arg(args, "--dir", ".kiln/out/linux-dev/docs/site"));
		const int port = std::atoi(Arg(args, "--port", "8040").c_str());
		if (!fs::is_regular_file(dir / "index.html"))
		{
			std::fprintf(stderr, "tinydoc serve: %s has no index.html (run tinydoc render first)\n", dir.string().c_str());
			return 2;
		}
		const int server = socket(AF_INET, SOCK_STREAM, 0);
		int yes = 1;
		setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
		sockaddr_in addr{};
		addr.sin_family = AF_INET;
		addr.sin_port = htons((uint16_t)port);
		addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // localhost only
		if (server < 0 || bind(server, (sockaddr*)&addr, sizeof(addr)) != 0 || listen(server, 16) != 0)
		{
			std::fprintf(stderr, "tinydoc serve: cannot listen on 127.0.0.1:%d (%s)\n", port, std::strerror(errno));
			return 1;
		}
		std::printf("tinydoc serve: http://127.0.0.1:%d/ (Ctrl+C stops)\n", port);
		std::fflush(stdout);
		const std::map<std::string, std::string> types = { { ".html", "text/html; charset=utf-8" }, { ".css", "text/css" },
			{ ".js", "text/javascript" }, { ".json", "application/json" }, { ".ttf", "font/ttf" }, { ".png", "image/png" },
			{ ".svg", "image/svg+xml" }, { ".txt", "text/plain; charset=utf-8" } };
		for (;;)
		{
			const int client = accept(server, nullptr, nullptr);
			if (client < 0)
				continue;
			char buffer[4096];
			const ssize_t n = recv(client, buffer, sizeof(buffer) - 1, 0);
			std::string request(buffer, n > 0 ? (size_t)n : 0);
			std::string path = "/";
			if (request.rfind("GET ", 0) == 0)
				path = request.substr(4, request.find(' ', 4) - 4);
			if (const size_t q = path.find_first_of("?#"); q != std::string::npos)
				path.resize(q);
			// Decode %XX; refuse a path that climbs out of the site.
			std::string decoded;
			for (size_t i = 0; i < path.size(); i++)
				if (path[i] == '%' && i + 2 < path.size())
				{
					decoded += (char)std::strtol(path.substr(i + 1, 2).c_str(), nullptr, 16);
					i += 2;
				}
				else
					decoded += path[i];
			if (decoded.empty() || decoded.back() == '/')
				decoded += "index.html";
			const fs::path file = (dir / decoded.substr(1)).lexically_normal();
			std::string status = "200 OK", body, type = "text/plain";
			const std::string rel = file.lexically_relative(dir).generic_string();
			if (rel.empty() || rel.rfind("..", 0) == 0 || !fs::is_regular_file(file))
			{
				status = "404 Not Found";
				body = "not found\n";
			}
			else
			{
				body = ReadText(file);
				if (auto it = types.find(file.extension().string()); it != types.end())
					type = it->second;
			}
			const std::string head = "HTTP/1.1 " + status + "\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string(body.size()) +
				"\r\nConnection: close\r\n\r\n";
			send(client, head.data(), head.size(), MSG_NOSIGNAL);
			send(client, body.data(), body.size(), MSG_NOSIGNAL);
			close(client);
		}
	}

} // namespace tinydoc
