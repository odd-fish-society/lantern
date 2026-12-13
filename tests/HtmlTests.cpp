// The site's HTML: blocks and inlines as tags, doc links resolved
// relative to the page (a dead one recorded), the highlighter hook, the
// sidebar.

#include "hamr/test.h"
#include "lantern/Html.h"
#include "Fixtures.h"

#include <string>
#include <vector>

namespace lantern_html_tests {

	using namespace lantern;

	namespace {
		doc::Database Sample()
		{
			doc::Entry type;
			type.Id = "type:LightComponent";
			type.Kind = "type";
			type.Name = "LightComponent";
			type.Flags = { "Component" };
			doc::Entry page;
			page.Id = "page:start/intro";
			page.Kind = "page";
			page.Name = "Introduction";
			page.Section = "start";
			doc::Database db = lantern_test_fixtures::TinyEngine();
			db.Add({ type, page });
			return db;
		}
	}

	TEST_CASE("html: escaping and the root of a page's folder")
	{
		CHECK(html::Escape("a < b && \"c\" > d") == "a &lt; b &amp;&amp; &quot;c&quot; &gt; d");
		CHECK(html::RootFor("index.html") == "");
		CHECK(html::RootFor("manual/start/intro.html") == "../../");
	}

	TEST_CASE("html: blocks and inlines become their tags")
	{
		const doc::Database db = Sample();
		html::Renderer r(db);
		r.BeginPage("home");
		CHECK(r.Page("# Hello *there*\n\nA **b** `c<d>` [x](http://e?a&b) ![alt](i.png)\n")
			== "<h1 id=\"hello-there\">Hello <em>there</em></h1>\n"
			   "<p>A <strong>b</strong> <code>c&lt;d&gt;</code> <a href=\"http://e?a&amp;b\">x</a> <img src=\"i.png\" alt=\"alt\" loading=\"lazy\"></p>\n");
		// `/path`: the site's root, from the page's folder (home is at the root).
		CHECK(r.Page("![x](/images/a.png)\n") == "<p><img src=\"images/a.png\" alt=\"x\" loading=\"lazy\"></p>\n");
		// The page's pictures at the site's root: not one written as code.
		r.BeginPage("home");
		r.Page("![x](/images/a.png) `![y](/images/b.png)` ![z](https://x/c.png)\n\n```\n![w](/images/d.png)\n```\n");
		REQUIRE(r.Files().size() == 1);
		CHECK(r.Files()[0] == "images/a.png");
		// A link to a file at the site's root: from the page's folder, and carried.
		r.BeginPage("home");
		CHECK(r.Page("[![x](/images/a.svg)](/images/a.svg)\n") == "<p><a href=\"images/a.svg\"><img src=\"images/a.svg\" alt=\"x\" loading=\"lazy\"></a></p>\n");
		CHECK(r.Files() == std::vector<std::string>{ "images/a.svg", "images/a.svg" });
		CHECK(r.Page("- one\n- two\n\n3. three\n") == "<ul>\n<li>one\n</li>\n<li>two\n</li>\n</ul>\n<ol start=\"3\">\n<li>three\n</li>\n</ol>\n");
		CHECK(r.Page("> quoted\n\n---\n") == "<blockquote>\n<p>quoted</p>\n</blockquote>\n<hr>\n");
		CHECK(r.Page("> [!TIP]\n> Try it.\n") == "<div class=\"callout tip\"><div class=\"title\">Tip</div>\n<p>Try it.</p>\n</div>\n");
		CHECK(r.Page("| A | B |\n|---|--:|\n| 1 | 2 |\n")
			== "<div class=\"table-wrap\"><table>\n<thead><tr><th>A</th><th style=\"text-align:right\">B</th></tr></thead>\n"
			   "<tbody>\n<tr><td>1</td><td style=\"text-align:right\">2</td></tr>\n</tbody></table></div>\n");
		// A header of empty cells is left out.
		CHECK(r.Page("| | |\n|---|---|\n| **a** | 1 |\n")
			== "<div class=\"table-wrap\"><table>\n<tbody>\n<tr><td><strong>a</strong></td><td>1</td></tr>\n</tbody></table></div>\n");
		CHECK(r.Errors().empty());
	}

	TEST_CASE("html: doc links resolve relative to the page; a dead one is an error")
	{
		const doc::Database db = Sample();
		html::Renderer r(db);
		r.BeginPage("page:start/intro");
		CHECK(r.Resolves("home"));
		CHECK(r.Resolves("index:components"));
		CHECK(!r.Resolves("index:cvars")); // nothing to list: no page
		CHECK(r.Resolves("type:LightComponent"));
		CHECK(!r.Resolves("type:Nope"));
		CHECK(r.LabelOf("index:components") == "Components");
		CHECK(r.LabelOf("type:LightComponent") == "Light");
		CHECK(r.LabelOf("type:Nope") == "type:Nope");
		CHECK(r.Page("[[type:LightComponent]], [[home|Start]] and [[type:Nope]].")
			== "<p><a href=\"../../type/LightComponent.html\">Light</a>, <a href=\"../../index.html\">Start</a> and "
			   "<a class=\"dead\" title=\"no such page\">type:Nope</a>.</p>\n");
		REQUIRE(r.Errors().size() == 1);
		CHECK(r.Errors()[0] == "page:start/intro: the link [[type:Nope]] names no doc entry");
		r.BeginPage("home");
		CHECK(r.Href("type:LightComponent") == "type/LightComponent.html");
	}

	TEST_CASE("html: code blocks are escaped, or coloured by the highlighter")
	{
		const doc::Database db = Sample();
		html::Renderer plain(db);
		plain.BeginPage("home");
		CHECK(plain.Page("```luau\nif a < b then\n```\n") == "<pre><code class=\"language-luau\">if a &lt; b then</code></pre>\n");

		// A highlighter for "luau" only: the first word is a keyword, and the
		// state counts the lines it has seen.
		std::vector<uint32_t> states;
		html::Renderer coloured(db, [&](std::string_view info) -> html::LineHighlighter {
			if (info != "luau")
				return {};
			return [&](std::string_view line, uint32_t state, std::vector<html::Span>& spans) {
				states.push_back(state);
				const size_t space = line.find(' ');
				if (space != std::string_view::npos)
				{
					spans.push_back({ 0, (int)space, "tk-keyword" });
					spans.push_back({ (int)space + 1, 1, "" });
				}
				return state + 1;
			};
		});
		coloured.BeginPage("home");
		CHECK(coloured.Page("```luau\nlocal x <const> = 1\n\nend\n```\n")
			== "<pre><code class=\"language-luau\"><span class=\"tk-keyword\">local</span> x &lt;const&gt; = 1\n\nend</code></pre>\n");
		CHECK(states == std::vector<uint32_t>{ 0, 1, 2 });
		CHECK(coloured.Page("```\nlocal x\n```\n") == "<pre><code>local x</code></pre>\n");
	}

	TEST_CASE("html: the sidebar lists the sections' pages, then the indexes")
	{
		const doc::Database db = Sample();
		html::Renderer r(db);
		r.BeginPage("page:start/intro");
		const std::string sidebar = r.Sidebar({ { "start", "Getting started", 0, "" }, { "empty", "Empty", 1, "" } }, "page:start/intro");
		CHECK(sidebar.rfind("    <h2>Getting started</h2>\n    <a href=\"../../manual/start/intro.html\" class=\"current\">Introduction</a>\n"
							"    <h2>Reference</h2>\n    <a href=\"../../index/components.html\">Components</a>\n", 0) == 0);
		CHECK(sidebar.find("Empty") == std::string::npos);
	}

	TEST_CASE("html: a highlighter's runs are clamped; every byte is written once")
	{
		const doc::Database db = Sample();
		html::Renderer r(db, [](std::string_view) -> html::LineHighlighter {
			return [](std::string_view, uint32_t, std::vector<html::Span>& spans) -> uint32_t {
				spans.push_back({ 0, 3, "a" });  // "abc"
				spans.push_back({ 1, 2, "b" });  // overlaps: skipped
				spans.push_back({ 4, 99, "c" }); // runs past the end: clamped
				spans.push_back({ 50, 1, "d" }); // past the end: skipped
				spans.push_back({ -1, 2, "e" }); // negative: skipped
				return 0;
			};
		});
		r.BeginPage("page:start/intro");
		const std::string out = r.Page("```x\nabc def\n```");
		CHECK(out == "<pre><code class=\"language-x\"><span class=\"a\">abc</span> <span class=\"c\">def</span></code></pre>\n");
	}

	TEST_CASE("html: duplicate headings get unique ids; links may name an anchor")
	{
		const doc::Database db = Sample();
		html::Renderer r(db);
		r.SetAnchors([](std::string_view id) {
			return id == "type:LightComponent" ? std::vector<std::string>{ "properties" } : std::vector<std::string>{};
		});
		r.BeginPage("page:start/intro");
		const std::string out = r.Page("# A\n\n# A\n\n[[type:LightComponent#properties]] [[type:LightComponent#nope]] [[home#x|Home]]");
		CHECK(out.find("<h1 id=\"a\">A</h1>\n<h1 id=\"a-1\">A</h1>") != std::string::npos);
		CHECK(out.find("href=\"../../type/LightComponent.html#properties\">Light</a>") != std::string::npos);
		CHECK(out.find("href=\"../../type/LightComponent.html\">Light</a>") != std::string::npos);
		REQUIRE(r.Errors().size() == 2);
		CHECK(r.Errors()[0].find("[[type:LightComponent#nope]] names no heading") != std::string::npos);
		CHECK(r.Errors()[1].find("[[home#x]] names no heading") != std::string::npos);
	}

	TEST_CASE("html: an unsafe link is text and an error; a diagnostic is an error")
	{
		const doc::Database db = Sample();
		html::Renderer r(db);
		r.BeginPage("page:start/intro");
		const std::string out = r.Page("[click](javascript:alert(1)) ![x](data:image/png,1)\n\n> [!DANGER]\n> x");
		CHECK(out.find("javascript") == std::string::npos);
		CHECK(out.find("<p>click x</p>") != std::string::npos);
		REQUIRE(r.Errors().size() == 3);
		CHECK(r.Errors()[0].rfind("page:start/intro:3: an unknown callout kind", 0) == 0);
	}

	TEST_CASE("html: a callout folded, folding and open, or titled; the export writes it back the same")
	{
		const doc::Database db = Sample();
		html::Renderer r(db);
		r.BeginPage("home");
		CHECK(r.Page("> [!NOTE]- For modders\n> the key\n")
			== "<details class=\"callout note\"><summary class=\"title\">For modders</summary>\n<p>the key</p>\n</details>\n");
		CHECK(r.Page("> [!TIP]+\n> x\n") == "<details class=\"callout tip\" open><summary class=\"title\">Tip</summary>\n<p>x</p>\n</details>\n");
		CHECK(r.Page("> [!WARNING] Mind the gap\n> x\n")
			== "<div class=\"callout warning\"><div class=\"title\">Mind the gap</div>\n<p>x</p>\n</div>\n");
		// No space after the marker: a plain quote, as before.
		CHECK(r.Page("> [!NOTE]x\n").rfind("<blockquote>", 0) == 0);
		CHECK(r.Markdown("> [!NOTE]- For modders\n> the key\n", "/docs/").Text.find("> [!NOTE]- For modders") != std::string::npos);
	}


	TEST_CASE("html: a heading followed by a lone picture opens a pictured section, to the next heading of its level")
	{
		const doc::Database db = Sample();
		html::Renderer r(db);
		r.BeginPage("home");
		const std::string out = r.Page("# T\n\n![t](/t.png)\n\n## A\n\n![a](/a.png)\n\nText.\n\n### B\n\nMore.\n\n## C\n\n![c](/c.png) and words\n\n## D\n\n![d](/d.png)\n");
		// The page's own picture under its title is not a section.
		CHECK(out.find("<h1 id=\"t\">") < out.find("<section"));
		CHECK(out.find("<section class=\"pictured\">\n<h2 id=\"a\">A</h2>\n") != std::string::npos);
		// A deeper heading stays inside; the next of its level closes it.
		CHECK(out.find("<h3 id=\"b\">B</h3>\n<p>More.</p>\n</section>\n<h2 id=\"c\">") != std::string::npos);
		// A picture with words beside it is a paragraph, not the section's picture.
		CHECK(out.find("<section class=\"pictured\">\n<h2 id=\"c\">") == std::string::npos);
		// The last one is closed at the end.
		CHECK(out.find("<section class=\"pictured\">\n<h2 id=\"d\">") != std::string::npos);
		const bool closed = out.size() > 11 && out.compare(out.size() - 11, 11, "</section>\n") == 0;
		CHECK(closed);
	}

} // namespace lantern_html_tests
