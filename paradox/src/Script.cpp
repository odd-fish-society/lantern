#include "lantern/Paradox.h"

// The script and localisation readers: ParseScript, ParseLocalisation.

#include <algorithm>

#include <cctype>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lantern::paradox {

	namespace {

		// A UTF-8 byte order mark at a file's start (the game writes one) is not text.
		std::string_view WithoutBom(std::string_view text)
		{
			if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF)
				text.remove_prefix(3);
			return text;
		}

		// Blocks nested deeper than this are read past (a warning says so): no
		// script nests so deep, and a reader that follows any depth can be
		// made to run out of stack by a file of braces.
		constexpr int kMaxDepth = 200;

		// ---- script ----------------------------------------------------------

		enum class Tok
		{
			Word,
			String,
			Op,
			Open,
			Close,
			End,
		};

		struct Token
		{
			Tok Kind = Tok::End;
			std::string Text;
			int Line = 0;
			std::string Comment; // the comment block right above, when the token starts its line's statement
		};

		bool IsWordChar(char c)
		{
			switch (c)
			{
			case ' ': case '\t': case '\r': case '\n': case '{': case '}': case '=': case '<': case '>':
			case '!': case '?': case '#': case '"':
				return false;
			default:
				return true;
			}
		}

		std::string StripCommentLine(std::string_view s)
		{
			// `#` already gone: one space after it goes too, trailing spaces go.
			if (!s.empty() && s.front() == ' ')
				s.remove_prefix(1);
			while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r'))
				s.remove_suffix(1);
			return std::string(s);
		}

		// A rule (`# ---- the dive`, `# ====`) heads a part of the file: it
		// documents no statement, and ends the comment block above it.
		bool IsRule(std::string_view body)
		{
			size_t n = 0;
			while (n < body.size() && (body[n] == '-' || body[n] == '=' || body[n] == '*' || body[n] == '#' || body[n] == '~' || body[n] == '_'))
				n++;
			return n >= 3;
		}

		std::vector<Token> Lex(std::string_view text, std::vector<Warning>& warnings)
		{
			std::vector<Token> out;
			size_t i = 0;
			int line = 1;
			int lastTokenLine = 0;
			std::string pending;   // the comment block being gathered
			int pendingEnd = -10;  // the line it ends on
			auto push = [&](Tok kind, std::string token, int at) {
				Token t;
				t.Kind = kind;
				t.Text = std::move(token);
				t.Line = at;
				if (pendingEnd == at - 1 && at != lastTokenLine)
					t.Comment = pending;
				pending.clear();
				pendingEnd = -10;
				lastTokenLine = at;
				out.push_back(std::move(t));
			};
			while (i < text.size())
			{
				const char c = text[i];
				if (c == '\n')
				{
					line++;
					i++;
					continue;
				}
				if (c == ' ' || c == '\t' || c == '\r')
				{
					i++;
					continue;
				}
				if (c == '#')
				{
					size_t end = text.find('\n', i);
					if (end == std::string_view::npos)
						end = text.size();
					if (line != lastTokenLine) // a trailing comment documents nothing
					{
						const std::string body = StripCommentLine(text.substr(i + 1, end - i - 1));
						if (IsRule(body))
						{
							pending.clear();
							pendingEnd = -10;
						}
						else
						{
							if (pendingEnd == line - 1)
								pending += "\n" + body;
							else
								pending = body;
							pendingEnd = line;
						}
					}
					i = end;
					continue;
				}
				if (c == '{' || c == '}')
				{
					push(c == '{' ? Tok::Open : Tok::Close, std::string(1, c), line);
					i++;
					continue;
				}
				if (c == '"')
				{
					const int at = line;
					std::string s;
					i++;
					while (i < text.size() && text[i] != '"')
					{
						if (text[i] == '\\' && i + 1 < text.size() && text[i + 1] == '"')
						{
							s += '"';
							i += 2;
							continue;
						}
						if (text[i] == '\n')
							line++;
						s += text[i++];
					}
					if (i >= text.size())
						warnings.push_back({ at, "a string opened here never closes" });
					i++; // the closing quote
					push(Tok::String, std::move(s), at);
					continue;
				}
				if (c == '=' || c == '<' || c == '>' || c == '!' || c == '?')
				{
					std::string op(1, c);
					if (i + 1 < text.size() && text[i + 1] == '=')
						op += '=';
					if (op == "!" || op == "?")
					{
						// not an operator: part of a word (`!` and `?` alone are not script)
						size_t j = i + 1;
						while (j < text.size() && IsWordChar(text[j]))
							j++;
						push(Tok::Word, std::string(text.substr(i, j - i)), line);
						i = j;
						continue;
					}
					push(Tok::Op, op, line);
					i += op.size();
					continue;
				}
				size_t j = i;
				while (j < text.size() && IsWordChar(text[j]))
					j++;
				push(Tok::Word, std::string(text.substr(i, j - i)), line);
				i = j;
			}
			Token end;
			end.Kind = Tok::End;
			end.Line = line;
			out.push_back(std::move(end));
			return out;
		}

		struct Parser
		{
			const std::vector<Token>& T;
			std::vector<Warning>& W;
			size_t P = 0;

			const Token& Peek() const { return T[P]; }

			// Reads past a block whose opening brace is already read; returns
			// the line of the brace that closed it (or the file's last).
			int Skip()
			{
				for (int open = 1;; P++)
				{
					const Token& t = Peek();
					if (t.Kind == Tok::End)
						return t.Line;
					if (t.Kind == Tok::Open)
						open++;
					else if (t.Kind == Tok::Close && --open == 0)
					{
						P++;
						return t.Line;
					}
				}
			}

			// A block's statements, its opening brace already read: read into
			// `out`, or read past when it is nested too deep.
			int Block(std::vector<Node>& out, int openLine, int depth)
			{
				if (depth < kMaxDepth)
					return List(out, false, openLine, depth + 1);
				W.push_back({ openLine, "a block nested deeper than " + std::to_string(kMaxDepth) + " is not read" });
				return Skip();
			}

			// Reads statements until the closing brace (nested) or the end
			// (top); returns the line of the brace that closed it.
			int List(std::vector<Node>& out, bool top, int openLine, int depth)
			{
				for (;;)
				{
					const Token& t = Peek();
					switch (t.Kind)
					{
					case Tok::End:
						if (!top)
							W.push_back({ openLine, "a brace opened here never closes" });
						return t.Line;
					case Tok::Close:
						P++;
						if (top)
						{
							W.push_back({ t.Line, "a closing brace with nothing open" });
							continue;
						}
						return t.Line;
					case Tok::Open:
					{
						Node n;
						n.Block = true;
						n.Line = t.Line;
						n.Comment = t.Comment;
						P++;
						n.EndLine = Block(n.Children, n.Line, depth);
						out.push_back(std::move(n));
						continue;
					}
					case Tok::Op:
						W.push_back({ t.Line, "an operator with no key before it: '" + t.Text + "'" });
						P++;
						continue;
					case Tok::Word:
					case Tok::String:
						break;
					}
					Node n;
					n.Line = t.Line;
					n.EndLine = t.Line;
					n.Comment = t.Comment;
					const Token first = t;
					P++;
					if (Peek().Kind != Tok::Op)
					{
						n.Value = first.Text;
						n.Quoted = first.Kind == Tok::String;
						out.push_back(std::move(n));
						continue;
					}
					n.Key = first.Text;
					n.Op = Peek().Text;
					P++;
					const Token& v = Peek();
					if (v.Kind == Tok::Open)
					{
						n.Block = true;
						P++;
						n.EndLine = Block(n.Children, n.Line, depth);
					}
					else if (v.Kind == Tok::Word || v.Kind == Tok::String)
					{
						n.Value = v.Text;
						n.Quoted = v.Kind == Tok::String;
						n.EndLine = v.Line;
						P++;
						if (Peek().Kind == Tok::Open) // `hsv { ... }`: a value word and its block
						{
							n.Block = true;
							const int at = Peek().Line;
							P++;
							n.EndLine = Block(n.Children, at, depth);
						}
					}
					else
						W.push_back({ n.Line, "'" + n.Key + " " + n.Op + "' has no value" });
					out.push_back(std::move(n));
				}
			}
		};

	} // namespace

	Script ParseScript(std::string_view text)
	{
		Script s;
		const std::vector<Token> tokens = Lex(WithoutBom(text), s.Warnings);
		Parser p{ tokens, s.Warnings };
		p.List(s.Nodes, true, 0, 0);
		// In the file's order, whichever pass found them.
		std::stable_sort(s.Warnings.begin(), s.Warnings.end(), [](const Warning& a, const Warning& b) { return a.Line < b.Line; });
		return s;
	}

	Localisation ParseLocalisation(std::string_view text)
	{
		Localisation l;
		text = WithoutBom(text);
		int line = 0;
		size_t pos = 0;
		while (pos <= text.size())
		{
			size_t end = text.find('\n', pos);
			if (end == std::string_view::npos)
				end = text.size();
			std::string_view s = text.substr(pos, end - pos);
			pos = end + 1;
			line++;
			while (!s.empty() && (s.back() == '\r' || s.back() == ' ' || s.back() == '\t'))
				s.remove_suffix(1);
			size_t k = 0;
			while (k < s.size() && (s[k] == ' ' || s[k] == '\t'))
				k++;
			s.remove_prefix(k);
			if (s.empty() || s.front() == '#')
			{
				if (end == text.size())
					break;
				continue;
			}
			const size_t colon = s.find(':');
			if (colon == std::string_view::npos)
			{
				l.Warnings.push_back({ line, "a line that is no `key: \"text\"`" });
				continue;
			}
			const std::string_view key = s.substr(0, colon);
			if (l.Language.empty() && key.size() > 2 && key.substr(0, 2) == "l_" && s.find('"') == std::string_view::npos)
			{
				l.Language = std::string(key.substr(2));
				continue;
			}
			const size_t open = s.find('"', colon);
			const size_t close = s.rfind('"');
			if (open == std::string_view::npos || close == open)
			{
				l.Warnings.push_back({ line, "'" + std::string(key) + "' has no quoted text" });
				continue;
			}
			LocEntry e;
			e.Key = std::string(key);
			e.Text = std::string(s.substr(open + 1, close - open - 1));
			e.Line = line;
			l.Entries.push_back(std::move(e));
			if (end == text.size())
				break;
		}
		return l;
	}

} // namespace lantern::paradox
