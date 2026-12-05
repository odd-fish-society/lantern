#!/bin/sh
# The tool on its fixture projects: alpha links into beta; a combination of
# the two builds and renders, alpha alone does not combine, and the broken
# project fails its check with each of its faults named.
#
#   tests/tool/run.sh <lantern binary>
set -eu
LANTERN=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
HERE=$(cd "$(dirname "$0")" && pwd)
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
fail() { echo "tool test: $*" >&2; exit 1; }
expect() { grep -qF -- "$2" "$1" || { cat "$1" >&2; fail "expected: $2"; }; }

"$LANTERN" version | grep -q '^lantern 0\.' || fail "version"

cd "$HERE/beta"
"$LANTERN" build --out "$OUT/beta.json" > "$OUT/log" || { cat "$OUT/log"; fail "beta build"; }
cd "$HERE/alpha"
"$LANTERN" build --out "$OUT/alpha.json" > "$OUT/log" || { cat "$OUT/log"; fail "alpha build"; }
expect "$OUT/alpha.json" '"project": "alpha"'
expect "$OUT/alpha.json" '"version": "0.3.0"'
expect "$OUT/alpha.json" '"reached": ['
expect "$OUT/alpha.json" '"label": "Field"'
"$LANTERN" check > "$OUT/check" || { cat "$OUT/check"; fail "alpha check"; }
expect "$OUT/check" "0 finding(s)"

# The combination resolves alpha's links into beta; alpha alone does not.
"$LANTERN" combine "$OUT/alpha.json" "$OUT/beta.json" > "$OUT/log" 2>&1 || { cat "$OUT/log"; fail "combine"; }
if "$LANTERN" combine "$OUT/alpha.json" > "$OUT/log" 2>&1; then fail "alpha alone combined"; fi
expect "$OUT/log" "goes into beta, which this combination does not include"

# A combined site: alpha at the root, beta under beta/, a project list.
"$LANTERN" render --out "$OUT/site" "$OUT/alpha.json" "$OUT/beta.json" > "$OUT/log" 2>&1 || { cat "$OUT/log"; fail "render"; }
for f in index.html manual/intro.html type/Alpha.html beta/index.html beta/type/Beta.html beta/member/Beta.size.html search.json; do
	[ -f "$OUT/site/$f" ] || fail "render: no $f"
done
expect "$OUT/site/type/Alpha.html" 'href="../beta/type/Beta.html"'
expect "$OUT/site/manual/intro.html" 'href="../type/Alpha.html#members"'
expect "$OUT/site/manual/intro.html" '<h2 id="usage-1">Usage</h2>'
expect "$OUT/site/index.html" '<h2>Projects</h2>'
expect "$OUT/site/beta/type/Beta.html" 'href="../../beta/member/Beta.size.html"'
expect "$OUT/site/manual/more/more.html" 'href="../../manual/intro.html#usage-1"'
expect "$OUT/site/manual/more/more.html" 'href="#here"'

# The Markdown export: every project in its own folder, links absolute and
# without an extension, a manifest per project.
"$LANTERN" render --format markdown --out "$OUT/md" "$OUT/alpha.json" "$OUT/beta.json" > "$OUT/log" 2>&1 || { cat "$OUT/log"; fail "markdown"; }
for f in alpha/index.md alpha/manual/intro.md alpha/type/Alpha.md alpha/manifest.json beta/index.md beta/type/Beta.md beta/member/Beta.size.md beta/manifest.json; do
	[ -f "$OUT/md/$f" ] || fail "markdown: no $f"
done
expect "$OUT/md/alpha/manual/intro.md" '(/docs/alpha/type/Alpha#members)'
expect "$OUT/md/alpha/manual/intro.md" '(/docs/beta/)'
expect "$OUT/md/alpha/manual/intro.md" '(/docs/alpha/function/alpha.make)'
expect "$OUT/md/beta/type/Beta.md" '(/docs/beta/member/Beta.size)'
expect "$OUT/md/alpha/manual/more/more.md" '[the usage](/docs/alpha/manual/intro#usage-1)'
expect "$OUT/md/alpha/manual/more/more.md" '[the intro](/docs/alpha/manual/intro)'
expect "$OUT/md/alpha/manual/more/more.md" '[this part](#here)'
expect "$OUT/md/alpha/manifest.json" '"schema": 1'
expect "$OUT/md/alpha/manifest.json" '"id": "alpha/page:intro"'
expect "$OUT/md/alpha/manifest.json" '"role": "home"'
expect "$OUT/md/alpha/manifest.json" '{ "level": 2, "text": "Usage", "anchor": "usage-1" }'
"$LANTERN" render --format markdown --base 'https://docs.test/{project}/' --out "$OUT/md2" "$OUT/alpha.json" "$OUT/beta.json" > "$OUT/log" 2>&1 || { cat "$OUT/log"; fail "markdown --base"; }
expect "$OUT/md2/alpha/type/Alpha.md" '(https://docs.test/beta/type/Beta)'
printf '{ "entries": [ { "id": "type:Loose", "kind": "type", "name": "Loose", "brief": "No project." } ] }' > "$OUT/loose.json"
if "$LANTERN" render --format markdown --out "$OUT/md4" "$OUT/loose.json" > "$OUT/log" 2>&1; then fail "markdown: a database without a project exported"; fi
expect "$OUT/log" "the database names no project"
if "$LANTERN" render --format markdown --out "$OUT/md3" "$OUT/alpha.json" > "$OUT/log" 2>&1; then fail "markdown: alpha alone exported"; fi
expect "$OUT/log" "the link [[beta/home]] names no doc entry"

# The broken project: every fault named.
cd "$HERE/broken"
if "$LANTERN" check > "$OUT/check" 2>&1; then fail "broken passed its check"; fi
expect "$OUT/check" "the link [[type:Nope]] names no doc entry"
expect "$OUT/check" "an unknown callout kind [!DANGER]"
expect "$OUT/check" "a table's header row has 3 cells but its alignment row has 2"
expect "$OUT/check" "page:a.b and page:a::b are both manual/a.b.html - rename one"
expect "$OUT/check" "the link #nowhere names no heading of this page"
expect "$OUT/check" "the link missing.md names no manual page's source file"
expect "$OUT/check" "the link bad.md#nope names no heading of its page"
if "$LANTERN" build --out "$OUT/broken.json" > "$OUT/log" 2>&1; then fail "broken built"; fi
expect "$OUT/log" "is not one of the manual's sections"
echo "tool test: ok"
