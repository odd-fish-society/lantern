# Changelog

Each release is an annotated tag (`v0.x.0`, or `v0.x.y` for a release of
fixes only) whose message is the entry below. Versions before 1.0 may change
the API; every entry says what callers need to change.

## 0.1.0: one documentation system for a project and the libraries around it

The first release: one documentation system for a project and the libraries
around it, whole or in part.

- **The core** (`lantern/core`), moved with its history from Wisp's
  repository (the Markdown parser, Wisp's `wisp::doc`) and TinyEngine's (the
  doc model, `assetio::doc`, and the site's renderer):
  - `lantern/Markdown.h`: GitHub's table rule (a header and an alignment row
    of as many cells), only a list starting at 1 interrupts a paragraph,
    link targets with nested parentheses and titles, `***both***`, entity
    references, `<https://autolinks>`, GitHub's five callouts (another is a
    plain quote and a diagnostic), lazy quote lines; every block has its
    source line (`Block::Line`) and a heading its unique anchor
    (`Block::Anchor`: Unicode letters kept, `-1`/`-2` on a repeat;
    `md::Outline`, `md::SlugSet`); `Document::Diagnostics` (an unknown
    callout, a table whose rows disagree, an unclosed fence);
    `md::ForEachInline`, `md::DocLinks`, `md::SplitAnchor`, `md::IsSafeUrl`,
    `md::CodeSpan`/`CodeFence`.
  - `lantern/DocModel.h`: the kinds are data - a `Vocabulary` (kinds, tags,
    index pages, type names, constructors, chords) in every database
    (schema 2; a newer schema is refused), Lantern's general kinds
    (`Vocabulary::General()`) when a database has none; ids with projects
    (`<project>/<kind>:<name>`), a `Database` of several projects
    (`AddFile`, `Resolve`, per-project sections and index pages), databases
    recording their project, version, commit and the projects their links
    reach; `DisplayName`, `KindLabel`, `TypeLabel`, `ChordLabel`,
    `DefaultLabel` and `SitePath` take the vocabulary (or the database);
    `LinkIds` reads links through the parser (a link in code is code); a
    brief never ends inside code or a doc link; `@example` is fenced; a
    hexadecimal default keeps its `f`; site paths are injective (`~XX`) and
    stay in their folder; children and backlinks are indexed.
  - `lantern/Html.h`: `[[id#anchor]]` links (checked with `SetAnchors`), a
    highlighter's spans clamped, unsafe link targets refused, the parser's
    diagnostics reported as errors, `CodeHighlighter()`, per-project
    sidebars.
  - `lantern/Scripts.h`: the cluau class, module and `.d.luau` producers.
- **`lantern/code`**: the Luau and cluau tokenizers (`lantern/Code.h`), moved
  from Wisp with their history.
- **`lantern/cpp`**: the house-style C++ header scanner (`lantern/Cpp.h`),
  with a golden per library (loom, Hearth, tmath, hamr's `test.h`, Wisp).
- **The tool, `lantern`**: cluau's runtime with `@lantern/native` and the
  standard library built in; `build`, `check`, `render`, `serve`, `combine`,
  `init`, `vocabulary`; a project's `docs.cluau` (`@lantern/project`):
  sections, pages, fragments, databases, the C++, cluau, module,
  declaration and command producers, rules, the coverage gate with its
  shrink-only baseline, the vocabulary, site files.
- **Publishing**: `.github/actions/setup-lantern` (a released binary on PATH)
  and `.github/actions/publish-site` (a site to GitHub Pages, versioned and
  `latest`); each release attaches its docs database and the tool.
- Builds with Kiln 0.7 or later on cluau 0.36.2; the suite is on hamr.
