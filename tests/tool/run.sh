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
expect "$OUT/alpha.json" '"brief": "Everything else about alpha, in one place."'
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
# A page's own picture (at the site's root) goes to the site with it.
expect "$OUT/site/manual/intro.html" '<img src="../images/diagram.svg" alt="How alpha is made" loading="lazy">'
expect "$OUT/site/manual/intro.html" '<a href="../images/diagram.svg">full size</a>'
[ -f "$OUT/site/images/diagram.svg" ] || fail "render: the page's picture was not copied"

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
[ -f "$OUT/md/alpha/images/diagram.svg" ] || fail "markdown: the page's picture was not copied"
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

# The Paradox producer: two mods in load order, their script and
# localisation as entries a manual page links.
cd "$HERE/paradox"
"$LANTERN" check > "$OUT/check" 2>&1 || { cat "$OUT/check"; fail "paradox check"; }
expect "$OUT/check" "0 finding(s)"
"$LANTERN" build --out "$OUT/paradox.json" > "$OUT/log" || { cat "$OUT/log"; fail "paradox build"; }
expect "$OUT/paradox.json" '"name": "Pray at the Shrine"'
expect "$OUT/paradox.json" '"brief": "Kneel before the faith of the Old Stones."'
expect "$OUT/paradox.json" '"body": "Kneel before the faith of the Old Stones. They will be heard. An offering of 20 (base) gold helps, and Blessed of the Stones is what it buys.'
expect "$OUT/paradox.json" '| **Piety** | 50 |'
expect "$OUT/paradox.json" '| **Cooldown** | 5 years |'
expect "$OUT/paradox.json" '"name": "Blessed of the Stones"'
expect "$OUT/paradox.json" '| Monthly piety | +1 |'
expect "$OUT/paradox.json" '| Monthly prestige | +10% |'
expect "$OUT/paradox.json" '"name": "The Shrine Answers"'
expect "$OUT/paradox.json" '"name": "x_shrine.0002"'
expect "$OUT/paradox.json" '| **Tree** | Stonecraft |'
expect "$OUT/paradox.json" '"signature": "x_bless_effect = { AMOUNT = … }"'
expect "$OUT/paradox.json" '"brief": "Blesses the character."'
expect "$OUT/paradox.json" '"name": "x_deep_effect"'
expect "$OUT/paradox.json" '"source": "mod_b/common/decisions/x_decisions.txt:2"'
if grep -qF 'x_old_decision' "$OUT/paradox.json"; then fail "paradox: a replaced file's decision"; fi
if grep -qF 'vanilla_decision' "$OUT/paradox.json"; then fail "paradox: a key outside the pattern"; fi
# A modifier no text names has no entry; a producer of the project's own asks
# the mods as read (project:paradox's result) what they define.
if grep -qF 'x_hidden_modifier"' "$OUT/paradox.json"; then fail "paradox: an unnamed modifier's entry"; fi
expect "$OUT/paradox.json" '"body": "defined: true, false, false\n\nname: Pray at the Shrine\n\ntext: A voice from the stones.\n\nfile: mod_a/gfx/interface/icons/traits/x_blessed.dds?size=32\n"'
# A game folder the project names and the machine lacks is a finding, not a
# silent change of every text.
if "$LANTERN" check --set game="$OUT/no-such-game" > "$OUT/check" 2>&1; then fail "paradox check passed without the game it names"; fi
expect "$OUT/check" "is not there"
"$LANTERN" render --out "$OUT/paradox-site" "$OUT/paradox.json" > "$OUT/log" 2>&1 || { cat "$OUT/log"; fail "paradox render"; }
for f in decisions/x_pray_decision.html scripted-effects/x_bless_effect.html index/game.html index/script.html site.js custom.css images/traits/x_blessed.png; do
	[ -f "$OUT/paradox-site/$f" ] || { ls -R "$OUT/paradox-site" >&2; fail "paradox render: no $f"; }
done
expect "$OUT/paradox.json" '**Refers to:** [[script-value:x_pray_cost]], [[scripted-effect:x_bless_effect]].'
# What the game shows the player: the tooltip, the effect lines (not a
# hidden effect's), an event's choices; the script under a folded callout.
expect "$OUT/paradox.json" 'Ask the stones for a blessing.\n\n**Requirements**'
expect "$OUT/paradox.json" '- You have walked to the shrine\n\n**Effects**\n\n- You are blessed for a year'
expect "$OUT/paradox.json" '**Options**\n\n- Listen\n- Walk away'
# Requirements: the trigger blocks' custom tooltips, as the game lists them.
expect "$OUT/paradox.json" '**Requirements**\n\n- You have walked to the shrine\n\n'
# A thing in no group the script names is in "Other", not the mod's folder.
expect "$OUT/paradox.json" '"Other"'
# A modifier with no description: its effects are its brief.
expect "$OUT/paradox.json" '"brief": "+10% `stress_loss_mult`."'
expect "$OUT/paradox.json" '> [!NOTE]- For modders\n> `x_pray_decision` in `common/decisions/x_decisions.txt` (mod_b).'
if grep -qF 'Never shown' "$OUT/paradox.json"; then fail "paradox: a hidden effect's tooltip shown"; fi
# A trait's icon: the game's folder for it, a DDS converted into the image cache.
expect "$OUT/paradox.json" '"image": "images/traits/x_blessed.png"'
[ -f images/traits/x_blessed.png ] || fail "paradox: no cached picture"
head -c 8 images/traits/x_blessed.png | od -An -c | grep -q 'P   N   G' || fail "paradox: the cached picture is not a PNG"
# The site's reading aids: the theme and the project's stylesheet, the
# contents box of a page with sections, Paradox script highlighted, the
# pages that link an entry grouped by kind.
# The site's own font is the project's to ship (project:siteFiles): one that is not shipped is not asked for.
if grep -qF '@font-face' "$OUT/paradox-site/style.css"; then fail "paradox render: a font the project does not ship is in its stylesheet"; fi
expect "$OUT/paradox-site/style.css" 'body { font: 15px/1.6 "JetBrains Mono", ui-monospace, monospace; }'
expect "$OUT/paradox-site/manual/intro.html" '<body class="theme-prose">'
expect "$OUT/paradox-site/manual/intro.html" 'href="../custom.css"'
expect "$OUT/paradox-site/manual/intro.html" '<main class="page has-toc">'
expect "$OUT/paradox-site/manual/intro.html" '<li class="l3"><a href="#the-modifier">The modifier</a></li>'
expect "$OUT/paradox-site/scripted-effects/x_bless_effect.html" '<span class="tk-function">$AMOUNT$</span>'
expect "$OUT/paradox-site/scripted-effects/x_bless_effect.html" '<strong>Manual</strong> (1)'
expect "$OUT/paradox-site/traits/x_blessed.html" '<img src="../images/traits/x_blessed.png" alt="Blessed of the Stones" loading="lazy">'
expect "$OUT/paradox-site/search.json" '"m":"images/traits/x_blessed.png"'
# A catalogue a manual page embeds (![[index:shrine]]): the index's blocks in
# place, each entry a pictured section whose heading links its page; the
# index unlisted (its page is made, the sidebar does not list it).
expect "$OUT/paradox-site/manual/catalogue.html" '<p>What the project wrote.</p>'
expect "$OUT/paradox-site/manual/catalogue.html" '<h3 id="the-shrine"><a href="../notes/shrine.html">The shrine</a></h3>'
grep -A2 -F '<section class="pictured">' "$OUT/paradox-site/manual/catalogue.html" | tr -d '\n' \
	| grep -qF '<h3 id="the-shrine"><a href="../notes/shrine.html">The shrine</a></h3><p><img src="../images/traits/x_blessed.png" alt="The shrine" loading="lazy"></p>' \
	|| fail "paradox render: the catalogue's entry is not a pictured section with its picture"
[ -f "$OUT/paradox-site/index/shrine.html" ] || fail "paradox render: an unlisted index has no page"
if grep -qF 'index/shrine.html' "$OUT/paradox-site/manual/catalogue.html"; then fail "paradox render: an unlisted index in the sidebar"; fi
# Search: a brief as plain text (a link its target's name), a manual page's
# headings for questions; the trail above an entry leads to its index's block.
expect "$OUT/paradox-site/search.json" '"b":"The mods add Pray at the Shrine, which calls x_bless_effect'
expect "$OUT/paradox-site/search.json" '"t":"Praying · Blessings · The modifier · '
expect "$OUT/paradox-site/decisions/x_pray_decision.html" '<a href="../index/game.html#decisions">Decisions</a>'
expect "$OUT/paradox-site/index/game.html" '<a href="../index.html#reference">Reference</a>'
# The Markdown export carries the pictures, at the path its links name.
"$LANTERN" render --format markdown --out "$OUT/paradox-md" "$OUT/paradox.json" > "$OUT/log" 2>&1 || { cat "$OUT/log"; fail "paradox markdown"; }
[ -f "$OUT/paradox-md/paradox/images/traits/x_blessed.png" ] || fail "paradox markdown: no picture"
expect "$OUT/paradox-md/paradox/traits/x_blessed.md" '![Blessed of the Stones](/docs/paradox/images/traits/x_blessed.png)'
expect "$OUT/paradox-md/paradox/manifest.json" '"image": "images/traits/x_blessed.png"'
expect "$OUT/paradox-md/paradox/manual/catalogue.md" '### [The shrine](/docs/paradox/notes/shrine)'
# The home page as cards (start, the sections with their descriptions, the
# reference in groups), the section's description kept in the database, and
# the breadcrumbs: a manual page's section, an entry's index page.
expect "$OUT/paradox-site/index.html" '<a class="card" href="manual/intro.html"><strong>Begin</strong><span>The shrine, in a page.</span></a>'
expect "$OUT/paradox-site/index.html" '<section class="card" id="section-guide"><h3><a href="manual/intro.html">Guide</a></h3><p>How the shrine works.</p>'
expect "$OUT/paradox-site/index.html" '<section class="card"><h3>In the mods</h3><ul><li><a href="index/game.html">In the game</a></li>'
expect "$OUT/paradox.json" '"description": "How the shrine works."'
expect "$OUT/paradox-site/decisions/x_pray_decision.html" '<nav class="crumbs" aria-label="Where this page is"><a href="../index.html">Home</a> <span class="sep">/</span> <a href="../index/game.html">In the game</a> <span class="sep">/</span> <a href="../index/game.html#decisions">Decisions</a></nav>'
expect "$OUT/paradox-site/manual/intro.html" '<a href="../index.html">Home</a> <span class="sep">/</span> <span>Guide</span>'
expect "$OUT/paradox-site/decisions/x_pray_decision.html" '<details class="callout note"><summary class="title">For modders</summary>'
if grep -qF 'has-toc' "$OUT/paradox-site/decisions/x_pray_decision.html"; then fail "paradox render: a contents box on a page without sections"; fi
sed 's/theme = "prose"/theme = "plain"/' docs.cluau > "$OUT/bad-theme.cluau"
cp "$OUT/bad-theme.cluau" docs-bad.cluau
if "$LANTERN" render --project docs-bad.cluau --out "$OUT/bad" > "$OUT/log" 2>&1; then rm -f docs-bad.cluau; fail "paradox render: an unknown theme"; fi
rm -f docs-bad.cluau
expect "$OUT/log" 'the site'"'"'s theme "plain" is not one of reference, prose'

# A source fetched at build time: a clone made, kept while fresh, brought up
# to date by `lantern sources`, and a checkout of your own instead.
mkdir -p "$OUT/upstream" "$OUT/follower"
git -C "$OUT/upstream" init -q -b main
echo one > "$OUT/upstream/a.txt"
git -C "$OUT/upstream" add a.txt
git -C "$OUT/upstream" -c user.name=t -c user.email=t@t commit -qm one
cat > "$OUT/follower/docs.cluau" <<SRC
const lantern = require("@lantern/project")
lantern.project("follower")
const dir = lantern.source("up", { git = "file://$OUT/upstream", ref = "main" })
print("read: " .. require("@std/fs").read(dir .. "/a.txt"))
SRC
cd "$OUT/follower"
"$LANTERN" vocabulary > "$OUT/log" 2>&1 || { cat "$OUT/log"; fail "source: clone"; }
expect "$OUT/log" 'read: one'
echo two > "$OUT/upstream/a.txt"
git -C "$OUT/upstream" -c user.name=t -c user.email=t@t commit -qam two
"$LANTERN" vocabulary > "$OUT/log" 2>&1
expect "$OUT/log" 'read: one'
"$LANTERN" sources > "$OUT/log" 2>&1 || { cat "$OUT/log"; fail "source: lantern sources"; }
expect "$OUT/log" "up  .lantern/sources/up  $(git -C "$OUT/upstream" rev-parse HEAD)"
expect "$OUT/log" 'read: two'
"$LANTERN" vocabulary --set source.up="$OUT/upstream" > "$OUT/log" 2>&1
expect "$OUT/log" 'read: two'

echo "tool test: ok"
