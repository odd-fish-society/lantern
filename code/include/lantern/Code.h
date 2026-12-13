#pragma once

// Syntax colouring, shared by everything that shows code: a code editor, a
// help panel's document view and Lantern's site. A tokenizer works a line at
// a time and carries a 32-bit state across lines (an open long string or
// block comment), so an editor re-tokenizes from the first changed line
// only. LuauTokenizer reads Luau and cluau, with a caller-supplied set of
// names to show as globals (an editor passes its script API);
// ParadoxTokenizer reads the script of Paradox's games.

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace lantern::code {

	enum class TokenKind : uint8_t
	{
		Plain,
		Keyword,
		Literal,  // true / false / nil / self
		Number,
		String,
		Comment,
		Operator,
		Function, // a name followed by '('
		Global,   // a caller-listed name (a host's API, the standard library)
	};

	struct Token
	{
		int Start = 0;  // byte column
		int Length = 0;
		TokenKind Kind = TokenKind::Plain;
	};

	class ITokenizer
	{
	public:
		virtual ~ITokenizer() = default;
		// Appends `line`'s tokens to `out` (gaps are plain); returns the
		// state the next line starts in (0 = nothing open).
		virtual uint32_t TokenizeLine(std::string_view line, uint32_t state, std::vector<Token>& out) const = 0;
	};

	// Luau, or cluau (`//` and `/* */` comments, `--` an operator,
	// `let` / `const` / `class` keywords, `@attribute`s).
	enum class LuauSyntax : uint8_t { Luau, Cluau };

	class LuauTokenizer final : public ITokenizer
	{
	public:
		explicit LuauTokenizer(std::unordered_set<std::string> globals = {}, LuauSyntax syntax = LuauSyntax::Luau);
		uint32_t TokenizeLine(std::string_view line, uint32_t state, std::vector<Token>& out) const override;

	private:
		std::unordered_set<std::string> m_Globals;
		LuauSyntax m_Syntax = LuauSyntax::Luau;
	};

	// The script of Paradox's Jomini games (Crusader Kings III and the rest):
	// `#` comments, strings, numbers, operators and braces, `yes` / `no` and
	// the scope words, the block-steering keys (`if`, `limit`, `AND`...), a
	// scope link (`scope:x`, `title:k_x`) as a global, a `$PARAMETER$` and a
	// scripted effect or trigger called (`..._effect`, `..._trigger`) as a
	// function. Nothing spans lines.
	class ParadoxTokenizer final : public ITokenizer
	{
	public:
		// A line's tokens; the state is always 0 (nothing carries over).
		uint32_t TokenizeLine(std::string_view line, uint32_t state, std::vector<Token>& out) const override;
	};

	// The tokenizer for a code block's language (a fence's info string):
	// "luau" and "lua" read as Luau, "cluau" as cluau, "pdx", "paradox" and
	// "jomini" as Paradox script; nullptr for any other.
	std::shared_ptr<const ITokenizer> TokenizerFor(std::string_view language);

	// A token kind's CSS class in Lantern's site ("tk-keyword"); nullptr
	// for plain text.
	const char* TokenClass(TokenKind kind);

} // namespace lantern::code
