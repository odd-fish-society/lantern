#pragma once

// The Paradox producer's readers: the script and localisation files of the
// games built on Paradox's Jomini engine (Crusader Kings III, Europa
// Universalis, Victoria, Stellaris, Hearts of Iron) and of their mods.
//
// A script file is a list of statements: `key = value`, `key = { ... }`,
// `key <op> value` with `<`, `<=`, `>`, `>=`, `==`, `!=` or `?=`, a bare
// value (a list's item), or a block with no key. Comments run from `#` to the
// end of the line. ParseScript reads it into a tree of nodes, each with its
// line, the line its block closes on, and the comment block right above it
// (the `#` lines with no blank line between; a rule, `# ---- a heading`,
// documents nothing and ends the block above it). It is a reader for docs, not
// the game's parser: it accepts what the game accepts and more (`@constants`,
// `hsv { ... }` colours, the `[[PARAMETER] ... ]` blocks of a scripted effect
// with parameters, read as items), and a brace that does not close or close
// anything, a string that never closes and a block nested deeper than 200 (it
// is read past) are warnings naming their line, never a silent skip.
//
// A localisation file is `l_<language>:` and then `key:0 "text"` lines (the
// number optional). ParseLocalisation reads it; GameText turns a text into
// Markdown: `$KEY$` references resolved through the caller's lookup (a
// `$VALUE|=+0$` format dropped), a game concept (`[faith|E]`) its words, a
// data function (`[ROOT.Char.GetName]`) a word for what it names ("*name*",
// "they", "*n*" for a number the game works out, "…" for anything else), a
// thing named by its key its own name (`[GetTrait('brave').GetName( CHAR )]`
// looks up `brave`, `brave_name`, `trait_brave`) and a script value its number
// when the lookup knows one (`[Char.MakeScope.ScriptValue('x_cost')|0]` asks
// for `script_value:x_cost`), `#bold`/`#italic` (and `#B`/`#I`) emphasis, the
// colour and style codes (`#P`, `#N`, `#V`, `#X ...#!`) dropped, `@icon!`
// dropped, `\n` a paragraph break. A paragraph that was only something the
// game fills in is dropped.

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lantern::paradox {

	// Something a file has wrong that the reader read past.
	struct Warning
	{
		// The line it is on, from 1.
		int Line = 0;
		// What is wrong, in words.
		std::string Message;
	};

	// A statement: `Key Op Value`, `Key Op { Children }` (Block), a bare
	// `Value` (Key and Op empty), or `{ Children }` (Key empty, Block).
	// A value written `hsv { ... }` keeps the word as Value and its block as
	// Children. Strings keep their text without the quotes (Quoted set).
	struct Node
	{
		// The word left of the operator; empty for a bare value or block.
		std::string Key;
		// The operator: `=`, `<`, `<=`, `>`, `>=`, `==`, `!=` or `?=`; empty
		// with no key.
		std::string Op;
		// The value's word or string; empty for a plain block.
		std::string Value;
		// The value was written in quotes.
		bool Quoted = false;
		// The statement has a block (Children), which may be empty.
		bool Block = false;
		// The block's statements, in order.
		std::vector<Node> Children;
		// The line the statement starts on, from 1.
		int Line = 0;
		// The line it ends on: its block's closing brace, or its value.
		int EndLine = 0;
		// The comment block right above the statement: its lines without the
		// `#` and one space after it, joined by '\n'.
		std::string Comment;
	};

	// A script file as read.
	struct Script
	{
		// The file's statements, in order.
		std::vector<Node> Nodes;
		// Braces that do not pair, an operator with nothing to compare, a
		// string left open, a block nested too deep; in the file's order.
		std::vector<Warning> Warnings;
	};

	// Reads a script file's text (a UTF-8 byte order mark is skipped).
	Script ParseScript(std::string_view text);

	// One `key: "text"` line of a localisation file.
	struct LocEntry
	{
		// The key, without the colon and the number after it.
		std::string Key;
		// The text between the first and the last quote, as written.
		std::string Text;
		// The line it is on, from 1.
		int Line = 0;
	};

	// A localisation file as read.
	struct Localisation
	{
		// From the `l_<language>:` line ("english"); empty when there is none.
		std::string Language;
		// The file's lines, in order.
		std::vector<LocEntry> Entries;
		// Lines that are no `key: "text"`.
		std::vector<Warning> Warnings;
	};

	// Reads a localisation file's text (a UTF-8 byte order mark is skipped).
	Localisation ParseLocalisation(std::string_view text);

	// A key's text, or nothing when the key is unknown. GameText also asks for
	// `game_concept_<term>` and `script_value:<key>`.
	using Lookup = std::function<std::optional<std::string>(std::string_view key)>;

	// A localised text as Markdown (see the header's comment).
	std::string GameText(std::string_view text, const Lookup& lookup);

} // namespace lantern::paradox
