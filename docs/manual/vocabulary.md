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
`type`, `default`, `value`, `brief`, `first-flag`, `chord`.

## Index pages

`project:index({ id = "index:<name>", title, intro, blocks })`: each block is
`{ heading, select, columns, sort, group, skipEmpty }` - sorted by display
name, then by `sort` (`name` or `first-flag`), as one table or one per name
prefix (`group = "prefix"`). An index page with nothing to list is left out.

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
