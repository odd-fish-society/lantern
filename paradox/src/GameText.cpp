#include "lantern/Paradox.h"

// Localised text as Markdown: GameText.

#include <algorithm>

#include <cctype>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lantern::paradox {

	namespace {

		// How far a text's references are followed (`$A$` naming a text that
		// names `$B$`...): past it a reference reads as its key, so texts that
		// name each other in a ring end.
		constexpr int kMaxDepth = 6;

		bool IsLetter(char c) { return std::isalpha((unsigned char)c) || c == '_'; }

		std::string Humanise(std::string_view key)
		{
			// A key in capitals (`$UNKNOWN_KEY$`) reads as a sentence's words.
			std::string s(key);
			const bool capitals = std::none_of(s.begin(), s.end(), [](char c) { return c >= 'a' && c <= 'z'; });
			for (char& c : s)
				if (c == '_')
					c = ' ';
				else if (capitals)
					c = (char)std::tolower((unsigned char)c);
			if (capitals && !s.empty())
				s[0] = (char)std::toupper((unsigned char)s[0]);
			return s;
		}

		// The function a data function ends on, its arguments aside:
		// `ROOT.Char.GetSheHe` -> "GetSheHe",
		// `GetTrait('brave').GetName( ROOT.Char )` -> "GetName".
		std::string LastFunction(std::string_view inner)
		{
			std::string calls; // the chain without its argument lists
			int depth = 0;
			for (const char c : inner)
			{
				if (c == '(')
					depth++;
				else if (c == ')')
					depth = depth > 0 ? depth - 1 : 0;
				else if (depth == 0 && c != ' ')
					calls += c;
			}
			const size_t dot = calls.rfind('.');
			return dot == std::string::npos ? calls : calls.substr(dot + 1);
		}

		// What a data function names, in words (`ROOT.Char.GetSheHe` -> "they").
		std::string DataWord(std::string_view inner)
		{
			const std::string fn = LastFunction(inner);
			const std::string_view f = fn;
			struct Word
			{
				std::string_view Fn;
				std::string_view Says;
			};
			static constexpr Word words[] = {
				{ "GetSheHe", "they" }, { "GetHerHim", "them" }, { "GetHerHis", "their" }, { "GetHersHis", "theirs" },
				{ "GetHerselfHimself", "themselves" }, { "GetWomanMan", "person" }, { "GetDaughterSon", "child" },
				{ "GetQueenKing", "ruler" }, { "GetLadyLord", "ruler" }, { "GetTitleAsNameNoTooltip", "*title*" },
				{ "GetAdjective", "*adjective*" }, { "GetValue", "*n*" }, { "GetDateString", "*date*" },
			};
			for (const Word& w : words)
				if (f == w.Fn)
					return std::string(w.Says);
			// A name, whichever of the game's many spellings asks for it
			// (`GetShortUIName`, `GetTitledFirstName`, `GetNamePossessive`).
			if (f.substr(0, 3) == "Get" && f.find("Name") != std::string_view::npos)
			{
				// `[attacker.GetShortUIName]`: a name of a scope the text names by
				// a plain word reads as that word ("*attacker*").
				const std::string_view scope = inner.substr(0, std::min(inner.find('.'), inner.find('(')));
				const bool plain = scope.size() < inner.size() && !scope.empty() &&
					std::all_of(scope.begin(), scope.end(), [](char ch) { return ch >= 'a' && ch <= 'z'; });
				std::string says = plain && scope != "root" && scope != "this" && scope != "prev" ? "*" + std::string(scope) + "*" : "*name*";
				if (f.find("Possessive") != std::string_view::npos)
					says += "'s";
				return says;
			}
			return "…";
		}

		// A data function that names a thing by its key: `GetTrait('brave')`,
		// `Char.MakeScope.ScriptValue('x_cost')`. The function, the key, and
		// what follows the call.
		struct KeyedCall
		{
			std::string_view Fn;
			std::string_view Key;
			std::string_view Rest;
		};

		std::optional<KeyedCall> ReadKeyedCall(std::string_view inner)
		{
			const size_t paren = inner.find('(');
			if (paren == std::string_view::npos)
				return std::nullopt;
			size_t q = paren + 1;
			while (q < inner.size() && inner[q] == ' ')
				q++;
			if (q >= inner.size() || inner[q] != '\'')
				return std::nullopt;
			const size_t close = inner.find('\'', q + 1);
			if (close == std::string_view::npos)
				return std::nullopt;
			size_t end = close + 1;
			while (end < inner.size() && inner[end] == ' ')
				end++;
			if (end >= inner.size() || inner[end] != ')')
				return std::nullopt; // more arguments: not a thing named by its key
			size_t start = paren;
			while (start > 0 && inner[start - 1] != '.')
				start--;
			KeyedCall c;
			c.Fn = inner.substr(start, paren - start);
			c.Key = inner.substr(q + 1, close - q - 1);
			c.Rest = inner.substr(end + 1);
			return c;
		}

		struct TextWriter
		{
			const Lookup& Look;
			std::string Out;
			std::vector<std::string> Styles; // what each open `#code` closes with

			// A thing the text names by its key, in its own words: a script value
			// the caller knows as a number (asked as `script_value:<key>`), or
			// the name of a trait, a title, a building (the key's own text, or
			// `<key>_name`, or `trait_<key>` for a `GetTrait`). False when the
			// call names nothing by a key or asks for something else of it.
			bool Keyed(std::string_view call, int depth)
			{
				const std::optional<KeyedCall> c = ReadKeyedCall(call);
				if (!c || !Look || depth >= kMaxDepth)
					return false;
				const std::string key(c->Key);
				if (c->Fn == "ScriptValue")
				{
					if (!c->Rest.empty())
						return false;
					const std::optional<std::string> n = Look("script_value:" + key);
					Out += n ? *n : std::string("*n*");
					return true;
				}
				const std::string fn = LastFunction(c->Rest);
				const std::string_view last = fn;
				if (last.substr(0, 3) != "Get" || last.find("Name") == std::string_view::npos)
					return false;
				std::string type; // `GetTradeGoodType` -> "trade", `GetTrait` -> "trait"
				for (size_t i = c->Fn.substr(0, 3) == "Get" ? 3 : 0; i < c->Fn.size(); i++)
				{
					const char ch = c->Fn[i];
					if (!type.empty() && ch >= 'A' && ch <= 'Z')
						break;
					type += (char)std::tolower((unsigned char)ch);
				}
				for (const std::string& k : { key, key + "_name", type + "_" + key })
					if (const std::optional<std::string> found = Look(k))
					{
						Write(*found, depth + 1);
						return true;
					}
				return false;
			}

			void Write(std::string_view text, int depth)
			{
				size_t i = 0;
				while (i < text.size())
				{
					const char c = text[i];
					if (c == '$')
					{
						const size_t end = text.find('$', i + 1);
						if (end == std::string_view::npos)
						{
							Out += c;
							i++;
							continue;
						}
						std::string_view key = text.substr(i + 1, end - i - 1);
						const size_t bar = key.find('|');
						if (bar != std::string_view::npos)
							key = key.substr(0, bar);
						std::optional<std::string> found = depth < kMaxDepth && Look ? Look(key) : std::nullopt;
						if (found)
							Write(*found, depth + 1);
						else
							Out += Humanise(key);
						i = end + 1;
						continue;
					}
					if (c == '[')
					{
						const size_t end = text.find(']', i + 1);
						if (end == std::string_view::npos)
						{
							Out += c;
							i++;
							continue;
						}
						std::string_view inner = text.substr(i + 1, end - i - 1);
						// `[term|E]` is a game concept; anything with a dot or a call is a
						// data function, its `|U` (capitalise) kept.
						const size_t bar = inner.rfind('|');
						const std::string_view format = bar == std::string_view::npos ? std::string_view() : inner.substr(bar + 1);
						const std::string_view call = bar == std::string_view::npos ? inner : inner.substr(0, bar);
						if (bar != std::string_view::npos && call.find('(') == std::string_view::npos && call.find('.') == std::string_view::npos)
						{
							const std::string_view term = call;
							std::optional<std::string> label =
								depth < kMaxDepth && Look ? Look("game_concept_" + std::string(term)) : std::nullopt;
							if (label)
								Write(*label, depth + 1);
							else
								Out += Humanise(term);
						}
						else if (!Keyed(call, depth))
						{
							std::string word = DataWord(call);
							if (format.find('U') != std::string_view::npos)
							{
								const size_t letter = word.find_first_not_of("*");
								if (letter != std::string::npos)
									word[letter] = (char)std::toupper((unsigned char)word[letter]);
							}
							Out += word;
						}
						i = end + 1;
						continue;
					}
					if (c == '#')
					{
						if (i + 1 < text.size() && text[i + 1] == '!')
						{
							if (!Styles.empty())
							{
								Out += Styles.back();
								Styles.pop_back();
							}
							i += 2;
							continue;
						}
						size_t j = i + 1;
						while (j < text.size() && (IsLetter(text[j]) || text[j] == ';'))
							j++;
						if (j == i + 1)
						{
							Out += c;
							i++;
							continue;
						}
						std::string code(text.substr(i + 1, j - i - 1));
						for (char& ch : code)
							ch = (char)std::tolower((unsigned char)ch);
						std::string mark;
						if (code == "bold" || code == "b" || code.find("bold") != std::string::npos)
							mark = "**";
						else if (code == "italic" || code == "i" || code.find("italic") != std::string::npos)
							mark = "*";
						Out += mark;
						Styles.push_back(mark);
						if (j < text.size() && text[j] == ' ')
							j++;
						i = j;
						continue;
					}
					if (c == '@')
					{
						size_t j = i + 1;
						while (j < text.size() && (IsLetter(text[j]) || std::isdigit((unsigned char)text[j])))
							j++;
						if (j > i + 1 && j < text.size() && text[j] == '!')
						{
							i = j + 1;
							continue;
						}
					}
					if (c == '\\' && i + 1 < text.size())
					{
						const char n = text[i + 1];
						if (n == 'n')
						{
							Out += "\n\n";
							i += 2;
							continue;
						}
						if (n == 't')
						{
							Out += ' ';
							i += 2;
							continue;
						}
						if (n == '"' || n == '\\')
						{
							Out += n;
							i += 2;
							continue;
						}
					}
					Out += c;
					i++;
				}
			}
		};

		std::string Tidy(std::string s)
		{
			// Spaces run together (not across a line break), no space before
			// punctuation a dropped icon or code left, no blank ends.
			std::string out;
			out.reserve(s.size());
			for (size_t i = 0; i < s.size(); i++)
			{
				const char c = s[i];
				if (c == ' ' && (out.empty() || out.back() == ' ' || out.back() == '\n'))
					continue;
				if ((c == '.' || c == ',' || c == ':' || c == ';' || c == '!' || c == '?') && !out.empty() && out.back() == ' ')
					out.pop_back();
				if (c == '\n')
					while (!out.empty() && out.back() == ' ')
						out.pop_back();
				out += c;
			}
			while (!out.empty() && (out.back() == ' ' || out.back() == '\n'))
				out.pop_back();
			// A paragraph that was only something the game fills in (a data
			// function alone on its line) says nothing: it goes, and the blank
			// lines around it with it.
			std::string kept;
			size_t pos = 0;
			while (pos < out.size())
			{
				size_t end = out.find('\n', pos);
				if (end == std::string::npos)
					end = out.size();
				const std::string_view para = std::string_view(out).substr(pos, end - pos);
				bool says = false;
				for (size_t i = 0; i < para.size() && !says; i++)
				{
					if (para.compare(i, 3, "…") == 0)
						i += 2;
					else
						says = para[i] != ' ' && para[i] != '*';
				}
				if (says)
				{
					if (!kept.empty())
						kept += "\n\n";
					kept += para;
				}
				pos = end + 1;
			}
			return kept;
		}

	} // namespace

	std::string GameText(std::string_view text, const Lookup& lookup)
	{
		TextWriter w{ lookup, {}, {} };
		w.Write(text, 0);
		while (!w.Styles.empty())
		{
			w.Out += w.Styles.back();
			w.Styles.pop_back();
		}
		return Tidy(std::move(w.Out));
	}

} // namespace lantern::paradox
