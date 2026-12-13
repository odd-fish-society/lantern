// The Paradox readers: script statements, their comments and lines, the
// warnings a broken file gets, localisation files, and a localised text as
// Markdown.

#include "hamr/test.h"
#include "lantern/Paradox.h"

#include <algorithm>
#include <map>
#include <optional>
#include <string>

namespace lantern_paradox_tests {

	using namespace lantern::paradox;

	TEST_CASE("paradox script: statements, blocks, operators, lists, comments and lines")
	{
		const Script s = ParseScript(
			"\xEF\xBB\xBFnamespace = x_shrine\n"
			"\n"
			"# Closes the gate.\n"
			"# Every gate in the realm.\n"
			"x_close_decision = {\n"
			"\tcost = { gold = 100 } # trailing, ignored\n"
			"\tis_shown = { age >= 16 has_trait != craven exists ?= scope:x }\n"
			"\tflags = { a b \"c d\" }\n"
			"\tcolor = hsv { 0.1 0.2 0.3 }\n"
			"}\n"
			"@cost = 5\n");
		CHECK(s.Warnings.empty());
		REQUIRE(s.Nodes.size() == 3);
		CHECK(s.Nodes[0].Key == "namespace");
		CHECK(s.Nodes[0].Value == "x_shrine");
		const Node& d = s.Nodes[1];
		CHECK(d.Key == "x_close_decision");
		CHECK(d.Block);
		CHECK(d.Line == 5);
		CHECK(d.EndLine == 10);
		CHECK(d.Comment == "Closes the gate.\nEvery gate in the realm.");
		REQUIRE(d.Children.size() == 4);
		CHECK(d.Children[0].Key == "cost");
		REQUIRE(d.Children[0].Children.size() == 1);
		CHECK(d.Children[0].Children[0].Value == "100");
		const Node& shown = d.Children[1];
		REQUIRE(shown.Children.size() == 3);
		CHECK(shown.Children[0].Op == ">=");
		CHECK(shown.Children[1].Op == "!=");
		CHECK(shown.Children[2].Op == "?=");
		CHECK(shown.Children[2].Value == "scope:x");
		const Node& flags = d.Children[2];
		REQUIRE(flags.Children.size() == 3);
		CHECK(flags.Children[0].Key.empty());
		CHECK(flags.Children[0].Value == "a");
		CHECK(flags.Children[2].Value == "c d");
		CHECK(flags.Children[2].Quoted);
		CHECK(d.Children[3].Value == "hsv");
		CHECK(d.Children[3].Children.size() == 3);
		CHECK(s.Nodes[2].Key == "@cost");
		CHECK(s.Nodes[2].Comment.empty());
	}

	TEST_CASE("paradox script: a comment after a blank line documents nothing; parameters are read as items")
	{
		const Script s = ParseScript(
			"# The file's header.\n"
			"\n"
			"x_effect = {\n"
			"\t[[TOLL] add_gold = $TOLL$ ]\n"
			"\ttitle:$BARONY$.county = { save_scope_as = c }\n"
			"}\n");
		CHECK(s.Warnings.empty());
		REQUIRE(s.Nodes.size() == 1);
		CHECK(s.Nodes[0].Comment.empty());
		bool found = false;
		for (const Node& n : s.Nodes[0].Children)
			found = found || (n.Key == "title:$BARONY$.county" && n.Block);
		CHECK(found);
	}

	TEST_CASE("paradox script: a rule in a comment documents nothing and ends the block above it")
	{
		const Script s = ParseScript(
			"# About the part above.\n"
			"# ---------------- the shrine\n"
			"# Blesses the character.\n"
			"x_bless_effect = { add_piety = 1 }\n"
			"# ====\n"
			"x_other_effect = { add_piety = 2 }\n"
			"# -1 is a number, not a rule.\n"
			"x_third_effect = { add_piety = -1 }\n");
		REQUIRE(s.Nodes.size() == 3);
		CHECK(s.Nodes[0].Comment == "Blesses the character.");
		CHECK(s.Nodes[1].Comment.empty());
		CHECK(s.Nodes[2].Comment == "-1 is a number, not a rule.");
	}

	TEST_CASE("paradox script: an unclosed or stray brace is a warning naming its line")
	{
		const Script open = ParseScript("a = {\n\tb = 1\n");
		REQUIRE(open.Warnings.size() == 1);
		CHECK(open.Warnings[0].Line == 1);
		const Script stray = ParseScript("a = 1\n}\nb = 2\n");
		REQUIRE(stray.Warnings.size() == 1);
		CHECK(stray.Warnings[0].Line == 2);
		CHECK(stray.Nodes.size() == 2);
		const Script missing = ParseScript("a =\n");
		CHECK(missing.Warnings.size() == 1);
	}

	TEST_CASE("paradox localisation: the language, keys with and without a number, quotes inside, comments")
	{
		const Localisation l = ParseLocalisation(
			"\xEF\xBB\xBFl_english:\n"
			" # a comment\n"
			" x_gate:0 \"Close the \"Gate\"\"\n"
			" x_gate_desc: \"Every crate.\" # trailing\n"
			"\n"
			" broken line\n");
		CHECK(l.Language == "english");
		REQUIRE(l.Entries.size() == 2);
		CHECK(l.Entries[0].Key == "x_gate");
		CHECK(l.Entries[0].Text == "Close the \"Gate\"");
		CHECK(l.Entries[0].Line == 3);
		CHECK(l.Entries[1].Text == "Every crate.");
		CHECK(l.Warnings.size() == 1);
	}

	TEST_CASE("paradox game text: references, concepts, data functions, styles, icons and breaks")
	{
		const std::map<std::string, std::string> texts = {
			{ "x_gate", "Gate" },
			{ "game_concept_faith", "Faith" },
			{ "loop_a", "$loop_b$" },
			{ "loop_b", "$loop_a$" },
		};
		const Lookup look = [&](std::string_view key) -> std::optional<std::string> {
			const auto it = texts.find(std::string(key));
			return it == texts.end() ? std::nullopt : std::optional<std::string>(it->second);
		};
		CHECK(GameText("Close the $x_gate$", look) == "Close the Gate");
		CHECK(GameText("$UNKNOWN_KEY$ and $VALUE|=+0$", look) == "Unknown key and Value");
		CHECK(GameText("Your [faith|E] and your [faiths|E]", look) == "Your Faith and your faiths");
		CHECK(GameText("[ROOT.Char.GetSheHe|U] gives [recipient.GetName] gold", look) == "They gives *recipient* gold");
		CHECK(GameText("[ROOT.Char.GetName] rules", look) == "*name* rules");
		CHECK(GameText("[recipient.GetFirstNamePossessive] crown, [x_saved_scope.GetShortUIName]", look) == "*recipient*'s crown, *name*");
		CHECK(GameText("You owe [ROOT.Char.MakeScope.Var('x_debt').GetValue|0] favours", look) == "You owe *n* favours");
		CHECK(GameText("#V Soul#! and #bold strong#! and #F flavour#!", look) == "Soul and **strong** and flavour");
		CHECK(GameText("@gold_icon! 50 gold", look) == "50 gold");
		CHECK(GameText("One.\\nTwo.", look) == "One.\n\nTwo.");
		CHECK(!GameText("$loop_a$", look).empty()); // a loop ends, at a depth
	}

	TEST_CASE("paradox script: a string that never closes, and blocks nested too deep")
	{
		const Script open = ParseScript("a = 1\nb = \"never closed\nc = 2\n");
		REQUIRE(open.Warnings.size() == 1);
		CHECK(open.Warnings[0].Line == 2);
		CHECK(open.Warnings[0].Message == "a string opened here never closes");
		REQUIRE(open.Nodes.size() == 2);
		CHECK(open.Nodes[1].Value == "never closed\nc = 2\n");

		// 150 blocks deep reads whole; a file of braces is read past, not followed to the end of the stack.
		std::string nested;
		for (int i = 0; i < 150; i++)
			nested += "a = { ";
		nested += "leaf = yes";
		for (int i = 0; i < 150; i++)
			nested += " }";
		const Script fine = ParseScript(nested);
		CHECK(fine.Warnings.empty());
		const Node* n = &fine.Nodes.at(0);
		int depth = 1;
		while (!n->Children.empty() && n->Children[0].Block)
		{
			n = &n->Children[0];
			depth++;
		}
		CHECK(depth == 150);
		CHECK(n->Children.at(0).Key == "leaf");

		const std::string braces = std::string(100000, '{') + "\nafter = yes\n";
		const Script deep = ParseScript(braces);
		// One warning for the block not read, one for each of the 200 braces above it that never closes.
		REQUIRE(deep.Warnings.size() == 201);
		CHECK(std::count_if(deep.Warnings.begin(), deep.Warnings.end(), [](const Warning& w) {
			return w.Message == "a block nested deeper than 200 is not read";
		}) == 1);
		const std::string closed = "x = " + std::string(300, '{') + " inner = 1 " + std::string(300, '}') + "\nafter = yes\n";
		const Script past = ParseScript(closed);
		REQUIRE(past.Warnings.size() == 1);
		REQUIRE(past.Nodes.size() == 2);
		CHECK(past.Nodes[1].Key == "after"); // what follows the block is still read
	}

	TEST_CASE("paradox game text: a thing named by its key, a script value's number, a paragraph the game fills in")
	{
		const std::map<std::string, std::string> texts = {
			{ "trait_x_brave", "Brave" },
			{ "k_x_north", "the #V North#!" },
			{ "x_tree_name", "Stonecraft" },
			{ "script_value:x_cost", "60" },
		};
		const Lookup look = [&](std::string_view key) -> std::optional<std::string> {
			const auto it = texts.find(std::string(key));
			return it == texts.end() ? std::nullopt : std::optional<std::string>(it->second);
		};
		CHECK(GameText("Costs #V [ROOT.Char.MakeScope.ScriptValue('x_cost')|0]#! gold", look) == "Costs 60 gold");
		CHECK(GameText("Costs [ROOT.Char.MakeScope.ScriptValue('x_unknown')|0] gold", look) == "Costs *n* gold");
		CHECK(GameText("[GetTrait('x_brave').GetName( GetPlayer )] in [GetTitleByKey('k_x_north').GetNameNoTier]", look) == "Brave in the North");
		CHECK(GameText("[GetPerkTree( 'x_tree' ).GetName]", look) == "Stonecraft");
		CHECK(GameText("[GetTrait('x_brave').GetName( ROOT.Char )|U]", look) == "Brave");
		CHECK(GameText("[GetTrait('x_unknown').GetName( GetPlayer )]", look) == "*name*");
		// No lookup: nothing is known by its key.
		CHECK(GameText("[GetTrait('x_brave').GetName( GetPlayer )]", nullptr) == "*name*");
		CHECK(GameText("#V [ROOT.Char.Custom('x_errand')]#!\\n\\n[ROOT.Char.Custom('x_text')]\\n\\nIt is away.", look) == "It is away.");
		CHECK(GameText("First.\\n\\n\\nSecond, [ROOT.Char.Custom('x')] third.", look) == "First.\n\nSecond, … third.");
		CHECK(GameText("[ROOT.Char.Custom('x_all')]", look).empty());
	}

} // namespace lantern_paradox_tests
