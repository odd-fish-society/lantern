// The site's HTML: every page is the Markdown the doc model generates (the
// same a help panel shows), parsed by the one parser and written as the
// body of the site's page. The output is byte-stable: a site rendered twice
// from the same databases is the same tree.

#include "lantern/Html.h"

#include <algorithm>
#include <cctype>

namespace lantern::html {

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

	Renderer::Renderer(const doc::Database& db, HighlighterFor highlight)
		: m_Db(db)
		, m_Highlight(std::move(highlight))
	{
	}

	void Renderer::BeginPage(std::string_view id)
	{
		m_CurrentPage = std::string(id);
		m_Root = RootFor(doc::SitePath(id));
	}

	std::string Renderer::Href(std::string_view id) const { return m_Root + doc::SitePath(id); }

	bool Renderer::Resolves(std::string_view id) const
	{
		if (id == "home" || m_Db.Find(id))
			return true;
		for (const auto& page : doc::IndexPages())
			if (page.Id == id)
				return true;
		return false;
	}

	std::string Renderer::LabelOf(std::string_view id) const
	{
		if (id == "home")
			return "Home";
		for (const auto& page : doc::IndexPages())
			if (page.Id == id)
				return page.Title;
		const doc::Entry* e = m_Db.Find(id);
		return e ? doc::DisplayName(*e) : std::string(id);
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
			case K::Link: out += "<a href=\"" + Escape(in.Target) + "\">" + Inlines(in.Children) + "</a>"; break;
			case K::Image: out += "<img src=\"" + Escape(in.Target) + "\" alt=\"" + Escape(in.Text) + "\">"; break;
			case K::DocLink:
			{
				const std::string label = in.Text.empty() ? LabelOf(in.Target) : in.Text;
				if (Resolves(in.Target))
					out += "<a href=\"" + Escape(Href(in.Target)) + "\">" + Escape(label) + "</a>";
				else
				{
					m_Errors.push_back(m_CurrentPage + ": the link [[" + in.Target + "]] names no doc entry");
					out += "<a class=\"dead\" title=\"no such page\">" + Escape(label) + "</a>";
				}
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
				int col = 0;
				for (const Span& s : spans)
				{
					out += Escape(line.substr(col, s.Start - col));
					const std::string text = Escape(line.substr(s.Start, s.Length));
					out += !s.Class.empty() ? "<span class=\"" + std::string(s.Class) + "\">" + text + "</span>" : text;
					col = s.Start + s.Length;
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

	std::string Renderer::Blocks(const std::vector<md::Block>& blocks, bool tight)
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
				out += "<" + tag + " id=\"" + md::Slug(md::PlainText(b.Inlines)) + "\">" + Inlines(b.Inlines) + "</" + tag + ">\n";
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
						const char* align = c < b.Aligns.size() && b.Aligns[c] == md::Align::Right ? " style=\"text-align:right\""
							: c < b.Aligns.size() && b.Aligns[c] == md::Align::Centre ? " style=\"text-align:center\"" : "";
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

	std::string Renderer::Page(std::string_view markdown) { return Blocks(md::Parse(markdown).Blocks); }

	std::string Renderer::Sidebar(const std::vector<doc::Section>& sections, std::string_view current) const
	{
		std::string out;
		auto link = [&](std::string_view id, std::string_view label) {
			out += "    <a href=\"" + Escape(Href(id)) + "\"" + (id == current ? " class=\"current\"" : "") + ">" + Escape(label) + "</a>\n";
		};
		for (const doc::Section& section : sections)
		{
			const auto pages = doc::SectionPages(m_Db, section.Id);
			if (pages.empty())
				continue;
			out += "    <h2>" + Escape(section.Title) + "</h2>\n";
			for (const doc::Entry* page : pages)
				link(page->Id, page->Name);
		}
		out += "    <h2>Reference</h2>\n";
		for (const auto& page : doc::IndexPages())
			link(page.Id, page.Title);
		return out;
	}

} // namespace lantern::html
