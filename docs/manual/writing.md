---
title: Writing docs
section: guide
order: 1
---

## Comments

A declaration's doc is the comment block right above it, with no blank line
between. In C++ and cluau it is the `///` lines of the block (`//` lines in
the same block are engineering notes and stay out of the docs); in Luau it is
the `---` lines. A producer told `plain = true` reads a whole `//` (or `--`)
block instead, and a member's or a value's trailing comment on its own line:
for code whose comments already are its user docs.

The first sentence is the **brief** - what tooltips, completion, search and
index tables show. The rest is the body, in Markdown. A sentence ends at a
`.`, `!` or `?` followed by a space or the end; a decimal point, `e.g.`, or a
`.` inside a code span or a doc link does not end it.

Three tags end a block:

- `@see <id>` - a link in the page's "See also" (repeatable).
- `@deprecated <text>` - a warning at the top of the page.
- `@example` - the lines after it are the page's example, fenced as code
  unless they bring their own fence.

## Pages

A manual page is a Markdown file with front matter:

```
---
title: Getting started
section: guide
order: 0
---

The page's text.
```

Its id is `page:<path under docs/manual/, without .md>` (or the front
matter's `id:`); `section` must be one of the project's sections; `order`
places it in its section (then the title). Its brief is the first sentence of
its first paragraph, or the front matter's `description:` when the page opens
on something that reads badly in an index (a fragment, a quote, a table).

## Markdown

Lantern reads the subset documentation uses, the same in the site and in a
help panel:

- `#` headings (each gets an anchor: its words in lower case joined by `-`,
  letters in any script kept; a second heading of the same words gets `-1`);
- paragraphs, `*emphasis*`, `**strong**`, `***both***`, `` `code` ``;
- fenced code (``` or ~~~) with a language, coloured for cluau, Luau and
  Paradox script (`pdx`, `paradox`, `jomini`);
- lists (`-`, `*`, `+`, `1.`), nested by indentation; only a list starting at
  1 interrupts a paragraph;
- block quotes, and callouts: `> [!NOTE]`, `[!TIP]`, `[!IMPORTANT]`,
  `[!WARNING]`, `[!CAUTION]`; a title after the marker names it
  (`> [!TIP] Mind the gap`), and `-` folds it shut under its title
  (`> [!NOTE]- For modders`), `+` folds it open, as Obsidian writes them
  (the Markdown export keeps them so; GitHub shows them as quotes);
- pipe tables with an alignment row (`|:--|--:|`); the header and the
  alignment row have as many cells;
- `---` rules, `[links](url)`, `<https://autolinks>`, `![images](path)`,
  entity references (`&amp;`, `&#8212;`), backslash escapes.

Raw HTML is text. A link's target is a path or an http(s), mailto or ftp url
(`javascript:` and the like are refused). A picture or a link at the site's
root (`![a map](/images/map.png)`, `[the full map](/images/map.png)`) is the
project's file of that path: the site and the Markdown export carry it, and
the link works from any page however deep. A table whose header cells are
all empty (a table of names and values) is drawn without a header row. A
heading below the title whose next paragraph is only a picture makes a
**pictured section**, up to the next heading of its level or above: the site
shows the picture small beside it and its tables the column's width below
(each entry of a catalogue is one; see [[page:vocabulary#index-pages]]). A
paragraph of only `![[index:<name>]]` shows that index page in place. What
the parser had to guess at - an
unknown callout, a table whose rows disagree, an unclosed fence - is a
finding of `lantern check`.

## Doc links

`[[id]]` links an entry by its id (`[[type:mylib::Pool]]`), labelled with the
entry's name; `[[id|label]]` gives the label; `[[id#anchor]]` links a heading
of the entry's page. `[[home]]` is the home page, `[[index:types]]` an index
page. A link that resolves nowhere fails `lantern check` and `lantern render`.
Another project's entry is `[[project/id]]` (see [[page:projects]]).
