---
title: Kinds and the vocabulary
section: reference
order: 1
---

What a kind of entry is called, where its pages go, what its page shows and
which index pages list it is data: the project's **vocabulary**. Every
database carries its project's, and every page - in a site or in a help
panel - is generated from it. `lantern vocabulary` prints a project's.

## Lantern's general kinds

`page`, `module` and its `export`s, `namespace`, `type`, `class`, `member`,
`field`, `method`, `signal`, `function`, `macro`, `constant`, `enum` and its
`enumerator`s, `command` and its `option`s. A project starts from them;
`project:kind(id, fields)` changes a kind's fields or adds a kind,
`project:kinds(list)` replaces the list.

## A kind's fields

| Field | Is |
|---|---|
| `id`, `label` | the kind and what it is called ("Console variable") |
| `folder` | its pages' folder in a site (default its id) |
| `page` | a manual page: its title, then its body |
| `child`, `owners`, `short` | an owned entry (`<kind>:<Owner>.<name>`): listed on its owner's page, its kind line linking the owner, shown by its short name |
| `variants` | a flag that renames it: `{ flag = "Component", label = "Component", strip = "Component" }` |
| `signature` | its signature shown as a fenced block in this language ("" for none) |
| `facts` | the rows of its facts table: `{ label, value }` with `value` one of `type`, `default`, `range`, `chord`, `first-flag`, `script-name`, `flag-suffix` (with `prefix`); `flag` limits a row to entries with that flag; `always` and `empty` show a row whose value is empty |
| `sections` | the tables of its children: `{ title, select, columns }` |
| `typeValues` | an entry whose type names one of this kind lists its values |
| `search` | the search ranking's boost |
| `brief` | coverage: `"always"`, `"never"`, or a list of flags (any of them) |

A `select` is a list of `{ kind, flag, noFlag, documented, topLevel }`; an
entry goes in the first table it fits. A column is `{ header, value }` with
`value` one of `image` (the entry's picture, small), `link`, `link-name`, `link-short`, `link-signature`, `name`,
`type`, `default`, `value`, `brief`, `first-flag`, `chord`, or `flag-suffix` with a
`prefix`: the rest of the entry's first flag that starts with it.

Flags carry what a producer knows of an entry in a form a vocabulary can
select and show: a flag `rank:Greater` puts the entry in a block that selects
`{ kind = "beast", flag = "rank:Greater" }` and shows "Greater" in a column
`{ header = "Rank", value = "flag-suffix", prefix = "rank:" }`. A flag shows
on the entry's page only where a tag names it.

## Index pages

`project:index({ id = "index:<name>", title, intro, blocks, listed })`: each
block is `{ heading, intro, select, columns, sort, group, layout, skipEmpty }`,
its entries sorted by display name, then by `sort` (`name`, `first-flag`, or
`order`: the entries' own `order`, which a producer sets), and shown as
`layout` says:

- `"table"` (the default): one table of `columns`, or one per name prefix
  (`group = "prefix"`);
- `"sections"`: a **catalogue**. Each entry is a section of its own: its name
  as a heading a level below the block's, linking its page; its picture
  beside it; then what its page shows under the title (its brief, body,
  facts and children's tables, its headings moved down to sit under the
  section's). The kind line shows only where the block selects more than one
  kind. One source, two views: the entry's page and the catalogue show the
  same text.

A block's `intro` is Markdown under its heading. An index page with nothing
to list is left out.

A manual page shows an index page in place with a paragraph of only its link,
`![[index:<name>]]`: the index's intro and blocks, under the page's own
heading. So a catalogue can sit in a section of the manual, with prose of its
own around it. An index made for that is `listed = false`: it keeps its page
(a link reaches it) and is left out of the sidebar's and the home page's
lists of index pages.

```cluau
project:index({ id = "index:bestiary", title = "Bestiary", listed = false, blocks = {
	{ heading = "At a glance", sort = "order", select = { { kind = "beast" } },
		columns = { { header = "Beast", value = "link" }, { header = "Rank", value = "flag-suffix", prefix = "rank:" } } },
	{ heading = "The north", intro = "What lives on the fells.", layout = "sections", sort = "order",
		select = { { kind = "beast", flag = "world:north" } } },
} })
```

## Names

- `project:types({ names, templates, stripNamespace, stripSuffix })`: how a
  type reads on a page (exact names, then `{ prefix, label, recurse }`
  templates with `{}` the argument, then the namespace and a suffix dropped).
- `project:constructors({ { prefix, name } })`: a default's constructor by
  the name readers know.
- `project:chords({ keyPrefix, keys, modifiers, none })`: a shortcut's chord
  expression as a label.
- `project:tags({ { flag, text, kinds } })`: the flags a page's kind line
  shows.
