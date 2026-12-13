#include "lantern/Code.h"

#include <cctype>

namespace lantern::code {

	namespace {

		bool IsWord(char c)
		{
			return std::isalnum((unsigned char)c) || c == '_' || c == '\'' || (unsigned char)c >= 0x80;
		}

		// The words that steer a block: conditions, branches, logic.
		bool IsKeyword(std::string_view word)
		{
			for (std::string_view keyword : { "if", "else_if", "else", "limit", "while", "switch", "trigger_if", "trigger_else_if",
			                                  "trigger_else", "AND", "OR", "NOT", "NOR", "NAND", "random", "random_list",
			                                  "first_valid", "triggered_desc", "custom_tooltip", "custom_description",
			                                  "hidden_effect", "show_as_tooltip", "save_scope_as", "save_temporary_scope_as" })
				if (word == keyword)
					return true;
			return false;
		}

		bool IsLiteral(std::string_view word)
		{
			return word == "yes" || word == "no" || word == "root" || word == "ROOT" || word == "this" || word == "prev" ||
				word == "PREV" || word == "from" || word == "FROM";
		}

		bool EndsWith(std::string_view s, std::string_view tail)
		{
			return s.size() >= tail.size() && s.substr(s.size() - tail.size()) == tail;
		}

	} // namespace

	uint32_t ParadoxTokenizer::TokenizeLine(std::string_view line, uint32_t /*state*/, std::vector<Token>& out) const
	{
		auto push = [&](size_t start, size_t end, TokenKind kind) {
			if (end > start && kind != TokenKind::Plain)
				out.push_back({ (int)start, (int)(end - start), kind });
		};
		size_t i = 0;
		while (i < line.size())
		{
			const char c = line[i];
			if (c == '#')
			{
				push(i, line.size(), TokenKind::Comment);
				break;
			}
			if (c == '"')
			{
				size_t j = i + 1;
				while (j < line.size() && line[j] != '"')
					j += line[j] == '\\' ? 2 : 1;
				j = std::min(j + 1, line.size());
				push(i, j, TokenKind::String);
				i = j;
				continue;
			}
			if (c == '$')
			{
				// A scripted effect's parameter: `$NAME$`.
				const size_t close = line.find('$', i + 1);
				if (close != std::string_view::npos && close > i + 1)
				{
					push(i, close + 1, TokenKind::Function);
					i = close + 1;
					continue;
				}
			}
			if (c == '=' || c == '<' || c == '>' || c == '!' || c == '?' || c == '{' || c == '}')
			{
				size_t j = i + 1;
				if (j < line.size() && line[j] == '=')
					j++;
				push(i, j, TokenKind::Operator);
				i = j;
				continue;
			}
			const bool sign = c == '-' && i + 1 < line.size() && std::isdigit((unsigned char)line[i + 1]) &&
				(i == 0 || !IsWord(line[i - 1]));
			if (sign || (std::isdigit((unsigned char)c) && (i == 0 || !IsWord(line[i - 1]))))
			{
				size_t j = i + 1;
				while (j < line.size() && (std::isdigit((unsigned char)line[j]) || line[j] == '.'))
					j++;
				if (j >= line.size() || !IsWord(line[j]))
				{
					push(i, j, TokenKind::Number);
					i = j;
					continue;
				}
			}
			if (c == '@' || IsWord(c))
			{
				size_t j = i + 1;
				while (j < line.size() && IsWord(line[j]))
					j++;
				const std::string_view word = line.substr(i, j - i);
				if (c == '@')
					push(i, j, TokenKind::Literal); // a file's constant
				else if (j < line.size() && line[j] == ':' && j + 1 < line.size() && (IsWord(line[j + 1]) || line[j + 1] == '$'))
				{
					// A scope link: `scope:x`, `var:x`, `title:k_x`, `flag:x`.
					size_t k = j + 1;
					while (k < line.size() && (IsWord(line[k]) || line[k] == '$'))
						k++;
					push(i, k, TokenKind::Global);
					j = k;
				}
				else if (IsKeyword(word))
					push(i, j, TokenKind::Keyword);
				else if (IsLiteral(word))
					push(i, j, TokenKind::Literal);
				else if (EndsWith(word, "_effect") || EndsWith(word, "_trigger"))
					push(i, j, TokenKind::Function); // a scripted effect or trigger called
				i = j;
				continue;
			}
			i++;
		}
		return 0;
	}

} // namespace lantern::code
