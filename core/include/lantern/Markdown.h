#pragma once

// Documentation Markdown, parsed into a document tree that every renderer
// shares (Lantern's HTML renderer, a UI's document view) - one parser, so a
// page never differs between them. No dependencies.
//
// The subset: ATX headings, paragraphs, *emphasis* / _emphasis_,
// **strong**, `code`, fenced code (``` or ~~~, with an info string), `-` /
// `*` / `+` and `1.` lists (nested by indentation), block quotes (a first
// line `[!NOTE]`, `[!TIP]`, `[!IMPORTANT]`, `[!WARNING]` or `[!CAUTION]`
// makes a callout; `[!NOTE]- Title` one folded under its title, `[!NOTE]+
// Title` one that folds and starts open, `[!NOTE] Title` a titled one, as
// Obsidian writes them), pipe tables with an alignment row (GitHub's rule: the
// header and the alignment row have as many cells), `---` rules,
// [links](url), <https://autolinks>, ![images](path), the doc links `[[id]]`
// / `[[id|label]]` / `[[id#anchor]]`, and entity references (`&amp;`,
// `&#8212;`). Backslash escapes any punctuation. Raw HTML is text.
//
// Every block carries its source line; what the parser had to guess at (an
// unknown callout kind, a table whose rows disagree, an unclosed fence) is
// a diagnostic, so a checker can report it where it is.

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lantern::md {

	enum class InlineKind : uint8_t
	{
		Text,
		Emphasis,
		Strong,
		Code,
		Link,    // Target = the url, Children = the label
		DocLink, // Target = the doc id, Text = the label ("" = the host's name for the id)
		Image,   // Target = the path, Text = the alt text
	};

	struct Inline
	{
		InlineKind Kind = InlineKind::Text;
		std::string Text;
		std::string Target;
		std::vector<Inline> Children;
	};

	enum class BlockKind : uint8_t
	{
		Heading,   // Level 1-6, Inlines
		Paragraph, // Inlines
		Code,      // Info (the language), Text
		List,      // Ordered, Start, Children = the items
		ListItem,  // Children
		Quote,     // Info = "" or the callout kind (CalloutKinds()), Text = its title ("" for the kind's name),
		           // Level = 0, or 1 folding and open, 2 folded; Children
		Table,     // Rows (the first is the header), Aligns
		Rule,
	};

	enum class Align : uint8_t { Default, Left, Centre, Right };

	struct Block
	{
		BlockKind Kind = BlockKind::Paragraph;
		int Line = 0;  // the block's first source line, 1-based
		int Level = 0;
		bool Ordered = false;
		int Start = 1;
		bool Tight = true; // a list with no blank line between its items
		std::string Info;
		std::string Text;
		std::string Anchor; // a heading's id: its Slug, made unique in its document
		std::vector<Inline> Inlines;
		std::vector<Block> Children;
		std::vector<std::vector<std::vector<Inline>>> Rows; // row -> cell -> inlines
		std::vector<Align> Aligns;
	};

	struct Diagnostic
	{
		int Line = 0; // 1-based
		std::string Message;
	};

	struct Document
	{
		std::vector<Block> Blocks;
		std::vector<Diagnostic> Diagnostics;
	};

	Document Parse(std::string_view markdown);
	std::vector<Inline> ParseInlines(std::string_view text);

	// The callout kinds a `> [!KIND]` quote may name, lower case: note, tip,
	// important, warning, caution (GitHub's set). Any other kind leaves the
	// quote a plain one and is a diagnostic.
	std::span<const std::string_view> CalloutKinds();

	// The inlines as plain text (a heading's anchor text, a search snippet).
	std::string PlainText(const std::vector<Inline>& inlines);
	// A heading's anchor: lower case (ASCII, Latin, Greek and Cyrillic
	// letters), other letters kept as they are, every other run of
	// characters one '-'; "section" when nothing is left.
	std::string Slug(std::string_view text);

	// Unique anchors for one document: the first heading of a text gets its
	// Slug, the next ones `-1`, `-2`, ... (GitHub's rule).
	class SlugSet
	{
	public:
		std::string Next(std::string_view text);

	private:
		std::vector<std::pair<std::string, int>> m_Used;
	};

	// The document's headings in order, at any depth (inside quotes and
	// list items too): what a page's table of contents and its anchors are.
	struct Heading
	{
		int Level = 0;
		int Line = 0;
		std::string Text;   // plain text
		std::string Anchor;
	};
	std::vector<Heading> Outline(const Document& doc);

	// Every inline of the document, depth first in reading order (a link's
	// label after the link, a table's cells row by row), with the block that
	// holds it.
	void ForEachInline(const Document& doc, const std::function<void(const Inline&, const Block&)>& visit);

	// The doc links' targets in reading order, as written (`id` or
	// `id#anchor`); doc links inside code are code, not links.
	std::vector<std::string> DocLinks(const Document& doc);
	// Splits `id#anchor` (the anchor empty when there is none).
	std::pair<std::string_view, std::string_view> SplitAnchor(std::string_view target);

	// Markdown that reads back as `text`, for a generator writing pages: a
	// code span whose backtick run is longer than any inside the text (and
	// padded when the text starts or ends with one), and a fenced block
	// whose fence is longer than any run of backticks inside.
	std::string CodeSpan(std::string_view text);
	std::string CodeFence(std::string_view code, std::string_view info);

	// A doc link's id or label as written inside `[[...]]`: a '|' escaped.
	std::string DocLinkText(std::string_view text);

	// What a doc link is written as: a Link or Text inline put in its place
	// (a DocLink is written back as `[[...]]`).
	using DocLinkWriter = std::function<Inline(const Inline& docLink)>;

	// The document as GitHub-flavoured Markdown that reads back as the same
	// blocks and inlines - with this parser and with a CommonMark/GFM one -
	// for a site that renders Lantern's pages itself. Each paragraph is one
	// line; text escapes every character either parser could read as syntax
	// (raw HTML, entities, strikethrough, GFM's bare-url and e-mail
	// autolinks, a block marker at a paragraph's start); bullets alternate
	// between adjacent lists so they stay apart. Without a writer, doc links
	// stay doc links.
	std::string WriteGfm(const Document& doc, const DocLinkWriter& docLink = {});

	// A link target safe to follow: a relative path or `#anchor`, or one of
	// the schemes http, https, mailto and ftp. (`javascript:`, `data:` and
	// the rest are not.)
	bool IsSafeUrl(std::string_view url);

} // namespace lantern::md
