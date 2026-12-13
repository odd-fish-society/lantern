---
title: Projects, combinations and publishing
section: reference
order: 2
id: projects
---

## Ids

An id is `<kind>:<qualified name>` inside its project (`type:loom::Pool`)
and `<project>/<kind>:<name>` from outside it (`loom/type:loom::Pool`). A
database records its project, its version, its commit and the projects its
links reach, at the versions it was built against.

## Paths

Each id has one page, at `<kind folder>/<name>.html` (a manual page under
`manual/`, an index page under `index/`, a project's home at `index.html`).
In the name, `::` is a `.` (`type:loom::Pool` is `type/loom.Pool.html`), a
`/` is a folder and a leading `@` is dropped (`module:@std/csv` is
`module/std/csv.html`), and any other byte than letters, digits, `.`, `-`
and `_` is `~` and its hex. Two ids of a project that only differ by `::`
and `.`, or by a leading `@`, would share a page, so `build`, `check`,
`combine` and `render` refuse them.

## Links between pages

Besides doc links, a manual page may link another manual page by its source
file (`[the syntax](syntax.md#classes)`, relative to the page's own file) -
the site links the page - and a heading of its own page (`[below](#usage)`).
`check`, `render` and the export check both: the file must be a manual
page's source, and the anchor one of the target page's headings (Lantern's
anchors: `` `@std/task` `` is `#std-task`, not GitHub's `#stdtask`).

## Combinations

Several projects' databases make one site: `lantern render a.json b.json`
puts the first project at the root and each other one under its own folder,
with a home page and a sidebar per project and a list of the projects.
`lantern combine a.json b.json` checks the combination: a link into a
project it leaves out fails, and so does a link to an id the included
version lacks (the error names the version the link was made against).

`lantern build` and `check` leave a link into a project no `--dep` brings to
the combination, so each project builds alone.

## Publishing

A release workflow builds the site and the database, attaches the database
to the release (`<project>-<version>.docs.json`) and publishes the site to
the repository's GitHub Pages, under the version and as `latest`:

```yaml
- uses: odd-fish-society/lantern/.github/actions/setup-lantern@v0.1.0
  with:
    version: 0.1.0
- run: |
    lantern check
    lantern build --out "dist/mylib-$TAG.docs.json"
    lantern render --out site
- uses: odd-fish-society/lantern/.github/actions/publish-site@v0.1.0
  with:
    site: site
    version: ${{ env.TAG }}
```

The repository's Pages setting serves the `gh-pages` branch.

## Sites with their own renderer

A site that renders Markdown itself takes the pages as Markdown:

```sh
lantern render --format markdown --out docs mylib-v1.2.0.docs.json other-v0.3.0.docs.json
```

Every project gets a folder, `docs/<project>/`, with a `.md` per page (its
path without `.html`, the home page `index.md`) and a `manifest.json`. The
pages are the ones the HTML site has, as GitHub-flavoured Markdown that any
CommonMark or GFM parser reads as Lantern does: raw HTML, entities, bare
URLs and other syntax in text are escaped, and every doc link is an
ordinary link, `--base` (default `/docs/{project}/`) with `{project}` the
target's project, then the target's path: `[[type:loom::Pool]]` is
`[loom::Pool](/docs/loom/type/loom.Pool)`, and so is a relative link to
another manual page's source file (`[setup](guide/setup.md#install)`). A
link that resolves nowhere, or an anchor no heading of its page has, fails
the export.

The manifest (`schema` 1; a site should refuse a schema it does not know)
holds the project's `version`, `commit`, `build` and `reached` projects;
its `sections`, each with its pages' ids in order; its `indexes`; the
`searchBoosts` of its kinds; its `images`, the pictures and other files it wrote; and its
`pages`, each with:

- `id` (always `<project>/<kind>:<name>`), `role` (`home`, `index`,
  `page` for a manual page, `entry`), `path` and `file`;
- `title`, and for an entry or a manual page its `name`, `kind`,
  `kindLabel`, `brief` and `source` (`path:line`);
- `image`: an entry's picture, its path under the project's folder (the
  export writes the picture there, and the page links it at `--base` and
  that path);
- `headings`: every heading of the page in order, with its `level`, `text`
  and `anchor` - Lantern's anchors, which the page's links use. A site
  gives the page's headings these ids rather than making its own.
