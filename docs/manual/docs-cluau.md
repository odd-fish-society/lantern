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
| `theme` | the site's look: `reference` (the default: monospace, a help panel's) or `prose` (a manual's or a wiki's: proportional text, monospace code) |
| `stylesheet` | a stylesheet of the project's (its path), loaded after the site's as `custom.css` |
| `home` | the home page as cards: `start`, a list of `{ title, text, link }` cards where a first-time reader begins (under the intro), and `reference`, the index pages in groups `{ title, links }`; then a card for each section. Without it the home page lists every page |
| `images` | entries' pictures: `{ cache, size }`, the cache's folder (default `images`) and the size every converted picture is fitted within; see below |

## What the docs are made of

| Method | Adds |
|---|---|
| `project:sections(list or file)` | the manual's sections: `{ { id, title, description }, ... }` in reading order, or a `_sections.json`; a `description` is the section's line on a home page of cards |
| `project:pages(glob, { plugin })` | Markdown pages with front matter |
| `project:fragments(glob)` | entries another tool wrote (a `{"entries": [...]}` JSON fragment) |
| `project:databases(glob)` | built databases (`lantern render` and `check` read them instead of building) |
| `project:cpp({ headers, plain, skip, documentedOnly })` | C++ public headers: namespaces, classes and structs, members, functions, enums and their values, aliases, constants, documented macros (`skip`: internal namespaces, default `detail`) |
| `project:cluau({ files, hooks, attributes })` | cluau classes: the class, its fields (`@export` and the other attributes as flags), signals and methods (`hooks`: methods the host calls, left out) |
| `project:modules({ files, name, plain })` | a module's exports: `function M.name` and `export type`, the module documented by the comment it starts with (`name`: the module's require name from its path) |
| `project:declarations({ files, plain })` | a `.d.luau` file: `declare function`, `declare name: { ... }`, `declare class`, types |
| `project:commands({ tool, help, command, commandWrapped, options, option, commandHelp, skip })` | a command-line tool's commands and options, read from its help (the patterns are Luau patterns; the defaults read Lantern's own help) |
| `project:paradox({ roots, keys, base, language, game, sets, only })` | a Paradox game's mods (Crusader Kings III's preset built in): decisions, interactions, traits, buildings, events and the rest under their in-game names, scripted effects, triggers and values documented by their comments. It returns the way to the mods as read, for a producer of the project's own; see [[page:paradox]] |
| `project:producer(name, fn)` | entries a function returns |

## The gate

| Method | Does |
|---|---|
| `project:coverage({ baseline, needsBrief })` | the coverage gate: which entries need a brief (default: the kind's rule) and the shrink-only baseline |
| `project:rule(name, fn)` | a rule run over every entry: `fn(entry, report)`, `report(message)` a finding |

## The site

`project:siteFiles({ [dest] = source })` copies files into the site (fonts the
style uses, images). The site's stylesheet names JetBrains Mono as
`fonts/JetBrainsMono-Regular.ttf`, `-Medium.ttf` and `-SemiBold.ttf`: ship
them at those paths and the site uses them; a font that is not shipped is
left out of the stylesheet, and the reader's own monospace font shows.

Every page of the site has these reading aids, and reads the same without
them (they are the site's, not the Markdown's: a help panel shows none):

- **Breadcrumbs**: above a page's title, home and its section (a manual
  page), the index page that lists it and the block it is in (an entry: the
  first index page whose blocks select its kind), or the home page's
  reference (an index page).
- **A folded sidebar**: each section folds; the current page's is open, the
  others stay as the reader left them (on the home page, the first is open).
  An entry's page, which is not in the sidebar, marks the index page its
  breadcrumbs lead to.
- **On this page**: a page with two sections and three headings or more lists
  its second- and third-level headings beside the text, or folded under the
  title on a narrow screen.
- **Linked from**: an entry's page ends with the pages that link it, a list
  when they are of one kind, else a line per kind (the manual's pages first).
- **Previews**: hovering a link to an entry shows its kind, name and brief.
- **Filters**: a table of twelve rows or more gets a filter box (every word
  must match the row).
- **Previous and next**: a page in the sidebar links the pages before and
  after it in its section; at a section's end, the next section's first page
  (and at its start, the last page of the one before), as a book reads.
- **Search**: the box in the top bar (`/` focuses it) matches the whole
  query against names, and its words one by one (without the words a
  question is made of: "how do I") against names, briefs and a manual
  page's headings and opening, so "how do I become a magus" finds the page
  that answers it. Briefs show as plain text; a query that finds nothing
  says so.
- On a narrow screen the sidebar is a menu (the top bar's button).

The prose theme's faces are CSS variables (`--prose-font`, `--ui-font`): a
project's `stylesheet` can set its own.

## Pictures

An entry's `image` field names a picture of it (an icon, an illustration): a
path from the project's folder, which a producer or a fragment gives. A build
puts every picture in the project's **image cache** (`images/`)
as a file the site can show: a `.dds` texture (the format of games'
interface icons: BC1 to BC5, or uncompressed) is converted to a PNG, a
picture a browser shows already (PNG, JPEG, GIF, SVG, WebP) is copied. A
query picks part of a `.dds` or scales it:
`icons/x.dds?frames=4&frame=1&size=120` is the first of four frames side by
side, fitted within 120 pixels. The entry then names the cached file. A
picture of another format, a query on one that is only copied, and a frame
that is not one of the strip's are reported, and the entry has no picture.

The site shows an entry's picture beside the start of its page (a wide one,
an illustration, as a banner over it), in an index's `image` column, in
search results and in link previews.

Keep the cache with the docs (commit it): a build that cannot find a
picture's source - in CI, a game's own files are not there - uses the cached
file an earlier build made, and reports (`note:`) only a picture it finds
nowhere (a check reports the same, and writes nothing). A converted file is
made again only when its source is newer. A cached file is named from its
source's folder and stem (`icons/x.dds` is `images/icons/x.png`): two sources
that would share a name are reported, and the second has no picture.

## Sources

A project can read another repository - the code or the mod it documents -
fetched when it builds, so the docs can live in a repository of their own:

```cluau
const mod = lantern.source("my-mod", { git = "https://github.com/me/my-mod.git", ref = "main" })
project:paradox({ roots = { mod .. "/my_mod" } })
```

`lantern.source(name, spec)` returns the source's folder: a clone in
`.lantern/sources/<name>` (made on first use; `--depth 1`), fetched again
once it is older than `every` seconds (default 600). `--set pull=always`
fetches every time, `--set pull=never` never, and `--set source.<name>=<dir>`
uses your own checkout instead. With `path` and no `git` the folder is used
as it is. A fetch that fails keeps the clone there, with a warning.
`lantern sources` fetches every source now and prints its folder and commit;
`lantern.sources()` lists them (`{ name, path, git, ref, commit }`), for a
footer that says what the docs were built from.

## The vocabulary

`project:kind(id, fields)`, `kinds(list)`, `index(page)`, `indexes(list)`,
`tags(list)`, `types(spec)`, `constructors(list)`, `chords(spec)`: see
[[page:vocabulary]].

## Values

`lantern.var(name, default)` reads `--set name=value` from the command line.
`lantern.versionFrom(file)` is the first `X.Y.Z` in a file.
`lantern.firstSentence`, `parseComment`, `userDocLines` and `readEntries`
are the comment reader and the fragment reader, for a producer of your own.
