// The tokenizers: Luau's and cluau's token kinds, the state a long string
// or comment carries across lines, the language lookup, and the site's
// classes.

#include "hamr/test.h"
#include "lantern/Code.h"
#include "lantern/Html.h"
#include "lantern/Scripts.h"

#include <string>
#include <vector>

namespace lantern_code_tests {

	using namespace lantern::code;

	TEST_CASE("code tokenizer: Luau keywords, literals, numbers, strings, globals, calls and long comments across lines")
	{
		LuauTokenizer tokenizer({ "World", "vec3" });
		std::vector<Token> tokens;
		CHECK(tokenizer.TokenizeLine("local t = World.Spawn(\"x\", 0x1F) -- go", 0, tokens) == 0);
		auto kindAt = [&](int col) {
			for (const Token& t : tokens)
				if (col >= t.Start && col < t.Start + t.Length)
					return t.Kind;
			return TokenKind::Plain;
		};
		CHECK(kindAt(0) == TokenKind::Keyword);
		CHECK(kindAt(10) == TokenKind::Global);
		CHECK(kindAt(16) == TokenKind::Function); // Spawn(
		CHECK(kindAt(23) == TokenKind::String);
		CHECK(kindAt(28) == TokenKind::Number);
		CHECK(kindAt(34) == TokenKind::Comment);

		tokens.clear();
		const uint32_t open = tokenizer.TokenizeLine("x = nil --[==[ start", 0, tokens);
		CHECK(open != 0);
		CHECK(kindAt(4) == TokenKind::Literal);
		tokens.clear();
		CHECK(tokenizer.TokenizeLine("still ]] inside", open, tokens) == open);
		CHECK(kindAt(0) == TokenKind::Comment);
		tokens.clear();
		CHECK(tokenizer.TokenizeLine("done ]==] y", open, tokens) == 0);
		CHECK(kindAt(0) == TokenKind::Comment);
		CHECK(kindAt(10) == TokenKind::Plain);
	}

	TEST_CASE("code tokenizer: cluau comments, keywords and the language lookup")
	{
		const auto cluau = TokenizerFor("cluau");
		REQUIRE(cluau);
		std::vector<Token> tokens;
		const uint32_t open = cluau->TokenizeLine("let x = 1 /* open", 0, tokens);
		CHECK(open != 0);
		CHECK(tokens.front().Kind == TokenKind::Keyword);
		tokens.clear();
		CHECK(cluau->TokenizeLine("close */ x -- y", open, tokens) == 0);
		CHECK(tokens.front().Kind == TokenKind::Comment);
		CHECK(TokenizerFor("luau"));
		CHECK(TokenizerFor("lua"));
		CHECK_FALSE(TokenizerFor("python"));
		CHECK(std::string(TokenClass(TokenKind::Keyword)) == "tk-keyword");
		CHECK(TokenClass(TokenKind::Plain) == nullptr);
	}

	TEST_CASE("code highlighter: the site's spans for a Luau block")
	{
		lantern::doc::Database db;
		lantern::html::Renderer r(db, lantern::html::CodeHighlighter());
		r.BeginPage("page:x");
		CHECK(r.Page("```luau\nlocal x = nil\n```")
			== "<pre><code class=\"language-luau\"><span class=\"tk-keyword\">local</span> x <span class=\"tk-operator\">=</span> "
			   "<span class=\"tk-literal\">nil</span></code></pre>\n");
		CHECK(r.Page("```text\nlocal\n```") == "<pre><code class=\"language-text\">local</code></pre>\n");
	}

	TEST_CASE("scripts: a module's exports are what it returns")
	{
		lantern::scripts::Options o;
		o.Source = "std/csv.cluau";
		o.Module = "@std/csv";
		o.PlainComments = true;
		const auto entries = lantern::scripts::ModuleEntries(R"(// CSV text.

const SetMethods = {}
function SetMethods.add(x: number) {
}

// Rows of a text.
function parse(text: string): { string } {
	return {}
}

const records = function(text: string): { string } {
	return {}
}

return { parse = parse, records = records, version = "1" }
)", o);
		REQUIRE(entries.size() == 4);
		CHECK(entries[0].Id == "module:@std/csv");
		CHECK(entries[0].Brief == "CSV text.");
		CHECK(entries[1].Id == "export:@std/csv.parse");
		CHECK(entries[1].Brief == "Rows of a text.");
		CHECK(entries[1].Signature == "@std/csv.parse(text: string): { string }");
		CHECK(entries[2].Id == "export:@std/csv.records");
		CHECK(entries[3].Id == "export:@std/csv.version");
		// `return M`: M's functions, not another table's.
		lantern::scripts::Options lo;
		lo.Source = "m.luau";
		lo.Module = "m";
		const auto m = lantern::scripts::ModuleEntries("local Other = {}\nfunction Other.no() end\nlocal M = {}\n--- Yes.\nfunction M.yes() end\nreturn M\n", lo);
		REQUIRE(m.size() == 2);
		CHECK(m[1].Id == "export:m.yes");
		CHECK(m[1].Brief == "Yes.");
	}

	TEST_CASE("code tokenizer: Paradox script's comments, strings, numbers, scopes, parameters and calls")
	{
		const auto pdx = TokenizerFor("pdx");
		REQUIRE(pdx);
		CHECK(TokenizerFor("paradox"));
		std::vector<Token> tokens;
		const std::string line = "if = { limit = { scope:x ?= yes } add_gold = -5.5 br_x_effect = { A = $A$ } } # done \"q\"";
		CHECK(pdx->TokenizeLine(line, 0, tokens) == 0);
		auto kindAt = [&](std::string_view needle) {
			const int col = (int)line.find(needle);
			for (const Token& t : tokens)
				if (col >= t.Start && col < t.Start + t.Length)
					return t.Kind;
			return TokenKind::Plain;
		};
		CHECK(kindAt("if") == TokenKind::Keyword);
		CHECK(kindAt("limit") == TokenKind::Keyword);
		CHECK(kindAt("scope:x") == TokenKind::Global);
		CHECK(kindAt("?=") == TokenKind::Operator);
		CHECK(kindAt("yes") == TokenKind::Literal);
		CHECK(kindAt("add_gold") == TokenKind::Plain);
		CHECK(kindAt("-5.5") == TokenKind::Number);
		CHECK(kindAt("br_x_effect") == TokenKind::Function);
		CHECK(kindAt("$A$") == TokenKind::Function);
		CHECK(kindAt("# done") == TokenKind::Comment);
		tokens.clear();
		pdx->TokenizeLine("name = \"A # not a comment\" k_2 = 3", 0, tokens);
		REQUIRE(tokens.size() == 4);
		CHECK(tokens[1].Kind == TokenKind::String);
		CHECK(tokens[3].Kind == TokenKind::Number);
	}

} // namespace lantern_code_tests
