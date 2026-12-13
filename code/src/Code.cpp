#include "lantern/Code.h"

namespace lantern::code {

	std::shared_ptr<const ITokenizer> TokenizerFor(std::string_view language)
	{
		if (language == "cluau")
			return std::make_shared<LuauTokenizer>(std::unordered_set<std::string>{}, LuauSyntax::Cluau);
		if (language == "luau" || language == "lua")
			return std::make_shared<LuauTokenizer>();
		if (language == "pdx" || language == "paradox" || language == "jomini")
			return std::make_shared<ParadoxTokenizer>();
		return nullptr;
	}

	const char* TokenClass(TokenKind kind)
	{
		switch (kind)
		{
		case TokenKind::Keyword: return "tk-keyword";
		case TokenKind::Literal: return "tk-literal";
		case TokenKind::Number: return "tk-number";
		case TokenKind::String: return "tk-string";
		case TokenKind::Comment: return "tk-comment";
		case TokenKind::Operator: return "tk-operator";
		case TokenKind::Function: return "tk-function";
		case TokenKind::Global: return "tk-global";
		default: return nullptr;
		}
	}

} // namespace lantern::code
