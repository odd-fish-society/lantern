# Changelog

Each release is an annotated tag (`v0.x.0`, or `v0.x.y` for a release of
fixes only) whose message is the entry below. Versions before 1.0 may change
the API; every entry says what callers need to change.

## 0.1.0 (unreleased)

The first release: TinyEngine's documentation core as a library of its own,
moved with its history from Wisp's repository (the Markdown parser) and
TinyEngine's (the doc model and the site's renderer).

- `lantern/Markdown.h` (`lantern::md`, Wisp's `wisp::doc`): the parser,
  unchanged.
- `lantern/DocModel.h` (`lantern::doc`, TinyEngine's `assetio::doc`): the
  comment reader, the entry and database JSON forms, `LinkIds`, the
  `Database`, and the page, index and home Markdown. `HomeMarkdown` takes the
  home page's title (it was "TinyEngine documentation"). TinyEngine keeps its
  own parts: the `.ctasset` wrap of a database, its leak and reference
  markers, and the cluau class reader.
- `lantern/Html.h` (`lantern::html`, tinydoc's site renderer): `Renderer`
  writes a page's Markdown as HTML with its doc links resolved and made
  relative to the page, records dead links, and builds the sidebar; a code
  block's colours come from a `HighlighterFor` the caller passes (a line at
  a time, with a state carried across lines), so the core needs no
  tokenizer.
- Builds with Kiln 0.6 or later; the suite is on hamr 0.2.2.
