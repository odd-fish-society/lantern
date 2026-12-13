---
title: Getting started
section: guide
order: 0
---

Lantern turns the docs a project already writes - comment blocks above its
declarations, Markdown pages beside its code - into one database, checks
it, and renders it as a static site. An application can show the same pages
in its own help panel through Lantern's C++ core, so the site and the panel
never disagree.

## Install

Download a release for Linux (x86-64) and put `lantern` on your `PATH`:

```
curl -fsSL https://github.com/odd-fish-society/lantern/releases/download/v0.1.0/lantern-v0.1.0-linux-x86_64.tar.gz | tar -xz
./lantern-v0.1.0-linux-x86_64/lantern version
```

In GitHub Actions, `odd-fish-society/lantern/.github/actions/setup-lantern`
installs it (see [[page:projects#publishing]]).

## A first project

```
lantern init mylib
lantern render --serve
```

`init` writes `docs.cluau` (the project file) and `docs/manual/intro.md`
(a first page); `render --serve` builds the site into `site/` and serves it
at http://127.0.0.1:8040/.

A project file names what the docs are made of. A C++ library documenting
its public headers:

```cluau
const lantern = require("@lantern/project")

const project = lantern.project("mylib", {
	title = "mylib",
	version = lantern.versionFrom("include/mylib/version.h"),
	intro = "What mylib is, in a sentence.",
})
project:sections({ { id = "guide", title = "Guide" }, { id = "reference", title = "Reference" } })
project:pages("docs/manual/**/*.md")
project:cpp({ headers = "include/mylib/**/*.h", plain = true })
project:coverage({ baseline = "docs/coverage.baseline.txt" })
```

[[page:docs-cluau]] lists everything a project file declares.

## The commands

| Command | Does |
|---|---|
| `lantern build` | writes the project's database (`<name>.docs.json`) |
| `lantern check` | the gate: every link resolves, every page reads, every entry that needs a brief has one (or is in the baseline), and the project's own rules hold |
| `lantern render` | writes the static site (`--serve` serves it) |
| `lantern serve` | serves a rendered site |
| `lantern combine` | checks several projects' databases as one |
| `lantern init` | starts a project |
| `lantern vocabulary` | prints the project's kinds and index pages as JSON |
| `lantern sources` | fetches the repositories the project reads (`lantern.source`) and prints each one's folder and commit |

`lantern <command> --help` lists a command's options. Every command runs the
project file from its own directory: paths in it are relative to it.

## The coverage gate

`lantern check --init-baseline` writes the list of ids that have no brief
yet; from then on `lantern check` fails on a new undocumented id and on a
row that is documented now. The baseline only shrinks: `--prune` drops the
documented rows and never adds one.
