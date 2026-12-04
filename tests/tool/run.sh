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

# The broken project: every fault named.
cd "$HERE/broken"
if "$LANTERN" check > "$OUT/check" 2>&1; then fail "broken passed its check"; fi
expect "$OUT/check" "the link [[type:Nope]] names no doc entry"
expect "$OUT/check" "an unknown callout kind [!DANGER]"
expect "$OUT/check" "a table's header row has 3 cells but its alignment row has 2"
if "$LANTERN" build --out "$OUT/broken.json" > "$OUT/log" 2>&1; then fail "broken built"; fi
expect "$OUT/log" "is not one of the manual's sections"
echo "tool test: ok"
