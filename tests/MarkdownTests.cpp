// The manual's Markdown parser - the block structure (headings, fences,
// nested lists, callouts, tables), the inline spans (emphasis, code,
// links, doc links, images, escapes).

#include "Fixtures.h"
#include "hamr/test.h"
#include "lantern/Markdown.h"

#include <functional>
#include <string>
#include <vector>

namespace lantern_markdown_tests {

	using namespace lantern::md;
	namespace md = lantern::md;

TEST_CASE("markdown: headings, paragraphs and rules")
{
	const Document doc = Parse("# Title #\n\nFirst line\nsecond line.\n\n---\n### Small");
	REQUIRE(doc.Blocks.size() == 4);
	CHECK(doc.Blocks[0].Kind == BlockKind::Heading);
	CHECK(doc.Blocks[0].Level == 1);
	CHECK(PlainText(doc.Blocks[0].Inlines) == "Title");
	CHECK(doc.Blocks[1].Kind == BlockKind::Paragraph);
	CHECK(PlainText(doc.Blocks[1].Inlines) == "First line second line.");
	CHECK(doc.Blocks[2].Kind == BlockKind::Rule);
	CHECK(doc.Blocks[3].Level == 3);
	CHECK(Parse("#NoSpace").Blocks[0].Kind == BlockKind::Paragraph);
}

TEST_CASE("markdown: fenced code keeps its text and language")
{
	const Document doc = Parse("Before\n```cluau\nlet x = 1\n\n  // indented\n```\nAfter");
	REQUIRE(doc.Blocks.size() == 3);
	CHECK(doc.Blocks[1].Kind == BlockKind::Code);
	CHECK(doc.Blocks[1].Info == "cluau");
	CHECK(doc.Blocks[1].Text == "let x = 1\n\n  // indented");
	// An unclosed fence runs to the end; ~~~ fences too.
	CHECK(Parse("~~~\na\n").Blocks[0].Text == "a\n");
}

TEST_CASE("markdown: lists nest by indentation and track tightness")
{
	const Document doc = Parse("- one\n- two\n  - inner\n  - inner2\n- three\n\n1. a\n2. b");
	REQUIRE(doc.Blocks.size() == 2);
	const Block& bullets = doc.Blocks[0];
	CHECK(bullets.Kind == BlockKind::List);
	CHECK_FALSE(bullets.Ordered);
	CHECK(bullets.Tight);
	REQUIRE(bullets.Children.size() == 3);
	const Block& two = bullets.Children[1];
	REQUIRE(two.Children.size() == 2);
	CHECK(two.Children[1].Kind == BlockKind::List);
	CHECK(two.Children[1].Children.size() == 2);
	const Block& numbers = doc.Blocks[1];
	CHECK(numbers.Ordered);
	CHECK(numbers.Start == 1);
	CHECK(numbers.Children.size() == 2);

	const Document loose = Parse("- a\n\n- b\n");
	CHECK_FALSE(loose.Blocks[0].Tight);
	// A lazy continuation joins the item's paragraph.
	const Document lazy = Parse("- first\ncontinued");
	CHECK(PlainText(lazy.Blocks[0].Children[0].Children[0].Inlines) == "first continued");
	// A marker without a space is text.
	CHECK(Parse("-not a list").Blocks[0].Kind == BlockKind::Paragraph);
}

TEST_CASE("markdown: block quotes and callouts")
{
	const Document doc = Parse("> [!WARNING]\n> Careful.\n\n> plain");
	REQUIRE(doc.Blocks.size() == 2);
	CHECK(doc.Blocks[0].Kind == BlockKind::Quote);
	CHECK(doc.Blocks[0].Info == "warning");
	CHECK(PlainText(doc.Blocks[0].Children[0].Inlines) == "Careful.");
	CHECK(doc.Blocks[1].Info.empty());
}

TEST_CASE("markdown: pipe tables with alignment and escaped pipes")
{
	const Document doc = Parse("| Name | Value |\n|:---|---:|\n| `a|b` | x \\| y |\n| one |\n\nafter");
	REQUIRE(doc.Blocks.size() == 2);
	const Block& table = doc.Blocks[0];
	CHECK(table.Kind == BlockKind::Table);
	REQUIRE(table.Aligns.size() == 2);
	CHECK(table.Aligns[0] == Align::Left);
	CHECK(table.Aligns[1] == Align::Right);
	REQUIRE(table.Rows.size() == 3);
	CHECK(table.Rows[1][0][0].Kind == InlineKind::Code);
	CHECK(table.Rows[1][0][0].Text == "a|b");
	CHECK(PlainText(table.Rows[1][1]) == "x | y");
	CHECK(table.Rows[2].size() == 2); // a short row is padded
	// A doc link's label bar is not a cell bar.
	const Document linked = Parse("| a | b |\n|---|---|\n| [[member:T.x|x]] | y |");
	REQUIRE(linked.Blocks[0].Rows.size() == 2);
	CHECK(linked.Blocks[0].Rows[1][0][0].Kind == InlineKind::DocLink);
	CHECK(linked.Blocks[0].Rows[1][0][0].Text == "x");
	CHECK(PlainText(linked.Blocks[0].Rows[1][1]) == "y");
}

TEST_CASE("markdown: inline spans")
{
	const std::vector<Inline> in = ParseInlines("a *em* **strong** `co*de` [link](http://x \"t\") ![alt](img.png) [[type:Foo]] [[cvar:r.x|the knob]] \\*lit\\* snake_case_name");
	std::vector<InlineKind> kinds;
	for (const Inline& i : in)
		if (i.Kind != InlineKind::Text)
			kinds.push_back(i.Kind);
	REQUIRE(kinds.size() == 7);
	CHECK(kinds[0] == InlineKind::Emphasis);
	CHECK(kinds[1] == InlineKind::Strong);
	CHECK(kinds[2] == InlineKind::Code);
	CHECK(kinds[3] == InlineKind::Link);
	CHECK(kinds[4] == InlineKind::Image);
	CHECK(kinds[5] == InlineKind::DocLink);
	CHECK(kinds[6] == InlineKind::DocLink);
	const Inline* link = nullptr;
	const Inline* named = nullptr;
	for (const Inline& i : in)
	{
		if (i.Kind == InlineKind::Link)
			link = &i;
		if (i.Kind == InlineKind::DocLink && i.Target == "cvar:r.x")
			named = &i;
	}
	REQUIRE(link);
	CHECK(link->Target == "http://x");
	CHECK(PlainText(link->Children) == "link");
	REQUIRE(named);
	CHECK(named->Text == "the knob");
	CHECK(PlainText(in).find("*lit*") != std::string::npos);
	CHECK(PlainText(in).find("snake_case_name") != std::string::npos);
	// Unmatched delimiters stay literal; strong nests inside emphasis.
	CHECK(PlainText(ParseInlines("2 * 3 and a_b")) == "2 * 3 and a_b");
	const std::vector<Inline> nested = ParseInlines("*a **b** c*");
	REQUIRE(nested.size() == 1);
	CHECK(nested[0].Kind == InlineKind::Emphasis);
	CHECK(nested[0].Children.size() == 3);
}

TEST_CASE("markdown: slugs")
{
	CHECK(Slug("Moving around the viewport") == "moving-around-the-viewport");
	CHECK(Slug("  A/B -- mode!") == "a-b-mode");
}

TEST_CASE("markdown: a table needs as many header cells as alignment cells")
{
	Document doc = Parse("a | b | c\n--- | ---\n1 | 2 | 3");
	REQUIRE(doc.Blocks.size() == 1);
	CHECK(doc.Blocks[0].Kind == BlockKind::Paragraph);
	REQUIRE(doc.Diagnostics.size() == 1);
	CHECK(doc.Diagnostics[0].Line == 1);
	// A '|' in prose over a rule is a paragraph and a rule, not a table.
	doc = Parse("Pick a | b\n---");
	REQUIRE(doc.Blocks.size() == 2);
	CHECK(doc.Blocks[0].Kind == BlockKind::Paragraph);
	CHECK(doc.Blocks[1].Kind == BlockKind::Rule);
	CHECK(doc.Diagnostics.empty());
	// Body rows take the header's width.
	doc = Parse("a | b\n--- | ---\n1 | 2 | 3\n4 |");
	REQUIRE(doc.Blocks.size() == 1);
	REQUIRE(doc.Blocks[0].Rows.size() == 3);
	CHECK(doc.Blocks[0].Rows[1].size() == 2);
	CHECK(doc.Blocks[0].Rows[2].size() == 2);
}

TEST_CASE("markdown: only a list starting at 1 interrupts a paragraph")
{
	Document doc = Parse("Released in\n2024. Then more.");
	REQUIRE(doc.Blocks.size() == 1);
	CHECK(doc.Blocks[0].Kind == BlockKind::Paragraph);
	doc = Parse("Steps:\n1. one\n2. two");
	REQUIRE(doc.Blocks.size() == 2);
	CHECK(doc.Blocks[1].Kind == BlockKind::List);
	// At a block's start any number starts a list.
	doc = Parse("2024. A list");
	REQUIRE(doc.Blocks.size() == 1);
	CHECK(doc.Blocks[0].Kind == BlockKind::List);
	CHECK(doc.Blocks[0].Start == 2024);
}

TEST_CASE("markdown: link targets nest parentheses and drop titles")
{
	auto target = [](const char* text) {
		const auto inlines = ParseInlines(text);
		return inlines.size() >= 1 && inlines[0].Kind == InlineKind::Link ? inlines[0].Target : std::string("<none>");
	};
	CHECK(target("[w](https://en.wikipedia.org/wiki/Foo_(bar))") == "https://en.wikipedia.org/wiki/Foo_(bar)");
	CHECK(target("[t](a.html \"Title (x)\")") == "a.html");
	CHECK(target("[s](<a b.html>)") == "a b.html");
	CHECK(target("[e](a\\)b)") == "a)b");
	const auto rest = ParseInlines("[w](https://x/Foo_(bar)) after");
	REQUIRE(rest.size() == 2);
	CHECK(rest[1].Text == " after");
	CHECK(IsSafeUrl("https://x"));
	CHECK(IsSafeUrl("../type/Foo.html#a"));
	CHECK(IsSafeUrl("#top"));
	CHECK(IsSafeUrl("MAILTO:a@b.c"));
	CHECK_FALSE(IsSafeUrl("javascript:alert(1)"));
	CHECK_FALSE(IsSafeUrl("JavaScript:alert(1)"));
	CHECK_FALSE(IsSafeUrl("data:text/html,x"));
}

TEST_CASE("markdown: three delimiters nest strong and emphasis")
{
	auto shape = [](const char* text) {
		std::string out;
		std::function<void(const std::vector<Inline>&)> walk = [&](const std::vector<Inline>& in) {
			for (const Inline& i : in)
			{
				if (i.Kind == InlineKind::Text)
					out += i.Text;
				else
				{
					out += i.Kind == InlineKind::Strong ? "S(" : "E(";
					walk(i.Children);
					out += ")";
				}
			}
		};
		walk(ParseInlines(text));
		return out;
	};
	CHECK(shape("***both***") == "E(S(both))");
	CHECK(shape("***a** b*") == "E(S(a) b)");
	CHECK(shape("***a* b**") == "S(E(a) b)");
	CHECK(shape("**a** and *b*") == "S(a) and E(b)");
	CHECK(shape("___x___") == "E(S(x))");
}

TEST_CASE("markdown: heading anchors are unique and keep non-ASCII letters")
{
	CHECK(Slug("Über straße") == "über-straße");
	CHECK(Slug("Привет мир") == "привет-мир");
	CHECK(Slug("日本語") == "日本語");
	CHECK(Slug("— —") == "section");
	CHECK(Slug("a—b") == "a-b");
	const Document doc = Parse("# Usage\n\n## Usage\n\n> ## Usage\n\n# Usage 1\n\n# Ünïcode");
	const auto outline = Outline(doc);
	REQUIRE(outline.size() == 5);
	CHECK(outline[0].Anchor == "usage");
	CHECK(outline[1].Anchor == "usage-1");
	CHECK(outline[2].Anchor == "usage-2");
	CHECK(outline[3].Anchor == "usage-1-1");
	CHECK(outline[4].Anchor == "ünïcode");
	CHECK(outline[2].Line == 5);
	CHECK(doc.Blocks[0].Anchor == "usage");
}

TEST_CASE("markdown: entities decode, autolinks link")
{
	auto inlines = ParseInlines("a &amp; b &mdash; &#65;&#x42; &bogus; &");
	REQUIRE(inlines.size() == 1);
	CHECK(inlines[0].Text == "a & b — AB &bogus; &");
	inlines = ParseInlines("see <https://example.com/a?b=1> or <mailto:a@b.c>, not <glm::vec3>");
	REQUIRE(inlines.size() == 5);
	CHECK(inlines[1].Kind == InlineKind::Link);
	CHECK(inlines[1].Target == "https://example.com/a?b=1");
	CHECK(inlines[3].Kind == InlineKind::Link);
	CHECK(PlainText(inlines[3].Children) == "a@b.c");
	CHECK(inlines[4].Text == ", not <glm::vec3>");
	// Inside code an entity is text.
	inlines = ParseInlines("`&amp;`");
	REQUIRE(inlines.size() == 1);
	CHECK(inlines[0].Text == "&amp;");
}

TEST_CASE("markdown: callouts are GitHub's five kinds; another is a plain quote")
{
	Document doc = Parse("> [!IMPORTANT]\n> Read this.");
	REQUIRE(doc.Blocks.size() == 1);
	CHECK(doc.Blocks[0].Info == "important");
	doc = Parse("> [!DANGER]\n> Read this.");
	REQUIRE(doc.Blocks.size() == 1);
	CHECK(doc.Blocks[0].Info.empty());
	REQUIRE(doc.Diagnostics.size() == 1);
	CHECK(doc.Diagnostics[0].Line == 1);
	REQUIRE(doc.Blocks[0].Children.size() == 1);
	CHECK(PlainText(doc.Blocks[0].Children[0].Inlines) == "[!DANGER] Read this.");
}

TEST_CASE("markdown: a quote's paragraph continues on a line without '>'")
{
	Document doc = Parse("> first\nsecond\n\nafter");
	REQUIRE(doc.Blocks.size() == 2);
	REQUIRE(doc.Blocks[0].Children.size() == 1);
	CHECK(PlainText(doc.Blocks[0].Children[0].Inlines) == "first second");
	// A new block ends the quote.
	doc = Parse("> first\n- item");
	REQUIRE(doc.Blocks.size() == 2);
	CHECK(doc.Blocks[1].Kind == BlockKind::List);
}

TEST_CASE("markdown: blocks know their lines; an unclosed fence is a diagnostic")
{
	const Document doc = Parse("# T\n\npara\ngraph\n\n- a\n- b\n\n```\ncode");
	REQUIRE(doc.Blocks.size() == 4);
	CHECK(doc.Blocks[0].Line == 1);
	CHECK(doc.Blocks[1].Line == 3);
	CHECK(doc.Blocks[2].Line == 6);
	CHECK(doc.Blocks[2].Children[1].Line == 7);
	CHECK(doc.Blocks[3].Line == 9);
	REQUIRE(doc.Diagnostics.size() == 1);
	CHECK(doc.Diagnostics[0].Line == 9);
}

TEST_CASE("markdown: doc links are collected outside code, anchors split off")
{
	const Document doc = Parse("[[a]] `[[b]]`\n\n| x |\n|---|\n| [[c#h|C]] |\n\n- [[d]]");
	const auto links = DocLinks(doc);
	REQUIRE(links.size() == 3);
	CHECK(links[0] == "a");
	CHECK(links[1] == "c#h");
	CHECK(links[2] == "d");
	CHECK(SplitAnchor("c#h").first == "c");
	CHECK(SplitAnchor("c#h").second == "h");
	CHECK(SplitAnchor("c").second.empty());
}

TEST_CASE("markdown: code spans and fences for generated text read back as the text")
{
	CHECK(CodeSpan("a") == "`a`");
	CHECK(CodeSpan("a`b") == "``a`b``");
	CHECK(CodeSpan("`") == "`` ` ``");
	for (const char* text : { "a", "a`b", "`", "``x``", "x `` y" })
	{
		const auto inlines = ParseInlines(CodeSpan(text));
		REQUIRE(inlines.size() == 1);
		CHECK(inlines[0].Kind == InlineKind::Code);
		CHECK(inlines[0].Text == text);
	}
	const Document doc = Parse(CodeFence("a\n```\nb", "luau"));
	REQUIRE(doc.Blocks.size() == 1);
	CHECK(doc.Blocks[0].Text == "a\n```\nb");
	CHECK(doc.Blocks[0].Info == "luau");
}

TEST_CASE("markdown: a doc link's id may hold an escaped '|'")
{
	auto inlines = ParseInlines("[[function:ns::operator\\||op\\|]] and [[function:ns::operator\\|]]");
	REQUIRE(inlines.size() == 3);
	CHECK(inlines[0].Target == "function:ns::operator|");
	CHECK(inlines[0].Text == "op|");
	CHECK(inlines[2].Target == "function:ns::operator|");
	CHECK(DocLinkText("a|b") == "a\\|b");
	// In a table cell too.
	const Document doc = Parse("| x |\n|---|\n| [[f:operator\\||or]] |");
	REQUIRE(doc.Blocks.size() == 1);
	REQUIRE(doc.Blocks[0].Rows.size() == 2);
	REQUIRE(doc.Blocks[0].Rows[1][0].size() == 1);
	CHECK(doc.Blocks[0].Rows[1][0][0].Target == "f:operator|");
}

TEST_CASE("markdown: a strong span inside emphasis keeps its closer to itself")
{
	const Document doc = Parse("*a **b** c* **y**\n");
	REQUIRE(doc.Blocks.size() == 1);
	const auto& in = doc.Blocks[0].Inlines;
	REQUIRE(in.size() == 3);
	CHECK(in[0].Kind == InlineKind::Emphasis);
	CHECK(in[2].Kind == InlineKind::Strong);
}

TEST_CASE("markdown: an escaped backtick in a table cell opens no code span")
{
	const Document doc = Parse("| a | b |\n|---|---|\n| \\`x | y\\` |\n");
	REQUIRE(doc.Blocks.size() == 1);
	REQUIRE(doc.Blocks[0].Rows.size() == 2);
	CHECK(doc.Blocks[0].Rows[1].size() == 2);
}

TEST_CASE("markdown: written as GFM, a document reads back the same")
{
	const char* const kTexts[] = {
		"# Title\n\nA *para* with **strong**, ***both***, `code`, `` a ` b ``, ` x ` and [a (link)](https://x/(a) b).\n",
		"- a\n  - b\n    1. c\n\n- d\n\n2024\\. x\n\n* other list\n",
		"1. one\n2. two\n\n1) again\n",
		"> [!NOTE]\n> a\n>\n> - b\n\n> plain\n",
		"| a | b |\n|:--|--:|\n| `x\\|y` | [[a\\|b|c]] |\n| c \\| d | e |\n",
		"```luau\nlocal x = 1\n\n-- after a blank line\n```\n\n~~~ `odd`\ncode\n~~~\n",
		"&amp; &lt;b&gt; <https://a> https\\://bare www\\.x.y a\\@b.c ~~not~~ \\# not a heading\n",
		"\\- not a list, \\+ nor this, 3\\. nor this\n\n\\> nor a quote\n",
		"**y *x***, ***x* y**, __a__ and _b_, *a **b** c*\n",
		"###### h6\n\n---\n\n![alt *text*](a b.png)\n",
		"- item\n\n  ```cpp\n  int a;\n\n  int b;\n  ```\n- next\n",
	};
	for (const char* text : kTexts)
	{
		const md::Document doc = md::Parse(text);
		const std::string gfm = md::WriteGfm(doc);
		INFO("text: " << text << "\ngfm: " << gfm);
		CHECK(lantern_test_fixtures::Dump(md::Parse(gfm)) == lantern_test_fixtures::Dump(doc));
		CHECK(md::WriteGfm(md::Parse(gfm)) == gfm);
	}
}

TEST_CASE("markdown: GFM output escapes what another parser would read as syntax")
{
	const std::string gfm = md::WriteGfm(md::Parse("<b>raw</b> &amp; http://x.y www.a.b c@d.e ~s~ | x\n\n- [[type:Foo]]\n"));
	CHECK(gfm == "\\<b\\>raw\\</b\\> \\& http\\://x.y www\\.a.b c\\@d.e \\~s\\~ \\| x\n\n- [[type:Foo]]\n");
	const std::string linked = md::WriteGfm(md::Parse("See [[type:Foo#a]] and [[type:Bar|the bar]].\n"), [](const md::Inline& link) {
		md::Inline out;
		out.Kind = md::InlineKind::Link;
		out.Target = "/docs/p/" + link.Target;
		md::Inline label;
		label.Text = link.Text.empty() ? "Foo" : link.Text;
		out.Children.push_back(label);
		return out;
	});
	CHECK(linked == "See [Foo](/docs/p/type:Foo#a) and [the bar](/docs/p/type:Bar).\n");
}

} // namespace lantern_markdown_tests
