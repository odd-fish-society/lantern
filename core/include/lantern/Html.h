#pragma once

// A page's Markdown as HTML, for a static site: the parsed document
// (lantern/Markdown.h) written as the body of a page, its doc links
// resolved against a database (lantern/DocModel.h) and made relative to
// the page's folder. A doc link that resolves nowhere is recorded as an
// error and written as a dead link, so a site build can fail on it.
//
// Code blocks are coloured by the caller's highlighter - CodeHighlighter()
// is Lantern's own (lantern/Code.h's tokenizers); without one, code is
// escaped text.

#include "lantern/DocModel.h"
#include "lantern/Markdown.h"

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace lantern::html {

	// A coloured run of a code line: `Class` is the CSS class of its span
	// ("tk-keyword"); an empty class leaves the run plain.
	struct Span
	{
		int Start = 0;
		int Length = 0;
		std::string_view Class;
	};

	// Colours one line of a code block, appending its runs in order. `state`
	// carries a construct across lines (a long comment or string): 0 at a
	// block's first line, then whatever the previous line returned.
	using LineHighlighter = std::function<uint32_t(std::string_view line, uint32_t state, std::vector<Span>& spans)>;

	// The highlighter for a fence's info string ("cluau", "luau"); an empty
	// function leaves the block plain.
	using HighlighterFor = std::function<LineHighlighter(std::string_view info)>;

	// Lantern's highlighter: the tokenizer lantern::code::TokenizerFor gives
	// the language, each token's kind as its CSS class (code::TokenClass).
	HighlighterFor CodeHighlighter();

	// The heading anchors of an id's page (md::Outline's), for checking a
	// `[[id#anchor]]` link.
	using AnchorsOf = std::function<std::vector<std::string>(std::string_view id)>;

	// `&`, `<`, `>` and `"` as entities.
	std::string Escape(std::string_view text);

	// The path from a page at `sitePath` back to the site root: "../" per
	// folder ("type/Foo.html" -> "../").
	std::string RootFor(std::string_view sitePath);

	// Writes the pages of one site. Set the page (`BeginPage`) before
	// rendering its Markdown; the errors collect across pages.
	class Renderer
	{
	public:
		explicit Renderer(const doc::Database& db, HighlighterFor highlight = {});

		// The page being rendered: its id (named by its errors), whose site
		// path places it (its links are relative to its folder).
		void BeginPage(std::string_view id);

		// Checks `[[id#anchor]]` links against the anchors of the target's
		// page; without it an anchor is not checked.
		void SetAnchors(AnchorsOf anchors);

		// Whether a doc link resolves: "home", an index page or an entry
		// (an `#anchor` after the id is not looked at).
		bool Resolves(std::string_view id) const;
		// The text of a link written without a label: the entry's display
		// name, an index page's title, "Home"; the id itself when unknown.
		std::string LabelOf(std::string_view id) const;
		// The link to an id (and its `#anchor`) from the current page.
		std::string Href(std::string_view id) const;

		std::string Inlines(const std::vector<md::Inline>& inlines);
		std::string Blocks(std::span<const md::Block> blocks, bool tight = false);
		std::string Code(const md::Block& block);
		// Parses `markdown` and renders its blocks; the parser's diagnostics
		// are errors ("<page>:<line>: <message>"). A heading below the first
		// level whose next block is a paragraph of only a picture opens a
		// `<section class="pictured">` (an entry of a catalogue, or any
		// section an author gives a picture), closed before the next heading
		// of its level or above: the site shows the picture beside it.
		std::string Page(std::string_view markdown);

		// A page written as Markdown (Markdown()).
		struct GfmPage
		{
			// The page's GitHub-flavoured Markdown.
			std::string Text;
			// Every heading in document order, with the anchor Page gives it
			// and its text as written.
			std::vector<md::Heading> Headings;
		};
		// The page as GitHub-flavoured Markdown, for a site with its own
		// renderer (md::WriteGfm): its doc links resolved as Page resolves
		// them (the same errors), each an absolute link - `base` with
		// "{project}" replaced by the target's project folder, then its
		// doc::PagePath ("/docs/{project}/" -> "/docs/loom/type/loom.Pool");
		// a dead link, an unsafe link or image is its text.
		GfmPage Markdown(std::string_view markdown, std::string_view base);
		// The absolute link to an id (and its `#anchor`) in such a site.
		std::string AbsoluteHref(std::string_view target, std::string_view base) const;

		// The navigation: each section's pages under its title (a section
		// without pages is left out), then the reference's index pages;
		// `current` is marked.
		std::string Sidebar(const std::vector<doc::Section>& sections, std::string_view current) const;

		// `<page>: the link [[id]] names no doc entry`, one per dead link
		// (and one per unknown anchor, unsafe url or parser diagnostic), in
		// the order found (repeats included).
		const std::vector<std::string>& Errors() const { return m_Errors; }

		// The files at the site's root the current page shows or links
		// (`![a](/x.png)` and `[a](/x.png)` are "x.png"), in the order rendered
		// (Page or Markdown; BeginPage clears them; repeats included): the
		// project's files the site carries with the page.
		const std::vector<std::string>& Files() const { return m_Files; }

	private:
		bool HasAnchor(std::string_view id, std::string_view anchor) const;
		// A Markdown link's target as written on the current page: an
		// in-page `#anchor` checked against the page's headings, a relative
		// link to a manual page's source file made the page's link (relative
		// with an empty `base`, else absolute) - both errors when they name
		// nothing; anything else as it is.
		std::string LinkHref(std::string_view target, std::string_view base);
		void ResolveForGfm(std::vector<md::Inline>& inlines, std::string_view base);
		void ResolveForGfm(std::vector<md::Block>& blocks, std::string_view base);
		// The id a link names from the current page (its project's first).
		std::string Target(std::string_view id) const;

		const doc::Database& m_Db;
		HighlighterFor m_Highlight;
		AnchorsOf m_Anchors;
		std::vector<std::string> m_Errors;
		std::vector<std::string> m_Files;
		std::string m_CurrentPage;
		std::string m_Project;
		std::string m_Root;
	};

} // namespace lantern::html
