// The house-style header scanner (lantern/Cpp.h). One pass over the text:
// comments and preprocessor lines are read where they stand, everything
// else is a statement read up to its ';' or its '{' at the top level, and a
// '{' opens a scope (a namespace, a class, an enum), skips a function's body
// or belongs to an initializer.

#include "lantern/Cpp.h"

#include <algorithm>
#include <cctype>
#include <map>

namespace lantern::cpp {

	namespace {

		bool IsIdent(char c) { return std::isalnum((unsigned char)c) || c == '_'; }

		std::string Trim(std::string_view s)
		{
			const size_t a = s.find_first_not_of(" \t\r\n");
			if (a == std::string_view::npos)
				return {};
			const size_t b = s.find_last_not_of(" \t\r\n");
			return std::string(s.substr(a, b - a + 1));
		}

		// Whitespace runs as one space; none after '(' / '[' / '<' or before
		// ')' / ']' / ',' / '>' / ';'.
		std::string Normalize(std::string_view s)
		{
			std::string out;
			bool space = false;
			for (char c : s)
			{
				if (std::isspace((unsigned char)c))
				{
					space = !out.empty();
					continue;
				}
				if (space && !out.empty() && out.back() != '(' && out.back() != '[' && c != ')' && c != ']' && c != ',' && c != ';')
					out += ' ';
				space = false;
				out += c;
			}
			return out;
		}

		bool StartsWithWord(std::string_view s, std::string_view word)
		{
			return s.size() >= word.size() && s.substr(0, word.size()) == word && (s.size() == word.size() || !IsIdent(s[word.size()]));
		}

		// Removes a leading word (and the space after it).
		bool EatWord(std::string& s, std::string_view word)
		{
			if (!StartsWithWord(s, word))
				return false;
			s = Trim(std::string_view(s).substr(word.size()));
			return true;
		}

		// The index of the bracket closing the one at `open` ((), [], {}, <>),
		// strings and nested brackets skipped; npos when it is not closed.
		size_t Closing(std::string_view s, size_t open)
		{
			const char o = s[open];
			const char c = o == '(' ? ')' : o == '[' ? ']' : o == '{' ? '}' : '>';
			int depth = 0;
			for (size_t i = open; i < s.size(); i++)
			{
				const char ch = s[i];
				if (ch == '"' || ch == '\'')
				{
					for (i++; i < s.size() && s[i] != ch; i++)
						if (s[i] == '\\')
							i++;
					continue;
				}
				if (ch == o)
					depth++;
				else if (ch == c && --depth == 0)
					return i;
			}
			return std::string_view::npos;
		}

		// Attributes ([[...]], alignas(...)) left out of a declaration.
		std::string StripAttributes(std::string s)
		{
			for (size_t at = s.find("[["); at != std::string::npos; at = s.find("[["))
			{
				const size_t end = s.find("]]", at);
				if (end == std::string::npos)
					break;
				s.erase(at, end + 2 - at);
			}
			for (size_t at = s.find("alignas("); at != std::string::npos; at = s.find("alignas("))
			{
				const size_t end = Closing(s, at + 7);
				if (end == std::string::npos)
					break;
				s.erase(at, end + 1 - at);
			}
			return Trim(s);
		}

		// The last identifier of `s` and where it starts (npos for none).
		size_t LastIdent(std::string_view s, std::string& name)
		{
			size_t end = s.size();
			while (end > 0 && std::isspace((unsigned char)s[end - 1]))
				end--;
			size_t start = end;
			while (start > 0 && IsIdent(s[start - 1]))
				start--;
			if (start == end || std::isdigit((unsigned char)s[start]))
				return std::string_view::npos;
			name = std::string(s.substr(start, end - start));
			return start;
		}

		// A top-level character of `s` (not inside brackets or strings).
		size_t TopLevel(std::string_view s, char what, size_t from = 0)
		{
			int depth = 0;
			for (size_t i = from; i < s.size(); i++)
			{
				const char c = s[i];
				if (c == '"' || c == '\'')
				{
					for (i++; i < s.size() && s[i] != c; i++)
						if (s[i] == '\\')
							i++;
					continue;
				}
				if (c == what && depth == 0)
					return i;
				if (c == '(' || c == '[' || c == '{')
					depth++;
				else if (c == ')' || c == ']' || c == '}')
					depth--;
				else if (c == '<' && depth >= 0)
				{
					// A template argument list (Foo<int, 2>): its ',' are not
					// declarators'. A comparison (a < b) has no closing '>'.
					const size_t close = Closing(s, i);
					if (close != std::string_view::npos && s.substr(i, close - i).find_first_of(";{") == std::string_view::npos
						&& i > 0 && (IsIdent(s[i - 1]) || s[i - 1] == ' '))
					{
						if (what == '<')
							return i;
						i = close;
					}
				}
			}
			return std::string_view::npos;
		}

		bool IsUpperIdent(std::string_view s)
		{
			if (s.empty())
				return false;
			for (char c : s)
				if (!(std::isupper((unsigned char)c) || std::isdigit((unsigned char)c) || c == '_'))
					return false;
			return true;
		}

		// The top-level '=' that starts an initializer: not one that is part of
		// an operator's name (`operator=`, `operator==`, `operator|=`).
		size_t AssignEq(std::string_view decl, size_t from = 0)
		{
			for (size_t eq = TopLevel(decl, '=', from); eq != std::string_view::npos; eq = TopLevel(decl, '=', eq + 1))
			{
				size_t back = eq;
				while (back > 0 && std::string_view("=!<>+-*/%&|^~ ").find(decl[back - 1]) != std::string_view::npos)
					back--;
				if (back >= 8 && decl.substr(back - 8, 8) == "operator" && (back == 8 || !IsIdent(decl[back - 9])))
					continue;
				// The rest of an operator token (`==`, `<=`) is not an assignment.
				if (eq + 1 < decl.size() && decl[eq + 1] == '=')
				{
					eq++;
					continue;
				}
				if (eq > 0 && std::string_view("=!<>").find(decl[eq - 1]) != std::string_view::npos)
					continue;
				return eq;
			}
			return std::string_view::npos;
		}

		struct Scope
		{
			enum class Kind
			{
				Namespace,
				Class,
				Skip, // an anonymous or internal namespace, a private nested class
			};
			Kind K = Kind::Namespace;
			std::string Name;   // qualified: ns::Outer::Inner
			bool Public = true; // the current access in a class
		};

		struct Comment
		{
			std::vector<std::string> Lines;
			int FirstLine = 0;
			int LastLine = -10;
			bool Triple = false;
		};

		class Scanner
		{
		public:
			Scanner(std::string_view text, const Options& options, Result& out)
				: m_Text(text)
				, m_Options(options)
				, m_Out(out)
			{
				m_Scopes.push_back({ Scope::Kind::Namespace, {}, true });
			}

			void Run()
			{
				ParseScope();
			}

		private:
			std::string_view m_Text;
			const Options& m_Options;
			Result& m_Out;
			size_t m_Pos = 0;
			int m_Line = 1;
			std::vector<Scope> m_Scopes;
			std::vector<std::string> m_Conditions;
			Comment m_Pending;
			std::map<std::string, size_t> m_Index;
			// A comment above a run of #define lines documents each of them
			// (CHECK, REQUIRE, WARN under one paragraph).
			std::vector<std::string> m_MacroDoc;
			int m_MacroLine = -10;

			bool AtEnd() const { return m_Pos >= m_Text.size(); }
			char Peek(size_t ahead = 0) const { return m_Pos + ahead < m_Text.size() ? m_Text[m_Pos + ahead] : '\0'; }

			void Advance()
			{
				if (m_Text[m_Pos] == '\n')
					m_Line++;
				m_Pos++;
			}

			bool Skipping() const { return m_Scopes.back().K == Scope::Kind::Skip; }

			void Warn(int line, std::string message) { m_Out.Warnings.push_back({ line, std::move(message) }); }

			std::string Qualified(std::string_view name) const
			{
				const std::string& outer = m_Scopes.back().Name;
				return outer.empty() ? std::string(name) : outer + "::" + std::string(name);
			}

			// A comment line at the cursor (`//` to the line's end): its text,
			// and whether it is a `///` doc line.
			std::string ReadLineComment(bool& triple)
			{
				const size_t start = m_Pos;
				while (!AtEnd() && Peek() != '\n')
					m_Pos++;
				std::string_view c = m_Text.substr(start, m_Pos - start);
				triple = c.size() >= 3 && c.substr(0, 3) == "///" && (c.size() == 3 || c[3] != '/');
				c.remove_prefix(triple ? 3 : 2);
				if (!c.empty() && c.front() == ' ')
					c.remove_prefix(1);
				while (!c.empty() && (c.back() == '\r' || c.back() == ' '))
					c.remove_suffix(1);
				return std::string(c);
			}

			void AddPending(int line, std::string text, bool triple)
			{
				if (m_Pending.LastLine != line - 1)
					m_Pending = Comment{ {}, line, line, false };
				// A `///` block keeps only its `///` lines (a `//` line in it is
				// an engineering note); a plain block keeps every line.
				if (triple && !m_Pending.Triple)
				{
					m_Pending.Lines.clear();
					m_Pending.Triple = true;
				}
				if (triple || !m_Pending.Triple)
					m_Pending.Lines.push_back(std::move(text));
				m_Pending.LastLine = line;
			}

			// The doc of a declaration starting on `line`: the comment block
			// that ends right above it.
			std::vector<std::string> DocFor(int line)
			{
				std::vector<std::string> lines;
				if (m_Pending.LastLine == line - 1 && (m_Pending.Triple || m_Options.PlainComments))
					lines = m_Pending.Lines;
				m_Pending = Comment{};
				return lines;
			}

			// A comment on the rest of the current line (after a declaration's
			// end): consumed, so it never documents the next line.
			std::vector<std::string> TrailingComment()
			{
				size_t at = m_Pos;
				while (at < m_Text.size() && (m_Text[at] == ' ' || m_Text[at] == '\t'))
					at++;
				if (at + 1 >= m_Text.size() || m_Text[at] != '/' || m_Text[at + 1] != '/')
					return {};
				m_Pos = at;
				bool triple = false;
				std::string text = ReadLineComment(triple);
				if (!(triple || m_Options.PlainComments) || text.empty())
					return {};
				return { std::move(text) };
			}

			void SkipBlockComment()
			{
				m_Pos += 2;
				while (!AtEnd() && !(Peek() == '*' && Peek(1) == '/'))
					Advance();
				m_Pos = std::min(m_Text.size(), m_Pos + 2);
			}

			std::vector<std::string> Flags() const
			{
				std::vector<std::string> flags;
				for (const std::string& c : m_Conditions)
					if (!c.empty())
						flags.push_back("#if " + c);
				return flags;
			}

			void Preprocessor()
			{
				const int line = m_Line;
				std::string text;
				while (!AtEnd())
				{
					if (Peek() == '\\' && Peek(1) == '\n')
					{
						text += ' ';
						Advance();
						Advance();
						continue;
					}
					if (Peek() == '\n')
						break;
					if (Peek() == '/' && Peek(1) == '/')
					{
						while (!AtEnd() && Peek() != '\n')
							m_Pos++;
						break;
					}
					text += Peek();
					m_Pos++;
				}
				std::string t = Trim(std::string_view(text).substr(1));
				auto word = [&](std::string_view w) { return StartsWithWord(t, w); };
				auto rest = [&](size_t n) { return Trim(std::string_view(t).substr(n)); };
				if (word("ifndef"))
				{
					// An include guard: `#ifndef X` then `#define X`.
					const std::string name = rest(6);
					size_t look = m_Pos;
					while (look < m_Text.size() && std::isspace((unsigned char)m_Text[look]))
						look++;
					const bool guard = m_Text.substr(look).rfind("#define " + name, 0) == 0;
					m_Conditions.push_back(guard ? std::string() : "!defined(" + name + ")");
				}
				else if (word("ifdef"))
					m_Conditions.push_back("defined(" + rest(5) + ")");
				else if (word("if"))
					m_Conditions.push_back(rest(2));
				else if (word("elif"))
				{
					if (!m_Conditions.empty())
						m_Conditions.back() = rest(4);
				}
				else if (word("else"))
				{
					if (!m_Conditions.empty() && !m_Conditions.back().empty())
						m_Conditions.back() = "!(" + m_Conditions.back() + ")";
				}
				else if (word("endif"))
				{
					if (!m_Conditions.empty())
						m_Conditions.pop_back();
				}
				else if (word("define") && !Skipping())
				{
					std::vector<std::string> doc = DocFor(line);
					if (doc.empty() && line == m_MacroLine + 1)
						doc = m_MacroDoc;
					m_MacroDoc = doc;
					m_MacroLine = m_Line;
					std::string def = rest(6);
					size_t end = 0;
					while (end < def.size() && IsIdent(def[end]))
						end++;
					const std::string name = def.substr(0, end);
					std::string signature = name;
					if (end < def.size() && def[end] == '(')
					{
						const size_t close = def.find(')', end);
						signature = def.substr(0, close == std::string::npos ? def.size() : close + 1);
					}
					if (!doc.empty() && !name.empty())
					{
						doc::Entry e;
						e.Id = "macro:" + name;
						e.Kind = "macro";
						e.Name = name;
						e.Signature = Normalize(signature);
						Emit(std::move(e), doc, line);
					}
					return;
				}
				m_Pending = Comment{};
			}

			void Emit(doc::Entry e, const std::vector<std::string>& doc, int line)
			{
				if (m_Options.DocumentedOnly && doc.empty())
					return;
				const doc::Comment c = doc::ParseComment(doc);
				e.Brief = c.Brief;
				e.Body = c.Body;
				e.SeeAlso = c.SeeAlso;
				e.Deprecated = c.Deprecated;
				e.Source = m_Options.Source + ":" + std::to_string(line);
				e.Plugin = m_Options.Plugin;
				const std::vector<std::string> flags = Flags();
				e.Flags.insert(e.Flags.end(), flags.begin(), flags.end());
				// An overload: one entry, every signature, the first documented
				// overload's doc.
				if (const auto it = m_Index.find(e.Id); it != m_Index.end())
				{
					doc::Entry& first = m_Out.Entries[it->second];
					if (!e.Signature.empty() && first.Signature.find(e.Signature) == std::string::npos)
						first.Signature += "\n" + e.Signature;
					if (first.Brief.empty() && !e.Brief.empty())
					{
						first.Brief = e.Brief;
						first.Body = e.Body;
						first.Source = e.Source;
					}
					return;
				}
				m_Index.emplace(e.Id, m_Out.Entries.size());
				m_Out.Entries.push_back(std::move(e));
			}

			// Reads a statement from the cursor to its ';' (consumed) or to a
			// '{' at its top level (not consumed); comments inside are dropped.
			// `brace` says which ended it.
			std::string ReadStatement(bool& brace)
			{
				std::string text;
				int depth = 0;
				brace = false;
				while (!AtEnd())
				{
					const char c = Peek();
					if (c == '/' && Peek(1) == '/')
					{
						while (!AtEnd() && Peek() != '\n')
							m_Pos++;
						continue;
					}
					if (c == '/' && Peek(1) == '*')
					{
						SkipBlockComment();
						text += ' ';
						continue;
					}
					if (c == '"' || c == '\'')
					{
						text += c;
						m_Pos++;
						while (!AtEnd() && Peek() != c)
						{
							if (Peek() == '\\')
							{
								text += Peek();
								m_Pos++;
							}
							text += Peek();
							Advance();
						}
						if (!AtEnd())
						{
							text += c;
							m_Pos++;
						}
						continue;
					}
					if (c == '#' && (text.empty() || Trim(text).empty()))
						return text; // a directive where a statement would start
					if (depth == 0 && c == ';')
					{
						m_Pos++;
						return text;
					}
					if (depth == 0 && c == '{')
					{
						brace = true;
						return text;
					}
					if (depth == 0 && c == '}')
						return text; // the scope ends without a ';'
					if (c == '(' || c == '[')
						depth++;
					else if ((c == ')' || c == ']') && depth > 0)
						depth--;
					else if (c == '{')
						depth++;
					else if (c == '}' && depth > 0)
						depth--;
					text += c;
					Advance();
				}
				return text;
			}

			// Skips a balanced { ... } at the cursor.
			void SkipBraces()
			{
				int depth = 0;
				while (!AtEnd())
				{
					const char c = Peek();
					if (c == '/' && Peek(1) == '/')
					{
						while (!AtEnd() && Peek() != '\n')
							m_Pos++;
						continue;
					}
					if (c == '/' && Peek(1) == '*')
					{
						SkipBlockComment();
						continue;
					}
					if (c == '"' || c == '\'')
					{
						m_Pos++;
						while (!AtEnd() && Peek() != c)
						{
							if (Peek() == '\\')
								m_Pos++;
							Advance();
						}
						m_Pos++;
						continue;
					}
					if (c == '{')
						depth++;
					else if (c == '}' && --depth == 0)
					{
						m_Pos++;
						return;
					}
					Advance();
				}
			}

			void SkipSpace(bool& blankLine)
			{
				int newlines = 0;
				while (!AtEnd() && std::isspace((unsigned char)Peek()))
				{
					if (Peek() == '\n')
						newlines++;
					Advance();
				}
				blankLine = newlines >= 2;
			}

			bool AccessSpecifier()
			{
				for (const char* word : { "public", "private", "protected" })
				{
					const std::string_view w(word);
					if (m_Text.substr(m_Pos).rfind(w, 0) != 0 || IsIdent(Peek(w.size())))
						continue;
					size_t at = m_Pos + w.size();
					while (at < m_Text.size() && (m_Text[at] == ' ' || m_Text[at] == '\t'))
						at++;
					if (at < m_Text.size() && m_Text[at] == ':' && (at + 1 >= m_Text.size() || m_Text[at + 1] != ':'))
					{
						m_Scopes.back().Public = w == "public";
						m_Pos = at + 1;
						m_Pending = Comment{};
						return true;
					}
				}
				return false;
			}

			// The scope's contents up to its '}' (consumed), or the end.
			void ParseScope()
			{
				while (!AtEnd())
				{
					bool blank = false;
					SkipSpace(blank);
					if (blank)
						m_Pending = Comment{};
					if (AtEnd())
						return;
					const char c = Peek();
					if (c == '/' && Peek(1) == '/')
					{
						const int line = m_Line;
						bool triple = false;
						std::string text = ReadLineComment(triple);
						AddPending(line, std::move(text), triple);
						continue;
					}
					if (c == '/' && Peek(1) == '*')
					{
						SkipBlockComment();
						continue;
					}
					if (c == '#')
					{
						Preprocessor();
						continue;
					}
					if (c == '}')
					{
						m_Pos++;
						return;
					}
					if (m_Scopes.back().K == Scope::Kind::Class && AccessSpecifier())
						continue;
					Statement();
				}
			}

			void Statement()
			{
				const int line = m_Line;
				bool brace = false;
				std::string text = Trim(ReadStatement(brace));
				if (text.empty() && !brace)
				{
					if (!AtEnd() && Peek() != '}' && Peek() != '#')
						m_Pos++; // a stray ';'
					return;
				}
				std::vector<std::string> doc = DocFor(line);
				// A macro invocation standing alone (no ';'): `LOOM_API(x)` on its
				// own line - its line, not the next declaration's.
				{
					std::string head;
					size_t end = 0;
					while (end < text.size() && IsIdent(text[end]))
						end++;
					head = text.substr(0, end);
					if (IsUpperIdent(head) && end < text.size() && text[end] == '(')
					{
						const size_t close = Closing(text, end);
						if (close != std::string::npos && close + 1 < text.size())
						{
							const std::string restText = text.substr(close + 1);
							const size_t nl = text.find('\n', close);
							if (nl != std::string::npos && Trim(std::string_view(text).substr(close + 1, nl - close - 1)).empty())
								text = Trim(restText);
						}
					}
				}
				const bool publicHere = m_Scopes.back().K != Scope::Kind::Class || m_Scopes.back().Public;
				const bool emit = !Skipping() && publicHere;

				std::string decl = StripAttributes(Normalize(text));
				std::string templ;
				if (StartsWithWord(decl, "template"))
				{
					const size_t open = decl.find('<');
					const size_t close = open == std::string::npos ? std::string::npos : Closing(decl, open);
					if (close != std::string::npos)
					{
						templ = decl.substr(0, close + 1) + " ";
						decl = Trim(std::string_view(decl).substr(close + 1));
					}
				}

				if (brace)
				{
					OpenBrace(decl, templ, doc, line, emit);
					return;
				}
				Declaration(decl, templ, doc, line, emit);
			}

			// A statement that reached a '{': a scope, a function body or an
			// initializer.
			void OpenBrace(std::string decl, const std::string& templ, std::vector<std::string> doc, int line, bool emit)
			{
				std::string head = decl;
				for (const char* spec : { "inline", "export" })
					EatWord(head, spec);
				if (StartsWithWord(head, "namespace"))
				{
					std::string name = Trim(std::string_view(head).substr(9));
					m_Pos++; // the '{'
					const bool skip = Skipping() || name.empty()
						|| std::any_of(m_Options.SkipNamespaces.begin(), m_Options.SkipNamespaces.end(), [&](const std::string& skipped) {
							   // `detail` skips `namespace detail` and `namespace a::detail`.
							   size_t start = 0;
							   for (size_t end = name.find("::"); ; end = name.find("::", start))
							   {
								   if (name.substr(start, end == std::string::npos ? std::string::npos : end - start) == skipped)
									   return true;
								   if (end == std::string::npos)
									   return false;
								   start = end + 2;
							   }
						   });
					std::string qualified = Qualified(name);
					if (!skip && !doc.empty())
					{
						doc::Entry e;
						e.Id = "namespace:" + qualified;
						e.Kind = "namespace";
						e.Name = qualified;
						Emit(std::move(e), doc, line);
					}
					m_Scopes.push_back({ skip ? Scope::Kind::Skip : Scope::Kind::Namespace, qualified, true });
					ParseScope();
					m_Scopes.pop_back();
					return;
				}
				const bool isEnum = StartsWithWord(head, "enum");
				const bool isClass = StartsWithWord(head, "class") || StartsWithWord(head, "struct") || StartsWithWord(head, "union");
				const size_t paren = TopLevel(head, '(');
				if (isEnum)
				{
					EnumScope(head, doc, line, emit);
					return;
				}
				if (isClass && (paren == std::string::npos || head.find(':') < paren))
				{
					ClassScope(head, templ, doc, line, emit);
					return;
				}
				if (paren != std::string::npos && AssignEq(head) > paren)
				{
					// A function's definition: its declaration, its body skipped.
					SkipBraces();
					TrailingComment();
					Function(head, templ, doc, line, emit);
					return;
				}
				// An initializer: `Type name{ ... };` or `= { ... }`.
				std::string rest;
				const size_t open = m_Pos;
				SkipBraces();
				rest = std::string(m_Text.substr(open, m_Pos - open));
				bool more = false;
				const std::string tail = ReadStatement(more);
				if (more)
					SkipBraces();
				std::vector<std::string> trailing = TrailingComment();
				if (doc.empty())
					doc = trailing;
				Declaration(Normalize(decl + rest + tail), templ, doc, line, emit);
			}

			void ClassScope(const std::string& head, const std::string& templ, std::vector<std::string> doc, int line, bool emit)
			{
				std::string h = head;
				const bool isStruct = !StartsWithWord(h, "class");
				EatWord(h, "class") || EatWord(h, "struct") || EatWord(h, "union");
				h = StripAttributes(h);
				// The name: the identifier before `final`, ':' or the end.
				std::string beforeBases = h.substr(0, h.find(':') == std::string::npos ? h.size() : h.find(':'));
				// `Name :` vs `ns::Name :` - a qualified name keeps its '::'.
				if (const size_t colons = h.find("::"); colons != std::string::npos && colons == h.find(':'))
				{
					const size_t single = h.find(':', colons + 2);
					beforeBases = h.substr(0, single == std::string::npos ? h.size() : single);
				}
				beforeBases = Trim(beforeBases);
				if (beforeBases.size() > 6 && beforeBases.compare(beforeBases.size() - 6, 6, " final") == 0)
					beforeBases.resize(beforeBases.size() - 6);
				std::string name;
				if (LastIdent(beforeBases, name) == std::string::npos)
				{
					// An anonymous struct or union: its members are its owner's.
					m_Pos++;
					ParseScope();
					bool more = false;
					ReadStatement(more);
					return;
				}
				const std::string qualified = Qualified(name);
				if (emit)
				{
					doc::Entry e;
					e.Id = "type:" + qualified;
					e.Kind = "type";
					e.Name = qualified;
					e.Signature = templ + Normalize(head);
					Emit(std::move(e), doc, line);
				}
				m_Pos++; // the '{'
				m_Scopes.push_back({ emit ? Scope::Kind::Class : Scope::Kind::Skip, qualified, isStruct });
				ParseScope();
				m_Scopes.pop_back();
				// Declarators after the body (`} instance;`) are not read.
				bool more = false;
				ReadStatement(more);
				TrailingComment();
			}

			void EnumScope(const std::string& head, const std::vector<std::string>& doc, int line, bool emit)
			{
				std::string h = head;
				EatWord(h, "enum");
				EatWord(h, "class") || EatWord(h, "struct");
				h = StripAttributes(h);
				std::string base;
				if (const size_t colon = TopLevel(h, ':'); colon != std::string::npos && h.find("::") != colon)
				{
					base = Trim(std::string_view(h).substr(colon + 1));
					h = Trim(std::string_view(h).substr(0, colon));
				}
				std::string name;
				const bool named = LastIdent(h, name) != std::string::npos;
				const std::string qualified = named ? Qualified(name) : std::string();
				if (emit && named)
				{
					doc::Entry e;
					e.Id = "enum:" + qualified;
					e.Kind = "enum";
					e.Name = qualified;
					e.Type = base;
					e.Signature = Normalize(head);
					Emit(std::move(e), doc, line);
				}
				m_Pos++; // the '{'
				// The values: comma-separated, each with the comment block above
				// it or the comment after it on its line.
				while (!AtEnd())
				{
					bool blank = false;
					SkipSpace(blank);
					if (blank)
						m_Pending = Comment{};
					if (Peek() == '/' && Peek(1) == '/')
					{
						const int l = m_Line;
						bool triple = false;
						std::string text = ReadLineComment(triple);
						AddPending(l, std::move(text), triple);
						continue;
					}
					if (Peek() == '/' && Peek(1) == '*')
					{
						SkipBlockComment();
						continue;
					}
					if (Peek() == '#')
					{
						Preprocessor();
						continue;
					}
					if (Peek() == '}')
					{
						m_Pos++;
						break;
					}
					const int valueLine = m_Line;
					std::string value;
					int depth = 0;
					while (!AtEnd())
					{
						const char c = Peek();
						if (c == '/' && (Peek(1) == '/' || Peek(1) == '*'))
							break;
						if (depth == 0 && (c == ',' || c == '}'))
							break;
						if (c == '(' || c == '{' || c == '[')
							depth++;
						else if (c == ')' || c == '}' || c == ']')
							depth--;
						value += c;
						Advance();
					}
					if (Peek() == ',')
						m_Pos++;
					std::vector<std::string> valueDoc = DocFor(valueLine);
					std::vector<std::string> trailing = TrailingComment();
					if (valueDoc.empty())
						valueDoc = trailing;
					value = Trim(value);
					if (value.empty())
						continue;
					std::string valueName = value, valueInit;
					if (const size_t eq = value.find('='); eq != std::string::npos)
					{
						valueName = Trim(std::string_view(value).substr(0, eq));
						valueInit = Normalize(Trim(std::string_view(value).substr(eq + 1)));
					}
					valueName = StripAttributes(valueName);
					if (emit && named)
					{
						doc::Entry e;
						e.Id = "enumerator:" + qualified + "." + valueName;
						e.Kind = "enumerator";
						e.Name = qualified + "." + valueName;
						e.Default = valueInit;
						Emit(std::move(e), valueDoc, valueLine);
					}
				}
				bool more = false;
				ReadStatement(more);
				TrailingComment();
			}

			void Function(std::string decl, const std::string& templ, const std::vector<std::string>& doc, int line, bool emit)
			{
				size_t paren = TopLevel(decl, '(');
				std::string before = Trim(std::string_view(decl).substr(0, paren));
				std::string name;
				if (const size_t op = before.rfind("operator"); op != std::string::npos && (op == 0 || !IsIdent(before[op - 1])))
				{
					name = Trim(std::string_view(before).substr(op));
					// `operator()`: its own "()" first, then the parameters.
					if (name == "operator" && decl.compare(paren, 2, "()") == 0)
					{
						name = "operator()";
						paren = TopLevel(decl, '(', paren + 2);
						if (paren == std::string::npos)
							return;
					}
				}
				else if (LastIdent(before, name) == std::string::npos)
				{
					Warn(line, "cannot read the declaration: " + decl.substr(0, 80));
					return;
				}
				else if (const size_t start = before.size() - name.size(); start > 0 && before[start - 1] == '~')
					name = "~" + name;
				for (const char* keyword : { "sizeof", "alignof", "decltype", "static_assert", "noexcept", "requires" })
					if (name == keyword)
						return;
				// A qualified definition (Class::Fn) belongs to a source file.
				if (before.size() > name.size() + 2 && before.compare(before.size() - name.size() - 2, 2, "::") == 0)
					return;
				std::string tail = decl.substr(paren);
				if (tail.find("= delete") != std::string::npos)
					return;
				if (StartsWithWord(before, "friend") || StartsWithWord(before, "using") || StartsWithWord(before, "typedef"))
					return;
				if (!emit)
					return;
				// The signature without the noise a reader needs not see (and
				// without a constructor's member initializers).
				std::string signature = decl;
				if (const size_t close = Closing(signature, paren); close != std::string::npos)
				{
					const size_t colon = signature.find(':', close);
					if (colon != std::string::npos && Trim(std::string_view(signature).substr(close + 1, colon - close - 1)).find_first_not_of("constnoexcept& ") == std::string::npos
						&& (colon + 1 >= signature.size() || signature[colon + 1] != ':'))
						signature = Trim(std::string_view(signature).substr(0, colon));
				}
				for (const char* noise : { "inline ", "static ", "virtual ", "explicit " })
					for (size_t at = signature.find(noise); at != std::string::npos; at = signature.find(noise))
						if (at == 0 || !IsIdent(signature[at - 1]))
							signature.erase(at, std::string_view(noise).size());
						else
							break;
				for (const char* suffix : { " override", " final", " = default", " = 0" })
					if (signature.size() > std::string_view(suffix).size()
						&& signature.compare(signature.size() - std::string_view(suffix).size(), std::string_view(suffix).size(), suffix) == 0)
						signature.resize(signature.size() - std::string_view(suffix).size());
				const Scope& scope = m_Scopes.back();
				doc::Entry e;
				if (scope.K == Scope::Kind::Class)
				{
					e.Kind = "method";
					e.Name = scope.Name + "." + name;
				}
				else
				{
					e.Kind = "function";
					e.Name = Qualified(name);
				}
				e.Id = e.Kind + ":" + e.Name;
				e.Signature = templ + Trim(signature);
				Emit(std::move(e), doc, line);
			}

			// A ';'-ended declaration: a function, an alias, a field or a
			// constant (or several, `int a, b;`).
			void Declaration(std::string decl, const std::string& templ, std::vector<std::string> doc, int line, bool emit)
			{
				if (doc.empty())
				{
					std::vector<std::string> trailing = TrailingComment();
					doc = trailing;
				}
				else
					TrailingComment();
				decl = StripAttributes(decl);
				if (decl.empty())
					return;
				for (const char* skip : { "friend", "static_assert", "extern \"C\"" })
					if (StartsWithWord(decl, skip))
						return;
				if (StartsWithWord(decl, "using"))
				{
					std::string rest = Trim(std::string_view(decl).substr(5));
					if (StartsWithWord(rest, "namespace") || rest.find('=') == std::string::npos)
						return;
					const std::string name = Trim(std::string_view(rest).substr(0, rest.find('=')));
					if (!emit || name.empty())
						return;
					doc::Entry e;
					e.Name = m_Scopes.back().K == Scope::Kind::Class ? m_Scopes.back().Name + "::" + name : Qualified(name);
					e.Id = "type:" + e.Name;
					e.Kind = "type";
					e.Type = Trim(std::string_view(rest).substr(rest.find('=') + 1));
					e.Signature = templ + decl;
					e.Flags = { "Alias" };
					Emit(std::move(e), doc, line);
					return;
				}
				if (StartsWithWord(decl, "typedef"))
				{
					std::string name;
					if (LastIdent(decl, name) == std::string::npos || !emit)
						return;
					doc::Entry e;
					e.Name = Qualified(name);
					e.Id = "type:" + e.Name;
					e.Kind = "type";
					e.Signature = decl;
					e.Flags = { "Alias" };
					Emit(std::move(e), doc, line);
					return;
				}
				// A forward declaration.
				for (const char* key : { "class", "struct", "union", "enum" })
					if (StartsWithWord(decl, key) && TopLevel(decl, '(') == std::string::npos && decl.find('=') == std::string::npos)
						return;
				const size_t paren = TopLevel(decl, '(');
				const size_t eq = AssignEq(decl);
				if (paren != std::string::npos && (eq == std::string::npos || paren < eq))
				{
					// `void (*fn)(int)`: a function pointer, read as a field.
					if (decl.find("(*") != paren)
					{
						Function(decl, templ, doc, line, emit);
						return;
					}
				}
				if (!emit)
					return;
				// Fields and constants: each declarator of `T a = 1, b;`.
				std::string typePart;
				std::vector<std::pair<std::string, std::string>> names; // name, initializer
				std::string rest = decl;
				size_t comma;
				bool first = true;
				do
				{
					comma = TopLevel(rest, ',');
					std::string one = Trim(std::string_view(rest).substr(0, comma));
					rest = comma == std::string::npos ? std::string() : rest.substr(comma + 1);
					std::string init;
					if (const size_t e = AssignEq(one); e != std::string::npos)
					{
						init = Trim(std::string_view(one).substr(e + 1));
						one = Trim(std::string_view(one).substr(0, e));
					}
					else if (const size_t b = TopLevel(one, '{'); b != std::string::npos)
					{
						init = Trim(std::string_view(one).substr(b));
						one = Trim(std::string_view(one).substr(0, b));
					}
					// A function pointer (`void (*fn)(int)`): its name inside "(*...)".
					if (const size_t fp = one.find("(*"); fp != std::string::npos)
					{
						const size_t close = one.find(')', fp);
						const std::string fpName = Trim(std::string_view(one).substr(fp + 2, close == std::string::npos ? std::string::npos : close - fp - 2));
						if (first)
							typePart = Trim(std::string_view(one).substr(0, fp)) + " (*)" + (close == std::string::npos ? std::string() : one.substr(close + 1));
						first = false;
						names.push_back({ fpName, init });
						continue;
					}
					// An array's extent stays with the type.
					std::string extent;
					while (!one.empty() && one.back() == ']')
					{
						const size_t open = one.rfind('[');
						if (open == std::string::npos)
							break;
						extent = one.substr(open) + extent;
						one = Trim(std::string_view(one).substr(0, open));
					}
					std::string name;
					const size_t at = LastIdent(one, name);
					if (at == std::string::npos)
					{
						Warn(line, "cannot read the declaration: " + decl.substr(0, 80));
						return;
					}
					if (first)
						typePart = Trim(std::string_view(one).substr(0, at)) + extent;
					first = false;
					names.push_back({ name, init });
				} while (comma != std::string::npos);
				std::string type = typePart;
				bool isConst = false;
				for (const char* spec : { "static", "inline", "constexpr", "mutable", "thread_local", "extern", "constinit" })
					for (size_t at = type.find(spec); at != std::string::npos; at = type.find(spec, at))
					{
						const size_t end = at + std::string_view(spec).size();
						if ((at == 0 || !IsIdent(type[at - 1])) && (end >= type.size() || !IsIdent(type[end])))
						{
							isConst = isConst || std::string_view(spec) == "constexpr";
							type.erase(at, end - at);
						}
						else
							at = end;
					}
				type = Normalize(type);
				isConst = isConst || StartsWithWord(type, "const") || type.find(" const") != std::string::npos;
				if (type.empty())
				{
					Warn(line, "cannot read the declaration: " + decl.substr(0, 80));
					return;
				}
				const Scope& scope = m_Scopes.back();
				for (const auto& [name, init] : names)
				{
					doc::Entry e;
					if (scope.K == Scope::Kind::Class)
					{
						e.Kind = "member";
						e.Name = scope.Name + "." + name;
					}
					else if (isConst)
					{
						e.Kind = "constant";
						e.Name = Qualified(name);
					}
					else
						continue; // a mutable global is not API documentation shows
					e.Id = e.Kind + ":" + e.Name;
					e.Type = type;
					e.Default = Normalize(init);
					e.Signature = templ + decl;
					Emit(std::move(e), doc, line);
				}
			}
		};

	} // namespace

	Result Scan(std::string_view header, const Options& options)
	{
		Result result;
		Scanner scanner(header, options, result);
		scanner.Run();
		return result;
	}

} // namespace lantern::cpp
