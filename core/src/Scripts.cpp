// The script producers (lantern/Scripts.h): line-based readers of the
// declarations a cluau class, a module and a `.d.luau` file make, in the
// shapes those sources are written in.

#include "lantern/Scripts.h"

#include <algorithm>
#include <cctype>
#include <map>

namespace lantern::scripts {

	namespace {

		std::string_view TrimView(std::string_view s)
		{
			while (!s.empty() && std::isspace((unsigned char)s.front()))
				s.remove_prefix(1);
			while (!s.empty() && std::isspace((unsigned char)s.back()))
				s.remove_suffix(1);
			return s;
		}

		std::vector<std::string> Lines(std::string_view source)
		{
			std::vector<std::string> lines;
			size_t at = 0;
			while (at <= source.size())
			{
				const size_t nl = source.find('\n', at);
				std::string line(source.substr(at, nl == std::string_view::npos ? std::string_view::npos : nl - at));
				if (!line.empty() && line.back() == '\r')
					line.pop_back();
				lines.push_back(std::move(line));
				if (nl == std::string_view::npos)
					break;
				at = nl + 1;
			}
			return lines;
		}

		std::string Ident(std::string_view s)
		{
			size_t end = 0;
			while (end < s.size() && (std::isalnum((unsigned char)s[end]) || s[end] == '_'))
				end++;
			return std::string(s.substr(0, end));
		}

		// The doc comment ending right above `index`: `doc` lines (`///`,
		// `---`), or with `plain` a block of `comment` lines (`//`, `--`).
		// In a block of both, only the doc lines count.
		std::vector<std::string> DocAbove(const std::vector<std::string>& lines, size_t index, std::string_view doc, std::string_view comment, bool plain)
		{
			std::vector<std::string> block;
			bool anyDoc = false;
			for (size_t i = std::min(index, lines.size()); i > 0; i--)
			{
				const std::string_view t = TrimView(lines[i - 1]);
				if (t.substr(0, comment.size()) != comment)
					break;
				const bool isDoc = t.substr(0, doc.size()) == doc && (t.size() == doc.size() || t[doc.size()] != doc.back());
				anyDoc = anyDoc || isDoc;
				block.emplace_back(isDoc ? "\x01" + std::string(t) : std::string(t));
			}
			std::reverse(block.begin(), block.end());
			std::vector<std::string> out;
			if (!anyDoc && !plain)
				return out;
			for (const std::string& raw : block)
			{
				const bool isDoc = raw[0] == '\x01';
				if (anyDoc && !isDoc)
					continue; // an engineering note inside a doc block
				std::string_view text = std::string_view(raw).substr(isDoc ? 1 + doc.size() : comment.size());
				if (!text.empty() && text.front() == ' ')
					text.remove_prefix(1);
				out.emplace_back(text);
			}
			return out;
		}

		// A line without its trailing `//` or `--` comment (strings kept).
		std::string_view StripComment(std::string_view t, std::string_view comment)
		{
			char quote = 0;
			for (size_t i = 0; i + 1 < t.size(); i++)
			{
				const char c = t[i];
				if (quote)
				{
					if (c == '\\')
						i++;
					else if (c == quote)
						quote = 0;
					continue;
				}
				if (c == '"' || c == '\'' || c == '`')
					quote = c;
				else if (t.substr(i, comment.size()) == comment)
					return TrimView(t.substr(0, i));
			}
			return TrimView(t);
		}

		struct Builder
		{
			const Options& Opt;
			const std::vector<std::string>& LineList;
			std::string_view DocMarker;
			std::string_view CommentMarker;
			std::vector<doc::Entry> Out;

			doc::Entry& Add(size_t index, std::string kind, std::string name)
			{
				doc::Entry e;
				e.Id = kind + ":" + name;
				e.Kind = std::move(kind);
				e.Name = std::move(name);
				const doc::Comment c = doc::ParseComment(DocAbove(LineList, index, DocMarker, CommentMarker, Opt.PlainComments));
				e.Brief = c.Brief;
				e.Body = c.Body;
				e.SeeAlso = c.SeeAlso;
				e.Deprecated = c.Deprecated;
				e.Source = Opt.Source + ":" + std::to_string(index + 1);
				e.Plugin = Opt.Plugin;
				Out.push_back(std::move(e));
				return Out.back();
			}
		};

		std::string StemOf(const std::string& path)
		{
			std::string name = path.substr(path.find_last_of('/') == std::string::npos ? 0 : path.find_last_of('/') + 1);
			return name.substr(0, name.find('.'));
		}

		bool IsLuauSource(const std::string& path)
		{
			return path.size() > 5 && (path.compare(path.size() - 5, 5, ".luau") == 0 || path.compare(path.size() - 4, 4, ".lua") == 0);
		}

	} // namespace

	std::vector<doc::Entry> ClassEntries(std::string_view source, const Options& options)
	{
		const std::vector<std::string> lines = Lines(source);
		Builder b{ options, lines, "///", "//", {} };
		std::string className;
		int depth = 0; // brace depth inside the class body
		for (size_t i = 0; i < lines.size(); i++)
		{
			const std::string_view t = StripComment(lines[i], "//");
			if (t.empty())
				continue;
			if (className.empty())
			{
				if (t.rfind("class ", 0) == 0)
				{
					className = Ident(TrimView(t.substr(6)));
					b.Add(i, "class", className).Signature = "class " + className;
					depth = t.find('{') != std::string_view::npos ? 1 : 0;
				}
				continue;
			}
			// Members sit at depth 1 (a method's body is deeper).
			const int before = depth;
			for (char c : t)
				depth += c == '{' ? 1 : c == '}' ? -1 : 0;
			if (before == 0 && depth == 1)
				continue; // the class's opening brace on its own line
			if (before != 1)
			{
				if (depth <= 0)
					break;
				continue;
			}
			std::string_view decl = t;
			std::vector<std::string> attrs;
			while (!decl.empty() && decl.front() == '@')
			{
				const std::string attr = Ident(decl.substr(1));
				attrs.push_back(attr);
				decl = TrimView(decl.substr(1 + attr.size()));
			}
			if (decl.rfind("static ", 0) == 0)
				continue;
			if (decl.rfind("signal ", 0) == 0)
			{
				const std::string name = Ident(TrimView(decl.substr(7)));
				if (!name.empty())
					b.Add(i, "signal", className + "." + name).Signature = std::string(decl);
				continue;
			}
			if (decl.rfind("function ", 0) == 0)
			{
				const std::string name = Ident(TrimView(decl.substr(9)));
				if (!name.empty() && std::find(options.Hooks.begin(), options.Hooks.end(), name) == options.Hooks.end())
				{
					std::string sig(TrimView(decl.substr(9)));
					if (const size_t brace = sig.rfind('{'); brace != std::string::npos)
						sig = std::string(TrimView(std::string_view(sig).substr(0, brace)));
					b.Add(i, "method", className + "." + name).Signature = className + ":" + sig;
				}
				continue;
			}
			// A field: `Name: Type = default`.
			const std::string name = Ident(decl);
			if (name.empty() || name.size() == decl.size() || decl[name.size()] != ':')
				continue;
			const std::string_view rest = TrimView(decl.substr(name.size() + 1));
			std::string type(rest), value;
			if (const size_t eq = rest.find('='); eq != std::string_view::npos)
			{
				type = std::string(TrimView(rest.substr(0, eq)));
				value = std::string(TrimView(rest.substr(eq + 1)));
			}
			doc::Entry& e = b.Add(i, "field", className + "." + name);
			e.Type = type;
			e.Default = value;
			for (const std::string& a : attrs)
				if (const auto it = options.Attributes.find(a); it != options.Attributes.end())
					e.Flags.push_back(it->second);
		}
		return b.Out;
	}

	std::vector<doc::Entry> ModuleEntries(std::string_view source, const Options& options)
	{
		const std::vector<std::string> lines = Lines(source);
		const bool luau = IsLuauSource(options.Source);
		const std::string_view comment = luau ? "--" : "//";
		Builder b{ options, lines, luau ? "---" : "///", comment, {} };
		const std::string module = options.Module.empty() ? StemOf(options.Source) : options.Module;

		// What the module returns: a table by name (`return M`), or a table
		// built at the return (`return { parse = parse, ... }`: its keys and
		// the functions they name).
		std::string table;
		std::vector<std::pair<std::string, std::string>> fields; // key, value
		size_t returnLine = lines.size();
		for (size_t i = lines.size(); i > 0; i--)
		{
			const std::string& raw = lines[i - 1];
			if (raw.empty() || std::isspace((unsigned char)raw[0]))
				continue;
			const std::string_view t = StripComment(raw, comment);
			if (t.rfind("return ", 0) != 0)
				continue;
			returnLine = i - 1;
			const std::string_view rest = TrimView(t.substr(7));
			if (!rest.empty() && rest.front() == '{')
			{
				std::string body(rest.substr(1));
				for (size_t k = i; k < lines.size() && body.find('}') == std::string::npos; k++)
					body += " " + std::string(StripComment(lines[k], comment));
				body = body.substr(0, body.rfind('}'));
				size_t at = 0;
				while (at < body.size())
				{
					const size_t comma = body.find(',', at);
					const std::string_view part = TrimView(std::string_view(body).substr(at, comma == std::string::npos ? std::string::npos : comma - at));
					if (const size_t eq = part.find('='); eq != std::string_view::npos)
						fields.push_back({ Ident(TrimView(part.substr(0, eq))), Ident(TrimView(part.substr(eq + 1))) });
					if (comma == std::string::npos)
						break;
					at = comma + 1;
				}
			}
			else
				table = Ident(rest);
			break;
		}

		// The module: documented by the comment it starts with.
		{
			doc::Entry e;
			e.Id = "module:" + module;
			e.Kind = "module";
			e.Name = module;
			e.Signature = "require(\"" + module + "\")";
			std::vector<std::string> head;
			for (const std::string& line : lines)
			{
				const std::string_view l = TrimView(line);
				if (l.substr(0, comment.size()) != comment)
					break;
				std::string_view text = l.substr(l.substr(0, b.DocMarker.size()) == b.DocMarker ? b.DocMarker.size() : comment.size());
				if (!text.empty() && text.front() == ' ')
					text.remove_prefix(1);
				head.emplace_back(text);
			}
			const doc::Comment c = doc::ParseComment(head);
			e.Brief = c.Brief;
			e.Body = c.Body;
			e.Source = options.Source + ":1";
			e.Plugin = options.Plugin;
			if (table.empty() && fields.empty())
				return {}; // not a module: it returns no table
			b.Out.push_back(std::move(e));
		}

		// The top-level functions, by name: `function f(`, `local function f(`,
		// `const f = function(`.
		struct Fn
		{
			size_t Line;
			std::string Signature;
		};
		std::map<std::string, Fn> functions;
		for (size_t i = 0; i < returnLine; i++)
		{
			if (lines[i].empty() || std::isspace((unsigned char)lines[i][0]))
				continue;
			std::string_view t = StripComment(lines[i], comment);
			for (const char* kw : { "local ", "export " })
				if (t.rfind(kw, 0) == 0)
					t = TrimView(t.substr(std::string_view(kw).size()));
			std::string sig;
			if (t.rfind("function ", 0) == 0)
				sig = std::string(TrimView(t.substr(9)));
			else
				for (const char* kw : { "const ", "let " })
					if (t.rfind(kw, 0) == 0)
					{
						const std::string_view rest = TrimView(t.substr(std::string_view(kw).size()));
						const std::string name = Ident(rest);
						const std::string_view after = TrimView(rest.substr(name.size()));
						if (!name.empty() && after.rfind("= function", 0) == 0)
							sig = name + std::string(TrimView(after.substr(10)));
					}
			if (sig.empty())
				continue;
			if (const size_t brace = sig.rfind('{'); brace != std::string::npos && !luau)
				sig = std::string(TrimView(std::string_view(sig).substr(0, brace)));
			const std::string name = sig.substr(0, sig.find_first_of("(<"));
			functions.emplace(name, Fn{ i, sig });
		}

		auto exportEntry = [&](size_t line, const std::string& name, const std::string& signature) {
			doc::Entry& e = b.Add(line, "export", module + "." + name);
			e.Signature = module + "." + signature;
		};
		if (!fields.empty())
		{
			for (const auto& [key, value] : fields)
			{
				if (key.empty() || key[0] == '_')
					continue;
				if (const auto it = functions.find(value); it != functions.end())
					exportEntry(it->second.Line, key, key + it->second.Signature.substr(value.size()));
				else
					exportEntry(returnLine, key, key);
			}
		}
		else
			for (size_t i = 0; i < returnLine; i++)
			{
				if (lines[i].empty() || std::isspace((unsigned char)lines[i][0]))
					continue;
				const std::string_view t = StripComment(lines[i], comment);
				if (t.rfind("function " + table + ".", 0) == 0)
				{
					std::string sig(TrimView(t.substr(9 + table.size() + 1)));
					const std::string name = Ident(sig);
					if (name.empty() || name[0] == '_')
						continue; // `_`-led names are the module's internals
					if (const size_t brace = sig.rfind('{'); brace != std::string::npos && !luau)
						sig = std::string(TrimView(std::string_view(sig).substr(0, brace)));
					exportEntry(i, name, sig);
				}
			}
		for (size_t i = 0; i < returnLine; i++)
		{
			const std::string_view t = StripComment(lines[i], comment);
			if (t.rfind("export type ", 0) == 0)
			{
				const std::string name = Ident(TrimView(t.substr(12)));
				if (!name.empty())
					b.Add(i, "type", module + "." + name).Signature = std::string(t);
			}
		}
		return b.Out;
	}

	std::vector<doc::Entry> DeclarationEntries(std::string_view source, const Options& options)
	{
		const std::vector<std::string> lines = Lines(source);
		Builder b{ options, lines, "---", "--", {} };
		std::string owner;      // the declared table or class being read
		bool ownerClass = false;
		int depth = 0;
		for (size_t i = 0; i < lines.size(); i++)
		{
			const std::string_view t = StripComment(lines[i], "--");
			if (t.empty())
				continue;
			if (!owner.empty())
			{
				const int before = depth;
				for (char c : t)
					depth += c == '{' ? 1 : c == '}' ? -1 : 0;
				if (ownerClass && t == "end")
				{
					owner.clear();
					continue;
				}
				if (!ownerClass && depth <= 0)
				{
					owner.clear();
					continue;
				}
				if (before != 1 && !ownerClass)
					continue;
				if (ownerClass && t.rfind("function ", 0) == 0)
				{
					const std::string name = Ident(TrimView(t.substr(9)));
					if (!name.empty())
						b.Add(i, "method", owner + "." + name).Signature = std::string(TrimView(t.substr(9)));
					continue;
				}
				const std::string name = Ident(t);
				if (name.empty() || name.size() >= t.size() || t[name.size()] != ':')
					continue;
				std::string type(TrimView(t.substr(name.size() + 1)));
				if (!type.empty() && type.back() == ',')
					type.pop_back();
				doc::Entry& e = b.Add(i, ownerClass ? "field" : "export", owner + "." + name);
				e.Type = type;
				e.Signature = owner + "." + name + ": " + type;
				continue;
			}
			if (t.rfind("declare function ", 0) == 0)
			{
				const std::string_view rest = TrimView(t.substr(17));
				const std::string name = Ident(rest);
				if (!name.empty())
					b.Add(i, "function", name).Signature = std::string(rest);
				continue;
			}
			if (t.rfind("declare class ", 0) == 0)
			{
				const std::string name = Ident(TrimView(t.substr(14)));
				if (!name.empty())
				{
					b.Add(i, "class", name).Signature = std::string(t);
					owner = name;
					ownerClass = true;
				}
				continue;
			}
			if (t.rfind("declare ", 0) == 0)
			{
				const std::string_view rest = TrimView(t.substr(8));
				const std::string name = Ident(rest);
				const size_t colon = rest.find(':');
				if (name.empty() || colon == std::string_view::npos)
					continue;
				const std::string_view type = TrimView(rest.substr(colon + 1));
				if (type.rfind("{", 0) == 0 && type.find('}') == std::string_view::npos)
				{
					b.Add(i, "module", name).Signature = "declare " + name;
					owner = name;
					ownerClass = false;
					depth = 1;
					continue;
				}
				doc::Entry& e = b.Add(i, "constant", name);
				e.Type = std::string(type);
				e.Signature = std::string(rest);
				continue;
			}
			for (const char* kw : { "export type ", "type " })
				if (t.rfind(kw, 0) == 0)
				{
					const std::string name = Ident(TrimView(t.substr(std::string_view(kw).size())));
					if (!name.empty())
						b.Add(i, "type", name).Signature = std::string(t);
					break;
				}
		}
		return b.Out;
	}

} // namespace lantern::scripts
