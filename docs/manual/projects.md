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
