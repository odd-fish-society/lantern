// The tokenizers: Luau's and cluau's token kinds, the state a long string
// or comment carries across lines, the language lookup, and the site's
// classes.

#include "hamr/test.h"
#include "lantern/Code.h"
#include "lantern/Html.h"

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

} // namespace lantern_code_tests
