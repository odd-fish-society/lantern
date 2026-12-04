# Lantern

Lantern is a documentation system for C++ projects and their scripts: it
reads the docs a project writes where it writes them (comment blocks above
its declarations, Markdown pages with front matter, a command-line tool's
help) into one database, checks it - every link resolves, every page reads,
every entry that needs a brief has one - and renders the same pages as a
static site or in an application's own help panel, so the two never
disagree. Several projects' databases combine into one site, their links
into each other checked.

Lantern was written for [TinyEngine](https://github.com/Aosiee/TinyEngine)
and the libraries around it. What a project calls its kinds of entry, what
their pages show and which index pages list them is the project's own data
(its *vocabulary*), so Lantern holds no project's words.

- **The tool, `lantern`** - [cluau](https://github.com/odd-fish-society/cluau)'s
  runtime with the core built in: `lantern build`, `check`, `render`
  (`--serve`), `combine`, `init`. A project describes its docs in a
  `docs.cluau`; its producers read C++ public headers, cluau classes, script
  modules, `.d.luau` declarations, Markdown pages, a CLI's help and JSON
  fragments any other tool writes.
- **The C++ libraries**, for an application's help panel (C++20, RapidJSON):
  - `lantern/core`: the Markdown parser (`lantern/Markdown.h`: a document
    tree with source lines, diagnostics and unique heading anchors), the doc
    model (`lantern/DocModel.h`: entries, databases, vocabularies, the
    comment reader, the merged database's lookups and search, the Markdown
    of every page), the HTML renderer (`lantern/Html.h`) and the script
    producers (`lantern/Scripts.h`);
  - `lantern/code`: the Luau and cluau tokenizers (`lantern/Code.h`), for
    code colouring;
  - `lantern/cpp`: the C++ header scanner (`lantern/Cpp.h`).

The manual (`docs/manual/`, and the site every release publishes) covers
the project file, writing docs, the vocabulary, combinations and publishing.

## A taste

```cluau
// docs.cluau
const lantern = require("@lantern/project")

const project = lantern.project("mylib", { title = "mylib", version = lantern.versionFrom("include/mylib/version.h") })
project:sections({ { id = "guide", title = "Guide" } })
project:pages("docs/manual/**/*.md")
project:cpp({ headers = "include/mylib/**/*.h", plain = true })
project:coverage({ baseline = "docs/coverage.baseline.txt" })
```

```
lantern check
lantern render --serve
```

## Building

C++20 and RapidJSON; the tool embeds cluau's runtime (and Luau), and the
suite uses hamr's C++ test library. Linux is what is checked today.

With [Kiln](https://github.com/odd-fish-society/kiln) 0.6 or later:

```sh
kiln build lantern lantern_tests
.kiln/out/linux-release/bin/lantern_tests
sh tests/tool/run.sh .kiln/out/linux-release/bin/lantern
```

Kiln fetches cluau (with Luau), RapidJSON and hamr at the commits `kiln.workspace.cluau` pins
into the checkout's `.kiln/` folder; `--dependency rapidjson=<dir>` and
`--dependency hamr=<dir>` use local checkouts instead. `--config dev`,
`dev-asan`, `dev-ubsan`, `dev-tsan` and `dev-asan-ubsan` build without
optimisation and with the sanitizers they name, and `--feature werror=1`
makes warnings errors, as CI builds; `--feature static_runtime=1` links the
C++ runtime into the tool, as releases do. A Kiln workspace uses Lantern by
checking it out inside itself and including its workspace, enabling the
`lantern` plugin and depending on `lantern/core` (and `lantern/code`,
`lantern/cpp`); a cluau, rapidjson or hamr plugin it already has is used
instead of Lantern's.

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
