# Lantern

Lantern is a documentation system for C++ projects and their scripts: it
reads the docs a project writes where it writes them (`///` lines above a
declaration, Markdown pages with front matter) into one database, checks
that every link resolves, and renders the same pages as a static site or in
an application's own help panel, so the two never disagree.

Lantern was written for [TinyEngine](https://github.com/Aosiee/TinyEngine)
and the libraries around it, and knows nothing about any of them.

Today Lantern is its core, `lantern/core`, a C++20 library with RapidJSON as
its only dependency:

- **`lantern/Markdown.h`** (`lantern::md`): the Markdown of documentation
  parsed into a document tree - ATX headings, paragraphs, emphasis, code
  spans and fenced code with its language, nested lists, block quotes and
  callouts (`> [!NOTE]`, `[!TIP]`, `[!WARNING]`), pipe tables with
  alignment, rules, links, images and the doc links `[[id]]` /
  `[[id|label]]`. Raw HTML is text.
- **`lantern/DocModel.h`** (`lantern::doc`): the user doc of a declaration
  (`UserDocLines`: the `///` lines of the comment block above it; `//`
  notes in the block are skipped), split into its brief (the first
  sentence) and body with the `@see`, `@deprecated` and `@example` tags
  (`ParseComment`); the entry and its JSON forms (a fragment, a database
  with its sections); the merged `Database` with lookups, children,
  backlinks and ranked search; and the Markdown of every page: an entry's
  (`PageMarkdown`), the reference indexes (`IndexMarkdown`) and the home
  page (`HomeMarkdown`), with their site paths (`SitePath`).
- **`lantern/Html.h`** (`lantern::html`): a page's Markdown as HTML for a
  static site, doc links resolved against the database and made relative
  to the page, a dead link reported, code blocks coloured by a highlighter
  the caller supplies.

The kinds of entry (`type`, `member`, `enum`, `cvar`, `cmd`, `page`, ...)
and their labels and index pages are a built-in table for now. The command
line tool, scripted in [cluau](https://github.com/odd-fish-society/cluau),
comes next.

## A taste

```cpp
#include "lantern/DocModel.h"
#include "lantern/Html.h"

const lantern::doc::Comment c = lantern::doc::ParseComment(lantern::doc::UserDocLines(headerLines, declarationLine));

lantern::doc::Database db;
db.Add(entries);                                  // every fragment, merged by id
lantern::html::Renderer renderer(db);
renderer.BeginPage("type:Foo");
const std::string body = renderer.Page(lantern::doc::PageMarkdown(*db.Find("type:Foo"), db));
if (!renderer.Errors().empty())
    ...                                           // a [[link]] that names nothing
```

## Building

C++20 and RapidJSON, and for the suite hamr's C++ test library. Linux is
what is checked today; nothing in Lantern is Linux-specific.

With [Kiln](https://github.com/odd-fish-society/kiln) 0.6 or later:

```sh
kiln build lantern_tests
.kiln/out/linux-release/bin/lantern_tests
```

Kiln fetches RapidJSON and hamr at the commits `kiln.workspace.cluau` pins
into the checkout's `.kiln/` folder; `--dependency rapidjson=<dir>` and
`--dependency hamr=<dir>` use local checkouts instead. `--config dev`,
`dev-asan`, `dev-ubsan`, `dev-tsan` and `dev-asan-ubsan` build without
optimisation and with the sanitizers they name, and `--feature werror=1`
makes warnings errors, as CI builds. A Kiln workspace uses Lantern by
checking it out inside itself and including its workspace, enabling the
`lantern` plugin and depending on `lantern/core`; a rapidjson or hamr plugin
it already has is used instead of Lantern's wrappers.

The suite, side by side, runs through
[hamr](https://github.com/odd-fish-society/hamr): `hamr run` builds it with
Kiln (`--set kilnConfig=dev-asan-ubsan` for the sanitizers).

## Branches and releases

`main` holds releases only, each one tagged. New work is built on a stream
branched from `dev`, lands on `dev` once it passes locally, and is checked
there by CI; when enough has gathered, `dev` becomes the next release. See
[`CONTRIBUTING.md`](CONTRIBUTING.md).

## License

Lantern is released under the Odd Fish Society License ([`LICENSE`](LICENSE)), which is
MIT with one added condition. A product that includes Lantern credits it in its credits,
about box or documentation, as "Uses Lantern - Copyright (c) 2026 Odd Fish Society /
Felipe Lara". A product that uses several Odd Fish Society libraries can credit them
together, on one line or several, such as "Uses kiln, cluau and lantern - Copyright (c)
2026 Odd Fish Society / Felipe Lara". No logo or splash screen is required.
