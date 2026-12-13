#include "lantern/Markdown.h"

#include <algorithm>
#include <cctype>

namespace lantern::md {

	namespace {

		// A source line: its text (tabs expanded) and its 1-based number.
		struct SrcLine
		{
			std::string Text;
			int No = 0;
		};
		using Lines = std::vector<SrcLine>;

		bool IsBlank(std::string_view line)
		{
			return line.find_first_not_of(" \t\r") == std::string_view::npos;
		}

		int IndentOf(std::string_view line)
		{
			int n = 0;
			while (n < (int)line.size() && line[n] == ' ')
				n++;
			return n;
		}

		std::string Trim(std::string_view s)
		{
			const size_t a = s.find_first_not_of(" \t\r");
			if (a == std::string_view::npos)
				return {};
			const size_t b = s.find_last_not_of(" \t\r");
			return std::string(s.substr(a, b - a + 1));
		}

		// Removes up to `n` leading spaces.
		std::string Dedent(std::string_view line, int n)
		{
			int i = 0;
			while (i < n && i < (int)line.size() && line[i] == ' ')
				i++;
			return std::string(line.substr(i));
		}

		bool IsFence(std::string_view line, char& ch, int& length, std::string& info)
		{
			const int indent = IndentOf(line);
			if (indent > 3 || indent >= (int)line.size())
				return false;
			const char c = line[indent];
			if (c != '`' && c != '~')
				return false;
			int n = 0;
			while (indent + n < (int)line.size() && line[indent + n] == c)
				n++;
			if (n < 3)
				return false;
			ch = c;
			length = n;
			info = Trim(line.substr(indent + n));
			if (c == '`' && info.find('`') != std::string::npos)
				return false;
			if (const size_t space = info.find(' '); space != std::string::npos)
				info.resize(space);
			return true;
		}

		bool IsHeading(std::string_view line, int& level, std::string& text)
		{
			const int indent = IndentOf(line);
			if (indent > 3)
				return false;
			int n = 0;
			while (indent + n < (int)line.size() && line[indent + n] == '#')
				n++;
			if (n < 1 || n > 6)
				return false;
			if (indent + n < (int)line.size() && line[indent + n] != ' ' && line[indent + n] != '\t')
				return false;
			level = n;
			text = Trim(line.substr(indent + n));
			// An optional closing run of '#'.
			size_t end = text.size();
			while (end > 0 && text[end - 1] == '#')
				end--;
			if (end < text.size() && (end == 0 || text[end - 1] == ' '))
				text = Trim(std::string_view(text).substr(0, end));
			return true;
		}

		bool IsRule(std::string_view line)
		{
			if (IndentOf(line) > 3)
				return false;
			char ch = 0;
			int count = 0;
			for (char c : line)
			{
				if (c == ' ' || c == '\t' || c == '\r')
					continue;
				if (c != '-' && c != '*' && c != '_')
					return false;
				if (ch && c != ch)
					return false;
				ch = c;
				count++;
			}
			return count >= 3;
		}

		bool IsQuote(std::string_view line)
		{
			const int indent = IndentOf(line);
			return indent <= 3 && indent < (int)line.size() && line[indent] == '>';
		}

		struct ListMarker
		{
			bool Ordered = false;
			char Delimiter = '-'; // the bullet, or '.' / ')'
			int Start = 1;
			int Indent = 0;        // the marker's column
			int ContentIndent = 0; // the item's content column
		};

		bool IsListMarker(std::string_view line, ListMarker& out)
		{
			const int indent = IndentOf(line);
			if (indent > 3 || indent >= (int)line.size())
				return false;
			int at = indent;
			ListMarker m;
			m.Indent = indent;
			const char c = line[at];
			if (c == '-' || c == '*' || c == '+')
			{
				m.Delimiter = c;
				at++;
			}
			else if (std::isdigit((unsigned char)c))
			{
				int digits = 0, value = 0;
				while (at < (int)line.size() && std::isdigit((unsigned char)line[at]) && digits < 9)
				{
					value = value * 10 + (line[at] - '0');
					at++;
					digits++;
				}
				if (at >= (int)line.size() || (line[at] != '.' && line[at] != ')'))
					return false;
				m.Ordered = true;
				m.Delimiter = line[at];
				m.Start = value;
				at++;
			}
			else
				return false;
			if (at < (int)line.size() && line[at] != ' ' && line[at] != '\t')
				return false;
			int spaces = 0;
			while (at + spaces < (int)line.size() && line[at + spaces] == ' ')
				spaces++;
			if (at + spaces >= (int)line.size())
				spaces = 1; // an empty item
			else if (spaces > 4)
				spaces = 1; // indented code inside an item reads as one space
			m.ContentIndent = at + std::max(1, spaces);
			out = m;
			return true;
		}

		bool SameList(const ListMarker& a, const ListMarker& b)
		{
			return a.Ordered == b.Ordered && a.Delimiter == b.Delimiter;
		}

		std::vector<std::string> SplitRow(std::string_view line)
		{
			std::string row = Trim(line);
			if (!row.empty() && row.front() == '|')
				row.erase(row.begin());
			if (!row.empty() && row.back() == '|' && (row.size() < 2 || row[row.size() - 2] != '\\'))
				row.pop_back();
			std::vector<std::string> cells;
			std::string cell;
			bool inCode = false;
			bool inDocLink = false; // a [[id|label]] keeps its bar
			for (size_t i = 0; i < row.size(); i++)
			{
				const char c = row[i];
				if (c == '\\' && i + 1 < row.size() && row[i + 1] == '|')
				{
					// Inside a doc link the escape stays: the link reads it.
					if (inDocLink)
						cell += '\\';
					cell += '|';
					i++;
					continue;
				}
				if (c == '\\' && i + 1 < row.size() && std::ispunct((unsigned char)row[i + 1]))
				{
					// Any other escape is the cell's to read: an escaped '`'
					// opens no code span and '[' no doc link.
					cell += c;
					cell += row[i + 1];
					i++;
					continue;
				}
				if (c == '`')
					inCode = !inCode;
				if (!inCode && c == '[' && i + 1 < row.size() && row[i + 1] == '[')
					inDocLink = true;
				else if (inDocLink && c == ']' && i + 1 < row.size() && row[i + 1] == ']')
					inDocLink = false;
				if (c == '|' && !inCode && !inDocLink)
				{
					cells.push_back(Trim(cell));
					cell.clear();
					continue;
				}
				cell += c;
			}
			cells.push_back(Trim(cell));
			return cells;
		}

		bool IsTableDelimiter(std::string_view line, std::vector<Align>& aligns)
		{
			if (line.find('-') == std::string_view::npos)
				return false;
			aligns.clear();
			for (const std::string& cell : SplitRow(line))
			{
				if (cell.empty())
					return false;
				const bool left = cell.front() == ':';
				const bool right = cell.back() == ':';
				const std::string dashes = cell.substr(left ? 1 : 0, cell.size() - (left ? 1 : 0) - (right && cell.size() > 1 ? 1 : 0));
				if (dashes.empty() || dashes.find_first_not_of('-') != std::string::npos)
					return false;
				aligns.push_back(left && right ? Align::Centre : right ? Align::Right : left ? Align::Left : Align::Default);
			}
			return !aligns.empty();
		}

		// A header row with a '|' over an alignment row: the two cell counts
		// (a table only when they agree).
		bool TableShape(const Lines& lines, size_t i, size_t& header, size_t& delimiter)
		{
			std::vector<Align> aligns;
			if (lines[i].Text.find('|') == std::string::npos || i + 1 >= lines.size() || !IsTableDelimiter(lines[i + 1].Text, aligns))
				return false;
			header = SplitRow(lines[i].Text).size();
			delimiter = aligns.size();
			return true;
		}

		bool IsTableStart(const Lines& lines, size_t i)
		{
			size_t header = 0, delimiter = 0;
			return TableShape(lines, i, header, delimiter) && header == delimiter;
		}

		// Whether lines[i] ends a paragraph that it would otherwise continue.
		// An ordered list interrupts one only when it starts at 1, and an
		// empty item never does (so a wrapped line starting "2024." stays
		// text).
		bool StartsBlock(const Lines& lines, size_t i)
		{
			char ch;
			int length, level;
			std::string info, text;
			ListMarker marker;
			const std::string& line = lines[i].Text;
			return IsFence(line, ch, length, info) || IsHeading(line, level, text) || IsRule(line) || IsQuote(line)
				|| (IsListMarker(line, marker) && (!marker.Ordered || marker.Start == 1)
					&& !IsBlank(std::string_view(line).substr(marker.ContentIndent < (int)line.size() ? marker.ContentIndent : line.size())))
				|| IsTableStart(lines, i);
		}

		struct Parser
		{
			std::vector<Diagnostic>& Diagnostics;

			void Note(int line, std::string message) { Diagnostics.push_back({ line, std::move(message) }); }

			// A row with a '|' over an alignment row whose cell counts differ:
			// GitHub reads it as text, which is never what was meant.
			void CheckTableShape(const Lines& lines, size_t i)
			{
				size_t header = 0, delimiter = 0;
				if (TableShape(lines, i, header, delimiter) && header != delimiter && lines[i + 1].Text.find('|') != std::string::npos)
					Note(lines[i].No, "a table's header row has " + std::to_string(header) + " cells but its alignment row has "
							+ std::to_string(delimiter) + "; it reads as text");
			}

			// A list starting at lines[i]; advances i past it.
			Block ParseList(const Lines& lines, size_t& i, const ListMarker& first)
			{
				Block list;
				list.Kind = BlockKind::List;
				list.Line = lines[i].No;
				list.Ordered = first.Ordered;
				list.Start = first.Start;
				ListMarker marker = first;
				while (i < lines.size())
				{
					Lines body;
					const SrcLine& head = lines[i];
					body.push_back({ marker.ContentIndent < (int)head.Text.size() ? head.Text.substr(marker.ContentIndent) : std::string(), head.No });
					const int itemLine = head.No;
					i++;
					bool sawBlank = false;
					while (i < lines.size())
					{
						const SrcLine& line = lines[i];
						if (IsBlank(line.Text))
						{
							sawBlank = true;
							body.push_back({ std::string(), line.No });
							i++;
							continue;
						}
						if (IndentOf(line.Text) >= marker.ContentIndent)
						{
							if (sawBlank)
								list.Tight = false;
							sawBlank = false;
							body.push_back({ Dedent(line.Text, marker.ContentIndent), line.No });
							i++;
							continue;
						}
						ListMarker next;
						if (IsListMarker(line.Text, next))
							break; // the next item, or another list
						if (!sawBlank && !StartsBlock(lines, i))
						{
							body.push_back({ Trim(line.Text), line.No }); // a lazy paragraph continuation
							i++;
							continue;
						}
						break;
					}
					// Trailing blank lines belong to the gap, not the item.
					while (!body.empty() && IsBlank(body.back().Text))
						body.pop_back();
					Block item;
					item.Kind = BlockKind::ListItem;
					item.Line = itemLine;
					ParseBlocks(body, item.Children);
					list.Children.push_back(std::move(item));

					if (i >= lines.size())
						break;
					ListMarker next;
					if (!IsListMarker(lines[i].Text, next) || !SameList(next, marker))
						break;
					if (i > 0 && IsBlank(lines[i - 1].Text))
						list.Tight = false;
					marker = next;
				}
				return list;
			}

			void ParseBlocks(const Lines& lines, std::vector<Block>& out)
			{
				size_t i = 0;
				while (i < lines.size())
				{
					const std::string& line = lines[i].Text;
					const int lineNo = lines[i].No;
					if (IsBlank(line))
					{
						i++;
						continue;
					}
					char fenceChar;
					int fenceLength, level;
					std::string info, text;
					if (IsFence(line, fenceChar, fenceLength, info))
					{
						const int indent = IndentOf(line);
						Block code;
						code.Kind = BlockKind::Code;
						code.Line = lineNo;
						code.Info = info;
						i++;
						bool closed = false;
						while (i < lines.size())
						{
							const std::string& l = lines[i].Text;
							const std::string t = Trim(l);
							if (IndentOf(l) <= 3 && t.size() >= (size_t)fenceLength && t.find_first_not_of(fenceChar) == std::string::npos)
							{
								i++;
								closed = true;
								break;
							}
							code.Text += Dedent(l, indent);
							code.Text += '\n';
							i++;
						}
						if (!closed)
							Note(lineNo, "a code fence that is never closed runs to the end of the text");
						if (!code.Text.empty())
							code.Text.pop_back();
						out.push_back(std::move(code));
						continue;
					}
					if (IsHeading(line, level, text))
					{
						Block heading;
						heading.Kind = BlockKind::Heading;
						heading.Line = lineNo;
						heading.Level = level;
						heading.Text = text;
						heading.Inlines = ParseInlines(text);
						out.push_back(std::move(heading));
						i++;
						continue;
					}
					if (IsRule(line))
					{
						Block rule;
						rule.Kind = BlockKind::Rule;
						rule.Line = lineNo;
						out.push_back(rule);
						i++;
						continue;
					}
					if (IsQuote(line))
					{
						Lines inner;
						while (i < lines.size())
						{
							if (IsQuote(lines[i].Text))
							{
								std::string l = lines[i].Text.substr(IndentOf(lines[i].Text) + 1);
								if (!l.empty() && l[0] == ' ')
									l.erase(l.begin());
								inner.push_back({ std::move(l), lines[i].No });
								i++;
								continue;
							}
							// A lazy continuation: a line without '>' that
							// carries on the quote's paragraph.
							if (!IsBlank(lines[i].Text) && !inner.empty() && !IsBlank(inner.back().Text) && !StartsBlock(lines, i))
							{
								char ch;
								int len;
								std::string fenceInfo;
								bool inFence = false;
								for (const SrcLine& q : inner)
									if (IsFence(q.Text, ch, len, fenceInfo))
										inFence = !inFence;
								if (!inFence)
								{
									inner.push_back({ Trim(lines[i].Text), lines[i].No });
									i++;
									continue;
								}
							}
							break;
						}
						Block quote;
						quote.Kind = BlockKind::Quote;
						quote.Line = lineNo;
						if (!inner.empty())
						{
							const std::string first = Trim(inner.front().Text);
							const size_t close = first.find(']');
							// `[!KIND]`, then nothing, `-`, `+` or a space and a title.
							const char after = close != std::string::npos && close + 1 < first.size() ? first[close + 1] : '\0';
							if (first.rfind("[!", 0) == 0 && close != std::string::npos && close > 2
								&& (after == '\0' || after == '-' || after == '+' || after == ' ' || after == '\t'))
							{
								std::string kind;
								for (size_t c = 2; c < close; c++)
									kind += (char)std::tolower((unsigned char)first[c]);
								// After the marker: `-` folded, `+` folding and open, then a title.
								std::string rest = first.substr(close + 1);
								int fold = 0;
								if (!rest.empty() && (rest[0] == '-' || rest[0] == '+'))
								{
									fold = rest[0] == '-' ? 2 : 1;
									rest = rest.substr(1);
								}
								rest = Trim(rest);
								const auto kinds = CalloutKinds();
								if (std::find(kinds.begin(), kinds.end(), kind) != kinds.end())
								{
									quote.Info = kind;
									quote.Text = rest;
									quote.Level = fold;
									inner.erase(inner.begin());
								}
								else
									Note(inner.front().No, "an unknown callout kind " + first.substr(0, close + 1)
											+ " (NOTE, TIP, IMPORTANT, WARNING or CAUTION); it reads as a plain quote");
							}
						}
						ParseBlocks(inner, quote.Children);
						out.push_back(std::move(quote));
						continue;
					}
					ListMarker marker;
					if (IsListMarker(line, marker))
					{
						out.push_back(ParseList(lines, i, marker));
						continue;
					}
					if (IsTableStart(lines, i))
					{
						Block table;
						table.Kind = BlockKind::Table;
						table.Line = lineNo;
						IsTableDelimiter(lines[i + 1].Text, table.Aligns);
						auto addRow = [&](const std::string& l) {
							std::vector<std::vector<Inline>> row;
							for (const std::string& cell : SplitRow(l))
								row.push_back(ParseInlines(cell));
							// A body row has the header's cells: missing ones
							// are empty, extra ones are dropped (GitHub's rule).
							row.resize(table.Aligns.size());
							table.Rows.push_back(std::move(row));
						};
						addRow(line);
						i += 2;
						while (i < lines.size() && !IsBlank(lines[i].Text) && lines[i].Text.find('|') != std::string::npos)
							addRow(lines[i++].Text);
						out.push_back(std::move(table));
						continue;
					}
					// A paragraph: until a blank line or another block's start.
					CheckTableShape(lines, i);
					std::string paragraph = Trim(line);
					i++;
					while (i < lines.size() && !IsBlank(lines[i].Text) && !StartsBlock(lines, i))
					{
						CheckTableShape(lines, i);
						paragraph += '\n';
						paragraph += Trim(lines[i].Text);
						i++;
					}
					Block p;
					p.Kind = BlockKind::Paragraph;
					p.Line = lineNo;
					p.Text = paragraph;
					p.Inlines = ParseInlines(paragraph);
					out.push_back(std::move(p));
				}
			}
		};

		void WalkHeadings(std::vector<Block>& blocks, SlugSet& slugs)
		{
			for (Block& b : blocks)
			{
				if (b.Kind == BlockKind::Heading)
					b.Anchor = slugs.Next(PlainText(b.Inlines));
				WalkHeadings(b.Children, slugs);
			}
		}

		// ---- inlines ----------------------------------------------------

		bool IsPunct(char c)
		{
			return std::ispunct((unsigned char)c) != 0;
		}

		void PushText(std::vector<Inline>& out, std::string_view text)
		{
			if (text.empty())
				return;
			if (!out.empty() && out.back().Kind == InlineKind::Text)
			{
				out.back().Text += text;
				return;
			}
			Inline run;
			run.Text = std::string(text);
			out.push_back(std::move(run));
		}

		// The end of a code span opening at `at` (a run of n backticks), or npos.
		size_t CodeSpanEnd(std::string_view s, size_t at, size_t& runLength)
		{
			size_t n = 0;
			while (at + n < s.size() && s[at + n] == '`')
				n++;
			runLength = n;
			for (size_t i = at + n; i < s.size();)
			{
				if (s[i] != '`')
				{
					i++;
					continue;
				}
				size_t m = 0;
				while (i + m < s.size() && s[i + m] == '`')
					m++;
				if (m == n)
					return i;
				i += m;
			}
			return std::string_view::npos;
		}

		// The ']' closing the '[' at `open` (nested brackets and code spans skipped).
		size_t BracketEnd(std::string_view s, size_t open)
		{
			int depth = 0;
			for (size_t i = open; i < s.size(); i++)
			{
				const char c = s[i];
				if (c == '\\')
				{
					i++;
					continue;
				}
				if (c == '`')
				{
					size_t run;
					const size_t end = CodeSpanEnd(s, i, run);
					if (end != std::string_view::npos)
					{
						i = end + run - 1;
						continue;
					}
				}
				if (c == '[')
					depth++;
				else if (c == ']' && --depth == 0)
					return i;
			}
			return std::string_view::npos;
		}

		// `(target)` or `(target "title")` right after a ']' at `close`: the
		// target (backslash escapes removed) and the ')' index. Parentheses
		// inside a target nest (`(https://en.wikipedia.org/wiki/Foo_(bar))`);
		// `<...>` holds a target with spaces.
		bool ParenTarget(std::string_view s, size_t close, std::string& target, size_t& end)
		{
			if (close + 1 >= s.size() || s[close + 1] != '(')
				return false;
			size_t j = close + 2;
			auto skipSpace = [&] {
				while (j < s.size() && (s[j] == ' ' || s[j] == '\t' || s[j] == '\n'))
					j++;
			};
			skipSpace();
			std::string_view raw;
			if (j < s.size() && s[j] == '<')
			{
				const size_t gt = s.find_first_of(">\n", j + 1);
				if (gt == std::string_view::npos || s[gt] != '>')
					return false;
				raw = s.substr(j + 1, gt - j - 1);
				j = gt + 1;
			}
			else
			{
				const size_t from = j;
				int depth = 0;
				while (j < s.size())
				{
					const char c = s[j];
					if (c == '\\' && j + 1 < s.size())
					{
						j += 2;
						continue;
					}
					if (c == '(')
						depth++;
					else if (c == ')')
					{
						if (depth == 0)
							break;
						depth--;
					}
					else if (c == ' ' || c == '\t' || c == '\n')
						break;
					j++;
				}
				if (depth != 0)
					return false;
				raw = s.substr(from, j - from);
			}
			skipSpace();
			// A title after the url is dropped.
			if (j < s.size() && (s[j] == '"' || s[j] == '\'' || s[j] == '('))
			{
				const char closeQuote = s[j] == '(' ? ')' : s[j];
				size_t k = j + 1;
				while (k < s.size() && s[k] != closeQuote)
					k += s[k] == '\\' ? 2 : 1;
				if (k >= s.size())
					return false;
				j = k + 1;
				skipSpace();
			}
			if (j >= s.size() || s[j] != ')')
				return false;
			target.clear();
			for (size_t k = 0; k < raw.size(); k++)
			{
				if (raw[k] == '\\' && k + 1 < raw.size() && std::ispunct((unsigned char)raw[k + 1]))
					k++;
				target += raw[k];
			}
			end = j;
			return true;
		}

		// The next delimiter run of `ch` at or after `from` that can close
		// (not after whitespace, not an intraword '_', not inside a code
		// span): its index and length, or npos.
		size_t NextCloser(std::string_view s, size_t from, char ch, size_t& run)
		{
			for (size_t i = from; i < s.size(); i++)
			{
				const char c = s[i];
				if (c == '\\')
				{
					i++;
					continue;
				}
				if (c == '`')
				{
					size_t r;
					const size_t end = CodeSpanEnd(s, i, r);
					if (end != std::string_view::npos)
						i = end + r - 1;
					else
						i += r - 1;
					continue;
				}
				if (c != ch)
					continue;
				run = 0;
				while (i + run < s.size() && s[i + run] == ch)
					run++;
				if (i == from || std::isspace((unsigned char)s[i - 1])
					|| (ch == '_' && i + run < s.size() && std::isalnum((unsigned char)s[i + run])))
				{
					i += run - 1;
					continue;
				}
				return i;
			}
			return std::string_view::npos;
		}

		void AppendUtf8(std::string& out, uint32_t cp);

		// A known entity reference at s[at] ('&'): its text, and its length.
		bool Entity(std::string_view s, size_t at, std::string& text, size_t& length)
		{
			const size_t semi = s.find(';', at + 1);
			if (semi == std::string_view::npos || semi - at > 33 || semi == at + 1)
				return false;
			const std::string_view name = s.substr(at + 1, semi - at - 1);
			uint32_t cp = 0;
			if (name[0] == '#')
			{
				const bool hex = name.size() > 1 && (name[1] == 'x' || name[1] == 'X');
				const std::string_view digits = name.substr(hex ? 2 : 1);
				if (digits.empty() || digits.size() > (hex ? 6u : 7u))
					return false;
				for (char c : digits)
				{
					if (!(hex ? std::isxdigit((unsigned char)c) : std::isdigit((unsigned char)c)))
						return false;
					cp = cp * (hex ? 16 : 10) + (uint32_t)(std::isdigit((unsigned char)c) ? c - '0' : (std::tolower((unsigned char)c) - 'a' + 10));
				}
				if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
					cp = 0xFFFD;
			}
			else
			{
				static constexpr std::pair<std::string_view, uint32_t> kNames[] = {
					{ "amp", '&' }, { "lt", '<' }, { "gt", '>' }, { "quot", '"' }, { "apos", '\'' }, { "nbsp", 0xA0 },
					{ "copy", 0xA9 }, { "reg", 0xAE }, { "trade", 0x2122 }, { "mdash", 0x2014 }, { "ndash", 0x2013 },
					{ "hellip", 0x2026 }, { "laquo", 0xAB }, { "raquo", 0xBB }, { "ldquo", 0x201C }, { "rdquo", 0x201D },
					{ "lsquo", 0x2018 }, { "rsquo", 0x2019 }, { "times", 0xD7 }, { "divide", 0xF7 }, { "plusmn", 0xB1 },
					{ "deg", 0xB0 }, { "middot", 0xB7 }, { "bull", 0x2022 }, { "larr", 0x2190 }, { "uarr", 0x2191 },
					{ "rarr", 0x2192 }, { "darr", 0x2193 }, { "harr", 0x2194 }, { "le", 0x2264 }, { "ge", 0x2265 },
					{ "ne", 0x2260 }, { "asymp", 0x2248 }, { "infin", 0x221E }, { "sect", 0xA7 }, { "para", 0xB6 },
					{ "euro", 0x20AC }, { "pound", 0xA3 }, { "yen", 0xA5 }, { "cent", 0xA2 }, { "micro", 0xB5 },
					{ "shy", 0xAD }, { "zwj", 0x200D }, { "zwnj", 0x200C }, { "ensp", 0x2002 }, { "emsp", 0x2003 },
					{ "thinsp", 0x2009 }, { "check", 0x2713 }, { "minus", 0x2212 },
				};
				for (const auto& [n, c] : kNames)
					if (n == name)
						cp = c;
				if (cp == 0)
					return false;
			}
			text.clear();
			AppendUtf8(text, cp);
			length = semi - at + 1;
			return true;
		}

		// `<scheme:...>` at s[at] for a scheme a reader can follow (http,
		// https, mailto, ftp): the url and the '>' index.
		bool Autolink(std::string_view s, size_t at, std::string& url, size_t& end)
		{
			const size_t gt = s.find('>', at + 1);
			if (gt == std::string_view::npos)
				return false;
			const std::string_view body = s.substr(at + 1, gt - at - 1);
			if (body.find_first_of(" \t\n<") != std::string_view::npos)
				return false;
			bool scheme = false;
			for (std::string_view prefix : { "http://", "https://", "mailto:", "ftp://" })
				scheme |= body.size() > prefix.size() && body.substr(0, prefix.size()) == prefix;
			if (!scheme)
				return false;
			url = std::string(body);
			end = gt;
			return true;
		}

		// The closing delimiter run for an emphasis opener of `n` × `ch` at
		// `from`: not preceded by whitespace, not inside a code span.
		size_t EmphasisEnd(std::string_view s, size_t from, char ch, size_t n)
		{
			for (size_t i = from; i + n <= s.size(); i++)
			{
				const char c = s[i];
				if (c == '\\')
				{
					i++;
					continue;
				}
				if (c == '`')
				{
					size_t run;
					const size_t end = CodeSpanEnd(s, i, run);
					if (end != std::string_view::npos)
						i = end + run - 1;
					continue;
				}
				if (c != ch || i == from)
					continue;
				size_t run = 0;
				while (i + run < s.size() && s[i + run] == ch)
					run++;
				if (std::isspace((unsigned char)s[i - 1]))
				{
					// No closer, but maybe a strong run opening inside the
					// emphasis: its own closer is no closer of this one.
					if (n == 1 && run == 2 && i + 2 < s.size() && !std::isspace((unsigned char)s[i + 2]))
					{
						const size_t inner = EmphasisEnd(s, i + 2, ch, 2);
						if (inner != std::string_view::npos)
						{
							i = inner + 1;
							continue;
						}
					}
					i += run - 1;
					continue;
				}
				if (ch == '_' && i + run < s.size() && std::isalnum((unsigned char)s[i + run]))
				{
					i += run - 1;
					continue; // intraword underscores never close
				}
				if (run == n || (n == 1 && run >= 3) || (n == 2 && run >= 3))
					return i;
				if (n == 1 && run == 2)
				{
					// A strong run inside emphasis: skip past its close.
					const size_t inner = EmphasisEnd(s, i + 2, ch, 2);
					if (inner != std::string_view::npos)
					{
						i = inner + 1;
						continue;
					}
				}
				i += run - 1;
			}
			return std::string_view::npos;
		}

		void ParseInto(std::string_view s, std::vector<Inline>& out)
		{
			size_t textStart = 0;
			auto flush = [&](size_t upTo) {
				if (upTo > textStart)
					PushText(out, s.substr(textStart, upTo - textStart));
			};
			for (size_t i = 0; i < s.size();)
			{
				const char c = s[i];
				if (c == '\\' && i + 1 < s.size() && IsPunct(s[i + 1]))
				{
					flush(i);
					PushText(out, s.substr(i + 1, 1));
					i += 2;
					textStart = i;
					continue;
				}
				if (c == '\n')
				{
					flush(i);
					PushText(out, " ");
					i++;
					textStart = i;
					continue;
				}
				if (c == '&')
				{
					std::string text;
					size_t length = 0;
					if (Entity(s, i, text, length))
					{
						flush(i);
						PushText(out, text);
						i += length;
						textStart = i;
						continue;
					}
				}
				if (c == '<')
				{
					std::string url;
					size_t end = 0;
					if (Autolink(s, i, url, end))
					{
						flush(i);
						Inline link;
						link.Kind = InlineKind::Link;
						link.Target = url;
						Inline label;
						label.Text = url.rfind("mailto:", 0) == 0 ? url.substr(7) : url;
						link.Children.push_back(std::move(label));
						out.push_back(std::move(link));
						i = end + 1;
						textStart = i;
						continue;
					}
				}
				if (c == '`')
				{
					size_t run;
					const size_t end = CodeSpanEnd(s, i, run);
					if (end == std::string_view::npos)
					{
						i += run;
						continue;
					}
					flush(i);
					std::string code(s.substr(i + run, end - i - run));
					std::replace(code.begin(), code.end(), '\n', ' ');
					if (code.size() >= 2 && code.front() == ' ' && code.back() == ' ' && code.find_first_not_of(' ') != std::string::npos)
						code = code.substr(1, code.size() - 2);
					Inline span;
					span.Kind = InlineKind::Code;
					span.Text = std::move(code);
					out.push_back(std::move(span));
					i = end + run;
					textStart = i;
					continue;
				}
				if (c == '[' && i + 1 < s.size() && s[i + 1] == '[')
				{
					const size_t close = s.find("]]", i + 2);
					if (close != std::string_view::npos && s.substr(i + 2, close - i - 2).find('\n') == std::string_view::npos)
					{
						flush(i);
						const std::string body = Trim(s.substr(i + 2, close - i - 2));
						Inline link;
						link.Kind = InlineKind::DocLink;
						// The first '|' not escaped ends the id (`\|` is a '|'
						// of the id or the label: `operator\|`).
						size_t bar = std::string::npos;
						for (size_t k = 0; k < body.size(); k++)
						{
							if (body[k] == '\\' && k + 1 < body.size() && body[k + 1] == '|')
								k++;
							else if (body[k] == '|')
							{
								bar = k;
								break;
							}
						}
						auto unescape = [](std::string_view t) {
							std::string out;
							for (size_t k = 0; k < t.size(); k++)
							{
								if (t[k] == '\\' && k + 1 < t.size() && t[k + 1] == '|')
									k++;
								out += t[k];
							}
							return Trim(out);
						};
						link.Target = unescape(std::string_view(body).substr(0, bar));
						if (bar != std::string::npos)
							link.Text = unescape(std::string_view(body).substr(bar + 1));
						out.push_back(std::move(link));
						i = close + 2;
						textStart = i;
						continue;
					}
				}
				if ((c == '[') || (c == '!' && i + 1 < s.size() && s[i + 1] == '['))
				{
					const bool image = c == '!';
					const size_t open = image ? i + 1 : i;
					const size_t close = BracketEnd(s, open);
					std::string target;
					size_t end = 0;
					if (close != std::string_view::npos && ParenTarget(s, close, target, end))
					{
						flush(i);
						Inline link;
						link.Kind = image ? InlineKind::Image : InlineKind::Link;
						link.Target = std::move(target);
						const std::string_view label = s.substr(open + 1, close - open - 1);
						if (image)
							link.Text = PlainText(ParseInlines(label));
						else
							ParseInto(label, link.Children);
						out.push_back(std::move(link));
						i = end + 1;
						textStart = i;
						continue;
					}
				}
				if (c == '*' || c == '_')
				{
					size_t run = 0;
					while (i + run < s.size() && s[i + run] == c)
						run++;
					const bool opens = i + run < s.size() && !std::isspace((unsigned char)s[i + run])
						&& (c == '*' || i == 0 || !std::isalnum((unsigned char)s[i - 1]));
					if (opens && run >= 3)
					{
						// Three or more: the first closer decides the nesting.
						// `***a***` is emphasis around strong, `***a** b*`
						// strong closes first inside emphasis, `***a* b**`
						// emphasis closes first inside strong.
						size_t closeRun = 0;
						const size_t close = NextCloser(s, i + 3, c, closeRun);
						if (close != std::string_view::npos)
						{
							Inline span;
							size_t inner = 0, outerEnd = std::string_view::npos, outerLength = 0;
							if (closeRun >= 3)
							{
								Inline strong;
								strong.Kind = InlineKind::Strong;
								ParseInto(s.substr(i + 3, close - i - 3), strong.Children);
								span.Kind = InlineKind::Emphasis;
								span.Children.push_back(std::move(strong));
								flush(i);
								out.push_back(std::move(span));
								i = close + 3;
								textStart = i;
								continue;
							}
							size_t r = 0;
							if (closeRun == 2)
							{
								span.Kind = InlineKind::Emphasis;
								inner = 1;
								outerLength = 1;
								for (size_t from = close + 2; (outerEnd = NextCloser(s, from, c, r)) != std::string_view::npos; from = outerEnd + r)
									if (r == 1 || r >= 3)
										break;
							}
							else
							{
								span.Kind = InlineKind::Strong;
								inner = 2;
								outerLength = 2;
								for (size_t from = close + 1; (outerEnd = NextCloser(s, from, c, r)) != std::string_view::npos; from = outerEnd + r)
									if (r >= 2)
										break;
							}
							if (outerEnd != std::string_view::npos)
							{
								flush(i);
								ParseInto(s.substr(i + inner, outerEnd - i - inner), span.Children);
								out.push_back(std::move(span));
								i = outerEnd + outerLength;
								textStart = i;
								continue;
							}
						}
					}
					if (opens)
					{
						const size_t n = run >= 2 ? 2 : 1;
						const size_t end = EmphasisEnd(s, i + n, c, n);
						if (end != std::string_view::npos)
						{
							flush(i);
							// A run of three opens strong-in-emphasis: the
							// extra delimiter stays literal inside.
							Inline span;
							span.Kind = n == 2 ? InlineKind::Strong : InlineKind::Emphasis;
							ParseInto(s.substr(i + n, end - i - n), span.Children);
							out.push_back(std::move(span));
							i = end + n;
							textStart = i;
							continue;
						}
					}
					i += run;
					continue;
				}
				i++;
			}
			flush(s.size());
		}

	} // namespace

	std::vector<Inline> ParseInlines(std::string_view text)
	{
		std::vector<Inline> out;
		ParseInto(text, out);
		return out;
	}

	Document Parse(std::string_view markdown)
	{
		Lines lines;
		size_t at = 0;
		int no = 0;
		while (at <= markdown.size())
		{
			const size_t nl = markdown.find('\n', at);
			std::string line(markdown.substr(at, nl == std::string_view::npos ? std::string_view::npos : nl - at));
			if (!line.empty() && line.back() == '\r')
				line.pop_back();
			// Tabs as four spaces (the indentation rules count columns).
			std::string expanded;
			for (char c : line)
				if (c == '\t')
					expanded.append(4 - expanded.size() % 4, ' ');
				else
					expanded += c;
			lines.push_back({ std::move(expanded), ++no });
			if (nl == std::string_view::npos)
				break;
			at = nl + 1;
		}
		Document doc;
		Parser parser{ doc.Diagnostics };
		parser.ParseBlocks(lines, doc.Blocks);
		SlugSet slugs;
		WalkHeadings(doc.Blocks, slugs);
		return doc;
	}

	std::span<const std::string_view> CalloutKinds()
	{
		static constexpr std::string_view kKinds[] = { "note", "tip", "important", "warning", "caution" };
		return kKinds;
	}

	std::string PlainText(const std::vector<Inline>& inlines)
	{
		std::string out;
		for (const Inline& in : inlines)
		{
			switch (in.Kind)
			{
				case InlineKind::Emphasis:
				case InlineKind::Strong:
				case InlineKind::Link: out += PlainText(in.Children); break;
				case InlineKind::DocLink: out += in.Text.empty() ? in.Target : in.Text; break;
				default: out += in.Text; break;
			}
		}
		return out;
	}

	namespace {

		// One UTF-8 sequence at s[i]: its code point and length (an invalid
		// byte reads as U+FFFD, one byte long).
		uint32_t DecodeUtf8(std::string_view s, size_t i, size_t& length)
		{
			const unsigned char b = (unsigned char)s[i];
			int n = b < 0x80 ? 1 : (b >> 5) == 6 ? 2 : (b >> 4) == 14 ? 3 : (b >> 3) == 30 ? 4 : 0;
			if (n == 0 || i + n > s.size())
			{
				length = 1;
				return 0xFFFD;
			}
			uint32_t cp = n == 1 ? b : n == 2 ? (b & 0x1F) : n == 3 ? (b & 0x0F) : (b & 0x07);
			for (int k = 1; k < n; k++)
			{
				const unsigned char c = (unsigned char)s[i + k];
				if ((c >> 6) != 2)
				{
					length = 1;
					return 0xFFFD;
				}
				cp = (cp << 6) | (c & 0x3F);
			}
			length = (size_t)n;
			return cp;
		}

		void AppendUtf8(std::string& out, uint32_t cp)
		{
			if (cp < 0x80)
				out += (char)cp;
			else if (cp < 0x800)
			{
				out += (char)(0xC0 | (cp >> 6));
				out += (char)(0x80 | (cp & 0x3F));
			}
			else if (cp < 0x10000)
			{
				out += (char)(0xE0 | (cp >> 12));
				out += (char)(0x80 | ((cp >> 6) & 0x3F));
				out += (char)(0x80 | (cp & 0x3F));
			}
			else
			{
				out += (char)(0xF0 | (cp >> 18));
				out += (char)(0x80 | ((cp >> 12) & 0x3F));
				out += (char)(0x80 | ((cp >> 6) & 0x3F));
				out += (char)(0x80 | (cp & 0x3F));
			}
		}

		// Punctuation and spacing outside ASCII (a separator in a slug).
		bool IsWideSeparator(uint32_t cp)
		{
			return (cp >= 0x80 && cp <= 0xBF) || cp == 0xD7 || cp == 0xF7 || (cp >= 0x2000 && cp <= 0x2BFF)
				|| (cp >= 0x3000 && cp <= 0x303F) || (cp >= 0xFE30 && cp <= 0xFE4F) || (cp >= 0xFF00 && cp <= 0xFF0F) || cp == 0xFFFD;
		}

		// Lower case for the Latin-1, Latin Extended-A, Greek and Cyrillic
		// capitals; every other code point as it is.
		uint32_t LowerCase(uint32_t cp)
		{
			if ((cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) || (cp >= 0x391 && cp <= 0x3A9 && cp != 0x3A2) || (cp >= 0x410 && cp <= 0x42F))
				return cp + 0x20;
			if (cp >= 0x400 && cp <= 0x40F)
				return cp + 0x50;
			if (cp == 0x178)
				return 0xFF;
			if ((cp >= 0x100 && cp <= 0x137) || (cp >= 0x14A && cp <= 0x177))
				return cp | 1;
			if (((cp >= 0x139 && cp <= 0x148) || (cp >= 0x179 && cp <= 0x17E)) && (cp & 1))
				return cp + 1;
			return cp;
		}

		void VisitBlock(const Block& b, const std::function<void(const Inline&, const Block&)>& visit);

		void VisitInlines(const std::vector<Inline>& inlines, const Block& b, const std::function<void(const Inline&, const Block&)>& visit)
		{
			for (const Inline& in : inlines)
			{
				visit(in, b);
				VisitInlines(in.Children, b, visit);
			}
		}

		void VisitBlock(const Block& b, const std::function<void(const Inline&, const Block&)>& visit)
		{
			VisitInlines(b.Inlines, b, visit);
			for (const auto& row : b.Rows)
				for (const auto& cell : row)
					VisitInlines(cell, b, visit);
			for (const Block& child : b.Children)
				VisitBlock(child, visit);
		}

		void CollectHeadings(const std::vector<Block>& blocks, std::vector<Heading>& out)
		{
			for (const Block& b : blocks)
			{
				if (b.Kind == BlockKind::Heading)
					out.push_back({ b.Level, b.Line, PlainText(b.Inlines), b.Anchor });
				CollectHeadings(b.Children, out);
			}
		}

	} // namespace

	std::string Slug(std::string_view text)
	{
		std::string out;
		bool dash = false;
		for (size_t i = 0; i < text.size();)
		{
			size_t length = 1;
			const uint32_t cp = DecodeUtf8(text, i, length);
			i += length;
			const bool word = cp < 0x80 ? std::isalnum((int)cp) != 0 : !IsWideSeparator(cp);
			if (!word)
			{
				dash = true;
				continue;
			}
			if (dash && !out.empty())
				out += '-';
			dash = false;
			AppendUtf8(out, cp < 0x80 ? (uint32_t)std::tolower((int)cp) : LowerCase(cp));
		}
		return out.empty() ? std::string("section") : out;
	}

	std::string SlugSet::Next(std::string_view text)
	{
		const std::string base = Slug(text);
		for (auto& [slug, count] : m_Used)
			if (slug == base)
			{
				// "a" twice is "a", "a-1"; a heading literally "a 1" after
				// them takes the next free one.
				for (;;)
				{
					std::string next = base + "-" + std::to_string(++count);
					bool taken = false;
					for (const auto& used : m_Used)
						taken |= used.first == next;
					if (!taken)
					{
						m_Used.push_back({ next, 0 });
						return next;
					}
				}
			}
		m_Used.push_back({ base, 0 });
		return base;
	}

	std::vector<Heading> Outline(const Document& doc)
	{
		std::vector<Heading> out;
		CollectHeadings(doc.Blocks, out);
		return out;
	}

	void ForEachInline(const Document& doc, const std::function<void(const Inline&, const Block&)>& visit)
	{
		for (const Block& b : doc.Blocks)
			VisitBlock(b, visit);
	}

	std::vector<std::string> DocLinks(const Document& doc)
	{
		std::vector<std::string> out;
		ForEachInline(doc, [&](const Inline& in, const Block&) {
			if (in.Kind == InlineKind::DocLink)
				out.push_back(in.Target);
		});
		return out;
	}

	namespace {
		size_t LongestRun(std::string_view text, char c)
		{
			size_t longest = 0, run = 0;
			for (char ch : text)
			{
				run = ch == c ? run + 1 : 0;
				longest = std::max(longest, run);
			}
			return longest;
		}
	}

	std::string CodeSpan(std::string_view text)
	{
		const std::string fence(LongestRun(text, '`') + 1, '`');
		const bool pad = !text.empty() && (text.front() == '`' || text.back() == '`');
		return fence + (pad ? " " : "") + std::string(text) + (pad ? " " : "") + fence;
	}

	std::string CodeFence(std::string_view code, std::string_view info)
	{
		const std::string fence(std::max<size_t>(3, LongestRun(code, '`') + 1), '`');
		return fence + std::string(info) + "\n" + std::string(code) + "\n" + fence;
	}

	namespace {

		// Text that reads back as itself: every byte a parser could take as
		// syntax is backslash-escaped. `lineStart` defuses a block marker
		// ("- ", "1. ", "+", "=") at a paragraph's start.
		std::string EscapeText(std::string_view text, bool lineStart)
		{
			std::string out;
			out.reserve(text.size() + 8);
			for (size_t i = 0; i < text.size(); i++)
			{
				const char c = text[i];
				bool escape = false;
				switch (c)
				{
				case '\\': case '`': case '*': case '_': case '[': case ']': case '<': case '>':
				case '&': case '|': case '~': case '#': case '!':
					escape = true;
					break;
				case ':':
					// GFM's bare autolinks: "http://", "https://", "ftp://".
					escape = text.substr(i + 1, 2) == "//";
					break;
				case '@':
					escape = true; // GFM's bare e-mail autolinks
					break;
				case '.':
					// "www." starts a GFM autolink.
					escape = i >= 3 && (text.substr(i - 3, 3) == "www" || text.substr(i - 3, 3) == "WWW");
					break;
				default:
					break;
				}
				if (lineStart && out.empty())
				{
					if (c == '-' || c == '+' || c == '=')
						escape = true;
					else if (std::isdigit((unsigned char)c))
					{
						size_t k = i;
						while (k < text.size() && std::isdigit((unsigned char)text[k]))
							k++;
						if (k < text.size() && (text[k] == '.' || text[k] == ')'))
						{
							out += text.substr(i, k - i);
							out += '\\';
							i = k - 1;
							continue;
						}
					}
				}
				if (escape)
					out += '\\';
				out += c;
			}
			return out;
		}

		std::string WriteCodeSpan(std::string_view text)
		{
			// A span that starts and ends with a space loses one of each when
			// read; pad it so it keeps them.
			if (text.size() >= 2 && text.front() == ' ' && text.back() == ' ' && text.find_first_not_of(' ') != std::string_view::npos)
			{
				const std::string fence(LongestRun(text, '`') + 1, '`');
				return fence + " " + std::string(text) + " " + fence;
			}
			return CodeSpan(text);
		}

		std::string WriteUrl(std::string_view url)
		{
			std::string out;
			bool spaced = false;
			for (char c : url)
			{
				if (c == '\\' || c == '(' || c == ')' || c == '<' || c == '>')
					out += '\\';
				spaced |= c == ' ' || c == '\t';
				out += c;
			}
			return spaced ? "<" + out + ">" : out;
		}

		struct GfmWriter
		{
			const DocLinkWriter& DocLink;
			bool InCell = false;

			// The emphasis and strong spans being written, outermost first:
			// each one's delimiter and width.
			struct OpenSpan
			{
				char Delimiter;
				size_t Width;
			};
			std::vector<OpenSpan> Open;

			static bool IsSpan(const Inline& in) { return in.Kind == InlineKind::Emphasis || in.Kind == InlineKind::Strong; }

			std::string Inlines(const std::vector<Inline>& inlines, bool lineStart)
			{
				std::string out;
				char previous = 0; // the delimiter of a span that ends right here
				for (size_t i = 0; i < inlines.size(); i++)
				{
					const Inline& in = inlines[i];
					if (IsSpan(in))
					{
						const bool before = !out.empty() && std::isalnum((unsigned char)out.back());
						const bool after = i + 1 < inlines.size() && inlines[i + 1].Kind == InlineKind::Text && !inlines[i + 1].Text.empty()
							&& std::isalnum((unsigned char)inlines[i + 1].Text.front());
						const bool edge = i == 0 || i + 1 == inlines.size();
						char used = 0;
						out += Span(in, before || after, edge, previous, used);
						previous = used;
						continue;
					}
					out += One(in, lineStart && out.empty());
					previous = 0;
				}
				return out;
			}

			// Emphasis ('*' or '_', one) or strong (two): a delimiter no
			// closer nearby could take for its own - not the one of the
			// nearest enclosing span of the same width, not the parent's at
			// the parent's edge (a run of three reads as another nesting),
			// not the one of a span ending right before. '_' cannot open or
			// close inside a word.
			std::string Span(const Inline& in, bool intraword, bool edge, char previous, char& used)
			{
				const size_t width = in.Kind == InlineKind::Strong ? 2 : 1;
				auto taken = [&](char d) {
					if (d == previous || (edge && !Open.empty() && Open.back().Delimiter == d))
						return true;
					for (auto it = Open.rbegin(); it != Open.rend(); ++it)
						if (it->Width == width)
							return it->Delimiter == d;
					return false;
				};
				// A span of the same width inside this one, in a word, can
				// only be written with '*': this one takes '_' then.
				bool innerNeedsStar = false;
				for (size_t i = 0; i < in.Children.size(); i++)
				{
					const Inline& child = in.Children[i];
					if (!IsSpan(child) || (child.Kind == InlineKind::Strong) != (width == 2))
						continue;
					auto alnumAt = [&](size_t k, bool front) {
						if (k >= in.Children.size() || in.Children[k].Kind != InlineKind::Text || in.Children[k].Text.empty())
							return false;
						const std::string& t = in.Children[k].Text;
						return std::isalnum((unsigned char)(front ? t.front() : t.back())) != 0;
					};
					innerNeedsStar |= (i > 0 && alnumAt(i - 1, false)) || alnumAt(i + 1, true);
				}
				char d = '*';
				if ((taken('*') || innerNeedsStar) && !intraword && !taken('_'))
					d = '_';
				used = d;
				Open.push_back({ d, width });
				const std::string body = Inlines(in.Children, false);
				Open.pop_back();
				const std::string run(width, d);
				return run + body + run;
			}

			std::string One(const Inline& in, bool lineStart)
			{
				switch (in.Kind)
				{
				case InlineKind::Text: return EscapeText(in.Text, lineStart);
				case InlineKind::Emphasis:
				case InlineKind::Strong:
				{
					char used = 0;
					return Span(in, false, false, 0, used);
				}
				case InlineKind::Code:
				{
					std::string span = WriteCodeSpan(in.Text);
					if (InCell)
					{
						// A table splits its rows on '|' before reading the
						// cells, code spans included.
						std::string escaped;
						for (char c : span)
						{
							if (c == '|')
								escaped += '\\';
							escaped += c;
						}
						span = std::move(escaped);
					}
					return span;
				}
				case InlineKind::Link: return "[" + Inlines(in.Children, false) + "](" + WriteUrl(in.Target) + ")";
				case InlineKind::Image: return "![" + EscapeText(in.Text, false) + "](" + WriteUrl(in.Target) + ")";
				case InlineKind::DocLink:
				{
					if (DocLink)
					{
						const Inline replaced = DocLink(in);
						if (replaced.Kind != InlineKind::DocLink)
							return One(replaced, lineStart);
					}
					std::string body = DocLinkText(in.Target);
					if (!in.Text.empty())
						body += "|" + DocLinkText(in.Text);
					return "[[" + body + "]]";
				}
				}
				return {};
			}

			// The blocks as lines, a blank line between two blocks (none
			// between a tight list item's blocks).
			void Blocks(const std::vector<Block>& blocks, bool tight, std::vector<std::string>& out)
			{
				const Block* previous = nullptr;
				char bullet = '-', delimiter = '.';
				for (const Block& b : blocks)
				{
					if (previous)
						if (!tight)
							out.emplace_back();
					if (b.Kind == BlockKind::List)
					{
						// Two lists in a row with the same marker would read as
						// one: alternate the marker.
						if (previous && previous->Kind == BlockKind::List && previous->Ordered == b.Ordered)
						{
							if (b.Ordered)
								delimiter = delimiter == '.' ? ')' : '.';
							else
								bullet = bullet == '-' ? '*' : '-';
						}
						else
						{
							bullet = '-';
							delimiter = '.';
						}
					}
					One(b, bullet, delimiter, out);
					previous = &b;
				}
			}

			static void Prefixed(const std::vector<std::string>& lines, std::string_view first, std::string_view rest, bool blankPrefix, std::vector<std::string>& out)
			{
				for (size_t i = 0; i < lines.size(); i++)
				{
					const std::string_view prefix = i == 0 ? first : rest;
					if (lines[i].empty() && !blankPrefix && i > 0)
						out.emplace_back();
					else
					{
						std::string line = std::string(prefix) + lines[i];
						while (!line.empty() && line.back() == ' ' && lines[i].empty())
							line.pop_back();
						out.push_back(std::move(line));
					}
				}
				if (lines.empty())
				{
					std::string line(first);
					while (!line.empty() && line.back() == ' ')
						line.pop_back();
					out.push_back(std::move(line));
				}
			}

			void One(const Block& b, char bullet, char delimiter, std::vector<std::string>& out)
			{
				switch (b.Kind)
				{
				case BlockKind::Heading:
				{
					const std::string text = Inlines(b.Inlines, false);
					out.push_back(std::string((size_t)std::clamp(b.Level, 1, 6), '#') + (text.empty() ? "" : " " + text));
					break;
				}
				case BlockKind::Paragraph: out.push_back(Inlines(b.Inlines, true)); break;
				case BlockKind::Code:
				{
					std::string fence;
					if (b.Info.find('`') != std::string::npos)
						fence = std::string(std::max<size_t>(3, LongestRun(b.Text, '~') + 1), '~') + b.Info + "\n" + b.Text + "\n"
							+ std::string(std::max<size_t>(3, LongestRun(b.Text, '~') + 1), '~');
					else
						fence = CodeFence(b.Text, b.Info);
					size_t at = 0;
					while (at <= fence.size())
					{
						const size_t nl = fence.find('\n', at);
						out.push_back(fence.substr(at, nl == std::string::npos ? std::string::npos : nl - at));
						if (nl == std::string::npos)
							break;
						at = nl + 1;
					}
					break;
				}
				case BlockKind::Rule: out.push_back("---"); break;
				case BlockKind::List:
				{
					int number = b.Start;
					for (size_t i = 0; i < b.Children.size(); i++)
					{
						if (i > 0 && !b.Tight)
							out.emplace_back();
						const std::string marker = b.Ordered ? std::to_string(number++) + delimiter + " " : std::string(1, bullet) + " ";
						std::vector<std::string> lines;
						Blocks(b.Children[i].Children, b.Tight, lines);
						Prefixed(lines, marker, std::string(marker.size(), ' '), true, out);
					}
					break;
				}
				case BlockKind::ListItem:
				{
					std::vector<std::string> lines;
					Blocks(b.Children, true, lines);
					out.insert(out.end(), lines.begin(), lines.end());
					break;
				}
				case BlockKind::Quote:
				{
					std::vector<std::string> lines;
					if (!b.Info.empty())
					{
						std::string kind = b.Info;
						for (char& c : kind)
							c = (char)std::toupper((unsigned char)c);
						// A fold and a title as Obsidian writes them (GitHub shows such a callout as a quote).
						lines.push_back("[!" + kind + "]" + (b.Level == 2 ? "-" : b.Level == 1 ? "+" : "")
							+ (b.Text.empty() ? "" : " " + b.Text));
					}
					Blocks(b.Children, false, lines);
					Prefixed(lines, "> ", "> ", true, out);
					break;
				}
				case BlockKind::Table:
				{
					InCell = true;
					auto row = [&](const std::vector<std::vector<Inline>>& cells, size_t columns) {
						std::string line = "|";
						for (size_t c = 0; c < columns; c++)
							line += " " + (c < cells.size() ? Inlines(cells[c], false) : std::string()) + " |";
						return line;
					};
					const size_t columns = b.Aligns.size();
					if (!b.Rows.empty())
						out.push_back(row(b.Rows[0], columns));
					std::string align = "|";
					for (Align a : b.Aligns)
						align += a == Align::Left ? " :-- |" : a == Align::Right ? " --: |" : a == Align::Centre ? " :-: |" : " --- |";
					out.push_back(align);
					for (size_t r = 1; r < b.Rows.size(); r++)
						out.push_back(row(b.Rows[r], columns));
					InCell = false;
					break;
				}
				}
			}
		};

	} // namespace

	std::string WriteGfm(const Document& doc, const DocLinkWriter& docLink)
	{
		GfmWriter writer{ docLink, false, {} };
		std::vector<std::string> lines;
		writer.Blocks(doc.Blocks, false, lines);
		std::string out;
		for (const std::string& line : lines)
			out += line + "\n";
		return out;
	}

	std::string DocLinkText(std::string_view text)
	{
		std::string out;
		for (char c : text)
		{
			if (c == '|')
				out += '\\';
			out += c;
		}
		return out;
	}

	std::pair<std::string_view, std::string_view> SplitAnchor(std::string_view target)
	{
		const size_t hash = target.find('#');
		if (hash == std::string_view::npos)
			return { target, {} };
		return { target.substr(0, hash), target.substr(hash + 1) };
	}

	bool IsSafeUrl(std::string_view url)
	{
		size_t i = 0;
		while (i < url.size() && (std::isalnum((unsigned char)url[i]) || url[i] == '+' || url[i] == '-' || url[i] == '.'))
			i++;
		if (i == 0 || i >= url.size() || url[i] != ':' || !std::isalpha((unsigned char)url[0]))
			return true; // no scheme: a relative path or an anchor
		std::string scheme;
		for (size_t k = 0; k < i; k++)
			scheme += (char)std::tolower((unsigned char)url[k]);
		return scheme == "http" || scheme == "https" || scheme == "mailto" || scheme == "ftp";
	}

} // namespace lantern::md
