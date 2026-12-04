---
title: The project file
section: reference
order: 0
---

`docs.cluau` is a cluau script that declares a project; the commands run it
from its directory, then do their work.

```cluau
const lantern = require("@lantern/project")
const project = lantern.project("<name>", { ... })
```

## `lantern.project(name, options)`

| Option | Is |
|---|---|
| `title` | what the site calls the project (every page's title suffix) |
| `brand` | the top bar's name (default `<title> docs`) |
| `homeTitle` | the home page's heading (default `<title> documentation`) |
| `intro` | the home page's text |
| `footer` | every page's footer: text, or a function of `{ count, build }` |
| `site` | where `lantern render` writes (default `site`) |
| `version` | the version the database records |

## What the docs are made of

| Method | Adds |
|---|---|
| `project:sections(list or file)` | the manual's sections: `{ { id, title }, ... }`, or a `_sections.json` |
| `project:pages(glob, { plugin })` | Markdown pages with front matter |
| `project:fragments(glob)` | entries another tool wrote (a `{"entries": [...]}` JSON fragment) |
| `project:databases(glob)` | built databases (`lantern render` and `check` read them instead of building) |
| `project:cpp({ headers, plain, skip, documentedOnly })` | C++ public headers: namespaces, classes and structs, members, functions, enums and their values, aliases, constants, documented macros (`skip`: internal namespaces, default `detail`) |
| `project:cluau({ files, hooks, attributes })` | cluau classes: the class, its fields (`@export` and the other attributes as flags), signals and methods (`hooks`: methods the host calls, left out) |
| `project:modules({ files, name, plain })` | a module's exports: `function M.name` and `export type`, the module documented by the comment it starts with (`name`: the module's require name from its path) |
| `project:declarations({ files, plain })` | a `.d.luau` file: `declare function`, `declare name: { ... }`, `declare class`, types |
| `project:commands({ tool, help, command, commandWrapped, options, option, commandHelp, skip })` | a command-line tool's commands and options, read from its help (the patterns are Luau patterns; the defaults read Lantern's own help) |
| `project:producer(name, fn)` | entries a function returns |

## The gate

| Method | Does |
|---|---|
| `project:coverage({ baseline, needsBrief })` | the coverage gate: which entries need a brief (default: the kind's rule) and the shrink-only baseline |
| `project:rule(name, fn)` | a rule run over every entry: `fn(entry, report)`, `report(message)` a finding |

## The site

`project:siteFiles({ [dest] = source })` copies files into the site (fonts the
style uses, images).

## The vocabulary

`project:kind(id, fields)`, `kinds(list)`, `index(page)`, `indexes(list)`,
`tags(list)`, `types(spec)`, `constructors(list)`, `chords(spec)`: see
[[page:vocabulary]].

## Values

`lantern.var(name, default)` reads `--set name=value` from the command line.
`lantern.versionFrom(file)` is the first `X.Y.Z` in a file.
`lantern.firstSentence`, `parseComment`, `userDocLines` and `readEntries`
are the comment reader and the fragment reader, for a producer of your own.
