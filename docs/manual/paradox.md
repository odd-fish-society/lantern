---
title: Paradox game mods
section: reference
order: 5
description: The Paradox producer - a Crusader Kings III mod's decisions, interactions, traits, buildings, events and scripted effects as entries, read from its script and localisation.
---

`project:paradox(spec)` reads the mods of a game built on Paradox's Jomini
engine - Crusader Kings III has a preset - from their own files: the script
(`common/`, `events/`) and the localisation (`localization/`). Every
decision, interaction, trait, building and the like becomes an entry under
its in-game name, with its in-game description as its brief and body and a
table of what its script states (a cost, a cooldown, a category, a
modifier's effects). Every scripted effect, trigger and value and every
on_action becomes an entry under its key, documented by the comment block
right above it, with its parameters and its script. A manual page links
them like any entry (`[[decision:my_pray_decision]]`), so `lantern check`
fails the day a key is renamed.

```cluau
project:paradox({
	roots = { "../my_mod", "../my_map_mod" },  // load order: the last wins
	keys = "mymod_",                            // the keys that become entries
	base = "/path/to/Crusader Kings III/game", // the game's own texts, for lookups
})
```

| Field | Is |
|---|---|
| `roots` | the mod folders, in load order: a later mod's file at the same path replaces an earlier one's, and a key defined again replaces the earlier definition, as the game does. A folder that is not there is an error |
| `keys` | a Lua pattern a key must match somewhere: `"mymod_"` keeps `mymod_pray_decision` and `activity_mymod_feast`, `"^mymod_"` only the first. It leaves out the game's own definitions a mod overrides |
| `base` | the game's folder: its localisation resolves `$KEY$` references, game concepts (`[faith|E]`) and modifier names (`MOD_MONTHLY_PIETY`); nothing in it becomes an entry. A folder that is not there is a finding of `lantern check` (every text would read differently without it): pass it with `lantern.var` and `--set` where machines differ |
| `language` | the localisation's language (default `english`) |
| `game` | the preset (default `ck3`; `""` for none) |
| `sets` | more sets, or a preset's set replaced (by its kind) |
| `only` | the kinds kept (default every set's) |
| `baseCache` | a JSON file of the game's texts the entries use, written when the game's folder is there and read when it is not |
| `scriptLines` | how much of a modding entry's script its page shows (default 60 lines) |
| `references` | the length of an entry's "Refers to" list (default 40; `0` for none) |
| `vocabulary` | `false` to leave the kinds and index pages to the project |

It adds its kinds and its two index pages to the project's vocabulary: call it after a
`project:kinds(list)` or `project:indexes(list)`, which replace the lists.

A file the reader cannot follow is a finding of `lantern check`, with its
line: a brace that never closes or closes nothing, a string that never
closes, an operator with nothing to compare, a block nested deeper than 200
(it is read past), a localisation line that is no `key: "text"`.

## Asking the mods from a producer of your own

A project often has entries of its own about the same mods (a wiki's
regions and rulers, written from the mod's data). `project:paradox` returns
a function that gives the mods as the producer reads them, read on first
use and once, so such a producer asks instead of reading script itself:

```cluau
const mods = project:paradox({ roots = { "../my_mod" }, keys = "mymod_" })

project:producer("beasts", function() {
	const game = mods()
	const trait = "mymod_wolf_blood"
	return { {
		id = "beast:wolf", kind = "beast", name = "The wolf",
		brief = "A beast of the north.",
		body = game:has("trait", trait) && `Its blood is [[trait:{trait}]].\n` || "",
		image = game:picture("trait", trait),
	} }
})
```

| Call | Gives |
|---|---|
| `game:has(kind, key)` | whether the mods define `key` as a `kind` that has an entry, so a link to `<kind>:<key>` resolves |
| `game:name(kind, key)` | its name as its entry shows it; `nil` when the mods do not define it |
| `game:picture(kind, key)` | its picture, as an entry's `image`; `nil` when it has none |
| `game:text(key)` | a localisation key's text as Markdown (see [The text](#the-text)); `nil` when no file has it |
| `game:file(path, query)` | a game file (`gfx/interface/icons/x.dds`) where the game would take it from: the last mod that has it, else the game's folder; `query` is a picture's (`frames=4&frame=1`) |
| `game:entries()` | every definition as an entry (what the producer itself returns) |

The kinds are the sets' (`decision`, `trait`, `scripted-effect`...: see the
preset below). Outside a project, `require("@lantern/paradox").open(spec,
warnings)` gives the same.

## Pictures

Each kind's picture is looked for where the game looks for it, in the last
mod that has the file, then in the game's folder: a trait's `icon` (or
`<key>.dds`) in `gfx/interface/icons/traits/`, a decision's `picture`
illustration, an interaction's, scheme's, casus belli's, perk's or
modifier's `icon` in its own folder, a building's `type_icon`, a
regiment's icon (or its type's), an activity's, lifestyle's, district's,
court position's or trade good's file named after its key. The picture
goes through the project's image cache (see [[page:docs-cluau]]), and the
game's index page has a column of them.

`baseCache` keeps the game's texts the entries use (game concepts, modifier
names) in a JSON file; `images` is the image cache's options (default: the
project's `images`). Kept with the docs, they stand in for the game's folder when it
is not installed: a build in CI reads the same texts and shows the same
pictures as one on a machine with the game.

## What the player sees, and what is for modders

A game thing's page shows what the game shows the player, then its numbers:
its description (whole, as the game shows it), a decision's selection
tooltip, its **Requirements** (the `custom_tooltip` and `custom_description`
lines of a decision's `is_shown` and `is_valid`, an interaction's or
activity's, a scheme's `allow`, a casus belli's `allowed_for_character`; a
set's `requires` names the blocks), **Effects** (the
`custom_tooltip` and `custom_description` lines of a decision's `effect` or
an interaction's `on_accept`, as the game words them; a `hidden_effect`'s are
left out, as the game leaves them out), an event's **Options** (its options'
names), the facts table and a modifier's effects (a modifier with no
description has its first three effects for a brief). A thing in no group
its script names is in the group "Other" on the index page. A value the game works out
while playing (`[...ScriptValue(...)]`) reads as *n*. Its script - the key, the
file, the comment above it, what it refers to - is folded under **For modders**
(a `> [!NOTE]- For modders` callout). A modding entry (a scripted effect,
trigger or value, an on_action) is all script, so nothing of it is folded.

## What refers to what

Each entry ends with what its script names of the other entries, in the
order it names them: the scripted effects and triggers it calls, the
values it reads, the traits it gives or asks for, the modifiers it adds,
the events it fires (**Refers to:**). A page's **Linked from** lists the
pages that link it, so the same links read the other way round: a trait's
page lists the decisions and events that give it, a scripted effect's the
script that calls it. Modding entries show their script as a `pdx` code
block, coloured as Paradox script.

## The text

A localised text becomes Markdown: `$KEY$` is the key's text, a game
concept its words, `#bold` and `#italic` emphasis; colour and style codes and
`@icon!` are dropped. A file under a `replace/` folder wins over the others.

What the game fills in when it shows the text (a data function, `[...]`)
reads as follows:

| In the text | Reads |
|---|---|
| `[ROOT.Char.GetSheHe]`, `GetHerHis`, `GetHerHim` | "they", "their", "them" |
| `[recipient.GetFirstName]`, any `Get...Name...` of a scope with a plain name | "*recipient*" (a `...Possessive` adds "'s") |
| `[ROOT.Char.GetName]`, any other name | "*name*" |
| `[GetTrait('brave').GetName( CHARACTER )]`, `[GetTitleByKey('k_north').GetNameNoTier]`: the name of a thing given by its key | the thing's own name: the text of `<key>`, `<key>_name` or `<type>_<key>` (`trait_brave`) |
| `[ROOT.Char.MakeScope.ScriptValue('pray_cost')]` | the script value's number when it is one (`pray_cost = 50`, `{ value = 50 }`); "50 (base)" when its block only scales that number (`multiply = cost_factor`); else "*n*" |
| `[...Var('debt').GetValue]` | "*n*" |
| anything else (`Custom('...')`, `SelectLocalization(...)`) | "…" |

A paragraph that was only something the game fills in is dropped, so a
description that opens on a custom localisation starts at its first real
sentence.

## The comments

A scripted effect, trigger or value and an on_action is documented by the
`#` lines right above it, with no blank line between: the first sentence is
its brief, the rest its text. A comment after a blank line (a file's header)
documents nothing, and neither does a rule: `# ---- the shrine` heads a part
of the file and ends the comment block above it. A game thing's comment is
shown under "In the script", after what the player sees.

## The Crusader Kings III preset

| Kind | Folder | Name, description |
|---|---|---|
| `decision` | `common/decisions` | `<key>`, `<key>_desc` |
| `interaction` | `common/character_interactions` | `<key>`, `<key>_desc` |
| `scheme` | `common/schemes/scheme_types` | `<key>`, `<key>_desc_general` |
| `activity` | `common/activities/activity_types` | `<key>`, `<key>_desc` |
| `situation` | `common/situation/situations` | `situation_<key>`, `situation_<key>_desc` |
| `struggle` | `common/struggle/struggles` | `<key>`, `<key>_desc` |
| `casus-belli` | `common/casus_belli_types` | `<key>`, `<key>_desc` |
| `building` | `common/buildings` | `building_type_<key>`, `building_type_<key>_desc` |
| `district` | `common/districts` | `<key>`, `<key>_desc` |
| `trait` | `common/traits` | its `name`, else `trait_<key>`; likewise `desc` |
| `men-at-arms` | `common/men_at_arms_types` | `<key>`, `<key>_flavor` |
| `tradition` | `common/culture/traditions` | `<key>_name`, `<key>_desc` |
| `law` | `common/laws` | `<key>`, `<key>_desc` |
| `court-position` | `common/court_positions/types` | `<key>`, `<key>_desc` |
| `lifestyle` | `common/lifestyles` | `<key>_name`, `<key>_desc` |
| `perk` | `common/lifestyle_perks` | `<key>_name`, `<key>_effect` |
| `focus` | `common/focuses` | `<key>`, `<key>_desc` |
| `trade-good` | `common/trade/trade_good_types` | `<key>`, `<key>_desc` |
| `modifier` | `common/modifiers` | `<key>`, `<key>_desc` (only the named: the rest are internal) |
| `event` | `events` | its `title`, its `desc` (a `first_valid` block's fallback); an event with no title (a hidden one) goes by its key |
| `scripted-effect` | `common/scripted_effects` | its key, its comment |
| `scripted-trigger` | `common/scripted_triggers` | its key, its comment |
| `script-value` | `common/script_values` | its key, its comment |
| `on-action` | `common/on_action` | its key, its comment |

The game's things are listed on the index page `index:game`, grouped by
their first fact (a decision's group, a trait's category), the modding
reference on `index:script`. A fact that names another entry links it (a
building's next level, a cost that is a script value shows its number).

## A set of your own

A set is `{ kind, label, plural, folder, name, desc, nameField, descField,
facts, modding, events, named, modifiers, search }`: `folder` a glob under a
root, `name` and `desc` the localisation keys to try in order (`{key}` the
statement's key), `facts` the rows of its table as `{ label, path, flag,
suffix, names }` (`path` keys into its block: `cost.gold`; `flag` makes the
fact the entry's group; `names` the localisation keys to try for the value's
own name, `{value}_name` for a perk's tree). A set of the spec's replaces the
preset's set of the same kind. Another Jomini game is a list of sets with
`game = ""`.
