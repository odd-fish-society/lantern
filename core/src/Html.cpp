// The site's HTML: every page is the Markdown the doc model generates (the
// same a help panel shows), parsed by the one parser and written as the
// body of the site's page. The output is byte-stable: a site rendered twice
// from the same databases is the same tree.

#include "lantern/Html.h"

#include "lantern/Code.h"

#include <algorithm>
#include <cctype>

namespace lantern::html {

	namespace {

		// `/images/x.png`: a path from the site's root (not `//host/...`).
		bool IsSiteRooted(std::string_view target)
		{
			return target.size() > 1 && target[0] == '/' && target[1] != '/';
		}

		// A Markdown export's base with `{project}` made the project's folder.
		std::string BaseFor(std::string_view base, const std::string& folder)
		{
			std::string out(base);
			for (size_t at = out.find("{project}"); at != std::string::npos; at = out.find("{project}", at + folder.size()))
				out.replace(at, 9, folder);
			return out;
		}

	} // namespace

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

	std::string RootFor(std::string_view sitePath)
	{
		std::string root;
		for (char c : sitePath)
			if (c == '/')
				root += "../";
		return root;
	}

	HighlighterFor CodeHighlighter()
	{
		return [](std::string_view info) -> LineHighlighter {
			std::shared_ptr<const code::ITokenizer> tokenizer = code::TokenizerFor(info);
			if (!tokenizer)
				return {};
			return [tokenizer, tokens = std::vector<code::Token>()](std::string_view line, uint32_t state, std::vector<Span>& spans) mutable {
				tokens.clear();
				const uint32_t next = tokenizer->TokenizeLine(line, state, tokens);
				for (const code::Token& t : tokens)
				{
					const char* cls = code::TokenClass(t.Kind);
					spans.push_back({ t.Start, t.Length, cls ? std::string_view(cls) : std::string_view() });
				}
				return next;
			};
		};
	}

	Renderer::Renderer(const doc::Database& db, HighlighterFor highlight)
		: m_Db(db)
		, m_Highlight(std::move(highlight))
	{
	}

	void Renderer::BeginPage(std::string_view id)
	{
		m_CurrentPage = std::string(id);
		m_Files.clear();
		m_Root = RootFor(doc::SitePath(id, m_Db));
		// Links on the page resolve in its project first.
		if (const doc::Entry* e = m_Db.Find(id))
			m_Project = e->Project;
		else
		{
			const std::string_view project = doc::SplitProject(id).first;
			m_Project = project.empty() ? m_Db.DefaultProject() : std::string(project);
		}
	}

	std::string Renderer::Target(std::string_view id) const
	{
		if (const doc::Entry* e = m_Db.Resolve(id, m_Project))
			return e->Id;
		// An index page or a home page of the page's project, written
		// without the project.
		if (doc::SplitProject(id).first.empty() && m_Project != m_Db.DefaultProject())
		{
			const std::string qualified = doc::Qualify(m_Project, id);
			if (id == "home" || m_Db.FindIndex(qualified))
				return qualified;
		}
		return std::string(id);
	}

	std::string Renderer::Href(std::string_view target) const
	{
		const auto [id, anchor] = md::SplitAnchor(target);
		return m_Root + doc::SitePath(Target(id), m_Db) + (anchor.empty() ? std::string() : "#" + std::string(anchor));
	}

	bool Renderer::Resolves(std::string_view target) const
	{
		const std::string id = Target(md::SplitAnchor(target).first);
		if (const auto [project, local] = doc::SplitProject(id); local == "home")
			return project.empty() || m_Db.HasProject(project);
		if (m_Db.Find(id))
			return true;
		return m_Db.FindIndex(id) != nullptr;
	}

	std::string Renderer::LabelOf(std::string_view target) const
	{
		const std::string id = Target(md::SplitAnchor(target).first);
		if (doc::SplitProject(id).second == "home")
			return "Home";
		if (const doc::IndexPage* page = m_Db.FindIndex(id))
			return page->Title;
		const doc::Entry* e = m_Db.Find(id);
		return e ? doc::DisplayName(*e, m_Db) : std::string(md::SplitAnchor(target).first);
	}

	std::string Renderer::Inlines(const std::vector<md::Inline>& inlines)
	{
		std::string out;
		for (const md::Inline& in : inlines)
		{
			using K = md::InlineKind;
			switch (in.Kind)
			{
			case K::Text: out += Escape(in.Text); break;
			case K::Emphasis: out += "<em>" + Inlines(in.Children) + "</em>"; break;
			case K::Strong: out += "<strong>" + Inlines(in.Children) + "</strong>"; break;
			case K::Code: out += "<code>" + Escape(in.Text) + "</code>"; break;
			case K::Link:
				if (md::IsSafeUrl(in.Target))
				{
					// `/path`: a file at the site's root, from the page's folder.
					if (IsSiteRooted(in.Target))
						m_Files.push_back(std::string(md::SplitAnchor(in.Target).first.substr(1)));
					const std::string href = IsSiteRooted(in.Target) ? m_Root + in.Target.substr(1) : LinkHref(in.Target, {});
					out += "<a href=\"" + Escape(href) + "\">" + Inlines(in.Children) + "</a>";
				}
				else
				{
					m_Errors.push_back(m_CurrentPage + ": the link target " + in.Target + " is not a path or an http(s), mailto or ftp url");
					out += Inlines(in.Children);
				}
				break;
			case K::Image:
				if (md::IsSafeUrl(in.Target))
				{
					// `/path`: the site's root, from the page's folder.
					if (IsSiteRooted(in.Target))
						m_Files.push_back(in.Target.substr(1));
					const std::string src = IsSiteRooted(in.Target) ? m_Root + in.Target.substr(1) : in.Target;
					out += "<img src=\"" + Escape(src) + "\" alt=\"" + Escape(in.Text) + "\" loading=\"lazy\">";
				}
				else
				{
					m_Errors.push_back(m_CurrentPage + ": the image source " + in.Target + " is not a path or an http(s) url");
					out += Escape(in.Text);
				}
				break;
			case K::DocLink:
			{
				const std::string label = in.Text.empty() ? LabelOf(in.Target) : in.Text;
				const auto [id, anchor] = md::SplitAnchor(in.Target);
				if (!Resolves(id))
				{
					m_Errors.push_back(m_CurrentPage + ": the link [[" + in.Target + "]] names no doc entry");
					out += "<a class=\"dead\" title=\"no such page\">" + Escape(label) + "</a>";
				}
				else if (!anchor.empty() && m_Anchors && !HasAnchor(Target(id), anchor))
				{
					m_Errors.push_back(m_CurrentPage + ": the link [[" + in.Target + "]] names no heading of its page");
					out += "<a href=\"" + Escape(Href(id)) + "\">" + Escape(label) + "</a>";
				}
				else
					out += "<a href=\"" + Escape(Href(in.Target)) + "\">" + Escape(label) + "</a>";
				break;
			}
			}
		}
		return out;
	}

	std::string Renderer::Code(const md::Block& block)
	{
		const LineHighlighter highlight = m_Highlight ? m_Highlight(block.Info) : LineHighlighter();
		std::string out = "<pre><code" + (block.Info.empty() ? std::string() : " class=\"language-" + Escape(block.Info) + "\"") + ">";
		uint32_t state = 0;
		std::vector<Span> spans;
		size_t at = 0;
		while (at <= block.Text.size())
		{
			const size_t nl = block.Text.find('\n', at);
			const std::string line = block.Text.substr(at, nl == std::string::npos ? std::string::npos : nl - at);
			if (highlight)
			{
				spans.clear();
				state = highlight(line, state, spans);
				// A highlighter's runs are clamped to the line, and a run that
				// starts before the previous one ended is skipped: every byte
				// of the line is written once, whatever the highlighter says.
				size_t col = 0;
				for (const Span& s : spans)
				{
					if (s.Start < 0 || s.Length <= 0 || (size_t)s.Start < col || (size_t)s.Start >= line.size())
						continue;
					const size_t start = (size_t)s.Start;
					const size_t length = std::min((size_t)s.Length, line.size() - start);
					out += Escape(std::string_view(line).substr(col, start - col));
					const std::string text = Escape(std::string_view(line).substr(start, length));
					out += !s.Class.empty() ? "<span class=\"" + std::string(s.Class) + "\">" + text + "</span>" : text;
					col = start + length;
				}
				out += Escape(std::string_view(line).substr(col));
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

	std::string Renderer::Blocks(std::span<const md::Block> blocks, bool tight)
	{
		std::string out;
		for (const md::Block& b : blocks)
		{
			using K = md::BlockKind;
			switch (b.Kind)
			{
			case K::Heading:
			{
				const int level = std::clamp(b.Level, 1, 6);
				const std::string tag = "h" + std::to_string(level);
				const std::string anchor = b.Anchor.empty() ? md::Slug(md::PlainText(b.Inlines)) : b.Anchor;
				out += "<" + tag + " id=\"" + Escape(anchor) + "\">" + Inlines(b.Inlines) + "</" + tag + ">\n";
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
				for (const md::Block& item : b.Children)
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
					std::string title = b.Text;
					if (title.empty())
					{
						title = b.Info;
						title[0] = (char)std::toupper((unsigned char)title[0]);
					}
					if (b.Level > 0) // a fold: open (1) or closed (2)
						out += "<details class=\"callout " + Escape(b.Info) + "\"" + (b.Level == 1 ? " open" : "") + "><summary class=\"title\">"
							+ Escape(title) + "</summary>\n" + Blocks(b.Children) + "</details>\n";
					else
						out += "<div class=\"callout " + Escape(b.Info) + "\"><div class=\"title\">" + Escape(title) + "</div>\n" + Blocks(b.Children) + "</div>\n";
				}
				break;
			case K::Table:
			{
				// The header row in <thead>, the rest in <tbody>: the site's
				// table filter reads the body's rows only. A header of empty
				// cells (a table of names and values, which Markdown cannot
				// write without one) is left out.
				bool blankHead = !b.Rows.empty();
				for (size_t c = 0; blankHead && c < b.Rows[0].size(); c++)
					blankHead = Inlines(b.Rows[0][c]).empty();
				out += "<div class=\"table-wrap\"><table>\n";
				for (size_t r = blankHead ? 1 : 0; r < b.Rows.size(); r++)
				{
					if (r == 0)
						out += "<thead>";
					else if (r == 1)
						out += "<tbody>\n";
					out += "<tr>";
					for (size_t c = 0; c < b.Rows[r].size(); c++)
					{
						const char* align = c < b.Aligns.size() && b.Aligns[c] == md::Align::Right ? " style=\"text-align:right\""
							: c < b.Aligns.size() && b.Aligns[c] == md::Align::Centre ? " style=\"text-align:center\"" : "";
						const char* tag = r == 0 ? "th" : "td";
						out += std::string("<") + tag + align + ">" + Inlines(b.Rows[r][c]) + "</" + tag + ">";
					}
					out += r == 0 ? "</tr></thead>\n" : "</tr>\n";
				}
				out += b.Rows.size() > 1 ? "</tbody></table></div>\n" : "</table></div>\n";
				break;
			}
			}
		}
		return out;
	}

	std::string Renderer::Page(std::string_view markdown)
	{
		const md::Document doc = md::Parse(markdown);
		for (const md::Diagnostic& d : doc.Diagnostics)
			m_Errors.push_back(m_CurrentPage + ":" + std::to_string(d.Line) + ": " + d.Message);
		const auto picture = [](const md::Block& b) {
			return b.Kind == md::BlockKind::Paragraph && b.Inlines.size() == 1 && b.Inlines[0].Kind == md::InlineKind::Image;
		};
		std::string out;
		std::vector<int> open; // the levels of the pictured sections open, innermost last
		const std::vector<md::Block>& blocks = doc.Blocks;
		for (size_t i = 0; i < blocks.size(); i++)
		{
			if (blocks[i].Kind == md::BlockKind::Heading)
			{
				while (!open.empty() && open.back() >= blocks[i].Level)
				{
					out += "</section>\n";
					open.pop_back();
				}
				if (blocks[i].Level >= 2 && i + 1 < blocks.size() && picture(blocks[i + 1]))
				{
					out += "<section class=\"pictured\">\n";
					open.push_back(blocks[i].Level);
				}
			}
			out += Blocks(std::span(blocks).subspan(i, 1));
		}
		for (size_t n = open.size(); n > 0; n--)
			out += "</section>\n";
		return out;
	}

	std::string Renderer::LinkHref(std::string_view target, std::string_view base)
	{
		const auto [file, anchor] = md::SplitAnchor(target);
		if (file.empty())
		{
			// An in-page link: the page's own headings. Only an entry's page
			// is checked - a home or index page shows other pages' briefs.
			if (!anchor.empty() && m_Anchors && m_Db.Find(m_CurrentPage) && !HasAnchor(m_CurrentPage, anchor))
				m_Errors.push_back(m_CurrentPage + ": the link " + std::string(target) + " names no heading of this page");
			return std::string(target);
		}
		if (!doc::IsRelativePageLink(target))
			return std::string(target);
		const doc::Entry* from = m_Db.Find(m_CurrentPage);
		if (!from)
			return std::string(target);
		const std::string resolved = doc::RelativePageTarget(*from, target, m_Db);
		if (resolved.empty())
		{
			m_Errors.push_back(m_CurrentPage + ": the link " + std::string(target) + " names no manual page's source file");
			return std::string(target);
		}
		const std::string_view id = md::SplitAnchor(resolved).first;
		std::string href = resolved;
		if (!anchor.empty() && m_Anchors && !HasAnchor(id, anchor))
		{
			m_Errors.push_back(m_CurrentPage + ": the link " + std::string(target) + " names no heading of its page");
			href = std::string(id);
		}
		return base.empty() ? Href(href) : AbsoluteHref(href, base);
	}

	std::string Renderer::AbsoluteHref(std::string_view target, std::string_view base) const
	{
		const auto [id, anchor] = md::SplitAnchor(target);
		const doc::PagePlace place = doc::PagePath(Target(id), m_Db);
		return BaseFor(base, place.Folder) + place.Path + (anchor.empty() ? std::string() : "#" + std::string(anchor));
	}

	namespace {

		md::Inline TextInline(std::string text)
		{
			md::Inline out;
			out.Text = std::move(text);
			return out;
		}

	} // namespace

	void Renderer::ResolveForGfm(std::vector<md::Inline>& inlines, std::string_view base)
	{
		std::vector<md::Inline> out;
		out.reserve(inlines.size());
		for (md::Inline& in : inlines)
		{
			using K = md::InlineKind;
			ResolveForGfm(in.Children, base);
			if (in.Kind == K::Link && !md::IsSafeUrl(in.Target))
			{
				m_Errors.push_back(m_CurrentPage + ": the link target " + in.Target + " is not a path or an http(s), mailto or ftp url");
				for (md::Inline& child : in.Children)
					out.push_back(std::move(child));
				continue;
			}
			if (in.Kind == K::Image && !md::IsSafeUrl(in.Target))
			{
				m_Errors.push_back(m_CurrentPage + ": the image source " + in.Target + " is not a path or an http(s) url");
				out.push_back(TextInline(in.Text));
				continue;
			}
			// A site-rooted picture or file (`/images/x.png`) under the project's
			// base. (The page's own project's folder: its files are exported with
			// it.) Asked before LinkHref, whose doc links are site-rooted too.
			const bool rooted = (in.Kind == K::Image || in.Kind == K::Link) && IsSiteRooted(in.Target);
			if (in.Kind == K::Link && !rooted)
				in.Target = LinkHref(in.Target, base);
			if (rooted)
			{
				m_Files.push_back(std::string(md::SplitAnchor(in.Target).first.substr(1)));
				if (!base.empty())
					in.Target = BaseFor(base, doc::PagePath(m_CurrentPage, m_Db).Folder) + in.Target.substr(1);
			}
			if (in.Kind != K::DocLink)
			{
				out.push_back(std::move(in));
				continue;
			}
			const std::string label = in.Text.empty() ? LabelOf(in.Target) : in.Text;
			const auto [id, anchor] = md::SplitAnchor(in.Target);
			if (!Resolves(id))
			{
				m_Errors.push_back(m_CurrentPage + ": the link [[" + in.Target + "]] names no doc entry");
				out.push_back(TextInline(label));
				continue;
			}
			md::Inline link;
			link.Kind = K::Link;
			if (!anchor.empty() && m_Anchors && !HasAnchor(Target(id), anchor))
			{
				m_Errors.push_back(m_CurrentPage + ": the link [[" + in.Target + "]] names no heading of its page");
				link.Target = AbsoluteHref(id, base);
			}
			else
				link.Target = AbsoluteHref(in.Target, base);
			link.Children.push_back(TextInline(label));
			out.push_back(std::move(link));
		}
		inlines = std::move(out);
	}

	void Renderer::ResolveForGfm(std::vector<md::Block>& blocks, std::string_view base)
	{
		for (md::Block& b : blocks)
		{
			ResolveForGfm(b.Inlines, base);
			for (auto& row : b.Rows)
				for (auto& cell : row)
					ResolveForGfm(cell, base);
			ResolveForGfm(b.Children, base);
		}
	}

	Renderer::GfmPage Renderer::Markdown(std::string_view markdown, std::string_view base)
	{
		md::Document doc = md::Parse(markdown);
		for (const md::Diagnostic& d : doc.Diagnostics)
			m_Errors.push_back(m_CurrentPage + ":" + std::to_string(d.Line) + ": " + d.Message);
		GfmPage page;
		page.Headings = md::Outline(doc);
		ResolveForGfm(doc.Blocks, base);
		page.Text = md::WriteGfm(doc);
		// The anchors are the source's (a link's label is not its id), the
		// text the page's as written.
		const std::vector<md::Heading> written = md::Outline(md::Parse(page.Text));
		if (written.size() == page.Headings.size())
			for (size_t i = 0; i < written.size(); i++)
				page.Headings[i].Text = written[i].Text;
		return page;
	}

	void Renderer::SetAnchors(AnchorsOf anchors) { m_Anchors = std::move(anchors); }

	bool Renderer::HasAnchor(std::string_view id, std::string_view anchor) const
	{
		const std::vector<std::string> anchors = m_Anchors(id);
		return std::find(anchors.begin(), anchors.end(), anchor) != anchors.end();
	}

	std::string Renderer::Sidebar(const std::vector<doc::Section>& sections, std::string_view current) const
	{
		std::string out;
		auto link = [&](std::string_view id, std::string_view label) {
			out += "    <a href=\"" + Escape(Href(id)) + "\"" + (id == current ? " class=\"current\"" : "") + ">" + Escape(label) + "</a>\n";
		};
		// The page's project's sections and index pages (the default
		// project's sections are the ones given).
		const bool own = m_Project == m_Db.DefaultProject();
		for (const doc::Section& section : own ? sections : m_Db.SectionsOf(m_Project))
		{
			const auto pages = doc::SectionPages(m_Db, m_Project, section.Id);
			if (pages.empty())
				continue;
			out += "    <h2>" + Escape(section.Title) + "</h2>\n";
			for (const doc::Entry* page : pages)
				link(page->Id, page->Name);
		}
		std::vector<std::pair<std::string, const doc::IndexPage*>> indexes;
		for (const auto& entry : m_Db.IndexPages())
			if (entry.second->Listed && doc::SplitProject(entry.first).first == (own ? std::string_view() : std::string_view(m_Project)))
				indexes.push_back(entry);
		if (!indexes.empty())
			out += "    <h2>Reference</h2>\n";
		for (const auto& [id, page] : indexes)
			link(id, page->Title);
		// A combined site: every project's home.
		if (m_Db.Projects().size() > 1)
		{
			out += "    <h2>Projects</h2>\n";
			for (const doc::Reach& p : m_Db.Projects())
				link(doc::Qualify(p.Project, "home"), p.Project);
		}
		return out;
	}

} // namespace lantern::html
