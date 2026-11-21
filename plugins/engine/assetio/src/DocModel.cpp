#include "assetio/DocModel.h"
#include "assetio/AssetID.h"
#include "assetio/TinyAssetFormat.h"
#include "assetio/TinyAssetIO.h"
#include "assetio/ScriptDialect.h"

#include "rapidjson/document.h"
#include "rapidjson/prettywriter.h"
#include "rapidjson/stringbuffer.h"

#include <algorithm>
#include <cctype>
#include <unordered_map>

namespace assetio::doc {

	using namespace TinyEngine;

	namespace
	{
		std::string_view TrimView(std::string_view s)
		{
			while (!s.empty() && std::isspace((unsigned char)s.front()))
				s.remove_prefix(1);
			while (!s.empty() && std::isspace((unsigned char)s.back()))
				s.remove_suffix(1);
			return s;
		}

		// "///" exactly (not "////"), the doc marker.
		bool IsDocLine(std::string_view t) { return t.size() >= 3 && t.substr(0, 3) == "///" && (t.size() == 3 || t[3] != '/'); }
		bool IsCommentLine(std::string_view t) { return t.size() >= 2 && t.substr(0, 2) == "//"; }

		std::string Join(const std::vector<std::string>& lines, size_t begin, size_t end)
		{
			std::string out;
			for (size_t i = begin; i < end; i++)
				out += (out.empty() ? "" : "\n") + lines[i];
			return out;
		}

		std::string TrimLines(std::string text)
		{
			while (!text.empty() && (text.front() == '\n' || text.front() == ' '))
				text.erase(text.begin());
			while (!text.empty() && (text.back() == '\n' || text.back() == ' '))
				text.pop_back();
			return text;
		}
	}

	std::vector<std::string> UserDocLines(const std::vector<std::string>& lines, size_t index)
	{
		std::vector<std::string> out;
		for (size_t i = std::min(index, lines.size()); i > 0; i--)
		{
			const std::string_view t = TrimView(lines[i - 1]);
			if (!IsCommentLine(t))
				break;
			if (!IsDocLine(t))
				continue; // an engineering note inside the block
			std::string_view text = t.substr(3);
			if (!text.empty() && text.front() == ' ')
				text.remove_prefix(1);
			out.emplace_back(text);
		}
		std::reverse(out.begin(), out.end());
		return out;
	}

	std::string FirstSentence(std::string_view text)
	{
		text = TrimView(text);
		for (size_t i = 0; i < text.size(); i++)
		{
			const char c = text[i];
			if (c != '.' && c != '!' && c != '?')
				continue;
			const bool atEnd = i + 1 == text.size();
			if (!atEnd && !std::isspace((unsigned char)text[i + 1]))
				continue; // 0.5, a.b
			if (c == '.' && i >= 3 && (text.substr(i - 3, 4) == "e.g." || text.substr(i - 3, 4) == "i.e."))
				continue;
			return std::string(text.substr(0, i + 1));
		}
		return std::string(text);
	}

	Comment ParseComment(const std::vector<std::string>& docLines)
	{
		Comment out;
		std::vector<std::string> prose;
		std::vector<std::string> example;
		bool inExample = false;
		for (const std::string& line : docLines)
		{
			const std::string_view t = TrimView(line);
			if (t.rfind("@see ", 0) == 0)
			{
				out.SeeAlso.emplace_back(TrimView(t.substr(5)));
				inExample = false;
			}
			else if (t.rfind("@deprecated", 0) == 0)
			{
				out.Deprecated = std::string(TrimView(t.substr(11)));
				if (out.Deprecated.empty())
					out.Deprecated = "Deprecated.";
				inExample = false;
			}
			else if (t == "@example")
				inExample = true;
			else if (inExample)
				example.push_back(line);
			else
				prose.push_back(line);
		}
		const std::string text = TrimLines(Join(prose, 0, prose.size()));
		// The brief comes from the first paragraph; the body is the rest of
		// the text after it.
		const size_t paragraphEnd = text.find("\n\n");
		const std::string first = text.substr(0, paragraphEnd);
		std::string flat = first;
		std::replace(flat.begin(), flat.end(), '\n', ' ');
		out.Brief = FirstSentence(flat);
		// `flat` is `first` with its newlines as spaces (same length), and
		// the text starts with no whitespace, so the brief is a prefix.
		const size_t consumed = out.Brief.size();
		out.Body = TrimLines(text.substr(consumed));
		if (!example.empty())
			out.Body += std::string(out.Body.empty() ? "" : "\n\n") + "**Example**\n\n" + TrimLines(Join(example, 0, example.size()));
		return out;
	}

	std::vector<std::string> LeakMarkers(std::string_view text)
	{
		std::vector<std::string> found;
		auto has = [&](std::string_view marker) {
			if (text.find(marker) != std::string_view::npos)
				found.emplace_back(marker);
		};
		// A plan name is an upper-case word ending in `_PLAN` (with or without
		// `.md`); an identifier that only contains it (TE_SUN_SHADOW_PLANE) is not one.
		for (size_t at = text.find("_PLAN"); at != std::string_view::npos; at = text.find("_PLAN", at + 1))
		{
			const size_t after = at + 5;
			const bool word = after >= text.size() || !(std::isalnum((unsigned char)text[after]) || text[after] == '_');
			if (word && at > 0 && (std::isupper((unsigned char)text[at - 1]) || std::isdigit((unsigned char)text[at - 1])))
			{
				found.emplace_back("_PLAN");
				break;
			}
		}
		has("FOUND_BUGS");
		has("\xC2\xA7"); // §
		has("X" "HOOK"); // the temporary-hook marker (split: the repo grep for it must stay empty)
		// P<n>.<n>: a roadmap chunk id.
		for (size_t i = 0; i + 3 < text.size(); i++)
		{
			if (text[i] != 'P' || (i > 0 && std::isalnum((unsigned char)text[i - 1])))
				continue;
			size_t j = i + 1;
			const size_t digits = j;
			while (j < text.size() && std::isdigit((unsigned char)text[j]))
				j++;
			if (j == digits || j >= text.size() || text[j] != '.')
				continue;
			const size_t minor = ++j;
			while (j < text.size() && std::isdigit((unsigned char)text[j]))
				j++;
			if (j > minor)
			{
				found.emplace_back(text.substr(i, j - i));
				break;
			}
		}
		return found;
	}

	namespace
	{
		const std::string_view kSection = "\xC2\xA7"; // §
		const std::string_view kSpecRef = "spec \xC2\xA7";

		// The section id right after a `§` at `at` (spaces skipped), "" if none.
		std::string SectionIdAt(std::string_view text, size_t at)
		{
			size_t i = at + kSection.size();
			while (i < text.size() && text[i] == ' ')
				i++;
			const size_t start = i;
			while (i < text.size() && (std::isalnum((unsigned char)text[i]) || text[i] == '.'))
				i++;
			std::string id(text.substr(start, i - start));
			while (!id.empty() && id.back() == '.')
				id.pop_back();
			return id.empty() || !std::isdigit((unsigned char)id[0]) ? std::string() : id;
		}
	}

	std::vector<std::string> ReferenceMarkers(std::string_view line)
	{
		// Kiln's `spec §n` references are blanked out before the check.
		std::string text(line);
		for (size_t at = text.find(kSpecRef); at != std::string::npos; at = text.find(kSpecRef, at + 1))
			text.replace(at + 5, kSection.size(), "S");
		std::vector<std::string> found = LeakMarkers(text);
		if (text.find("AGENTS.md") != std::string::npos)
			found.emplace_back("AGENTS.md");
		// Kiln's planning records, which left the repository with the plans.
		for (const char* doc : { "KILN-fixes", "KILN-battle-plan", "KILN-migration-plugin-roots", "KILN-rename-bootstrap-chain" })
			if (text.find(doc) != std::string::npos)
				found.emplace_back(doc);
		for (size_t at = text.find("plans/"); at != std::string::npos; at = text.find("plans/", at + 1))
		{
			if (at == 0 || !(std::isalnum((unsigned char)text[at - 1]) || text[at - 1] == '_'))
			{
				found.emplace_back("plans/");
				break;
			}
		}
		return found;
	}

	std::vector<std::string> SpecSections(std::string_view markdown)
	{
		std::vector<std::string> ids;
		size_t pos = 0;
		while (pos < markdown.size())
		{
			size_t end = markdown.find('\n', pos);
			if (end == std::string_view::npos)
				end = markdown.size();
			std::string_view line = markdown.substr(pos, end - pos);
			pos = end + 1;
			size_t i = 0;
			while (i < line.size() && line[i] == '#')
				i++;
			if (i < 2 || i >= line.size() || line[i] != ' ')
				continue;
			while (i < line.size() && line[i] == ' ')
				i++;
			const size_t start = i;
			while (i < line.size() && (std::isalnum((unsigned char)line[i]) || line[i] == '.'))
				i++;
			std::string id(line.substr(start, i - start));
			while (!id.empty() && id.back() == '.')
				id.pop_back();
			if (!id.empty() && std::isdigit((unsigned char)id[0]) && i < line.size() && line[i] == ' ')
				ids.push_back(id);
		}
		return ids;
	}

	std::vector<std::string> SpecReferences(std::string_view text)
	{
		std::vector<std::string> refs;
		for (size_t at = text.find(kSpecRef); at != std::string_view::npos; at = text.find(kSpecRef, at + 1))
		{
			std::string id = SectionIdAt(text, at + 5);
			if (!id.empty())
				refs.push_back(std::move(id));
		}
		return refs;
	}

	namespace
	{
		using Writer = rapidjson::PrettyWriter<rapidjson::StringBuffer>;

		void WriteEntry(Writer& writer, const Entry& e)
		{
			auto str = [&](const char* key, const std::string& value) {
				if (value.empty())
					return;
				writer.Key(key);
				writer.String(value.c_str(), (rapidjson::SizeType)value.size());
			};
			auto list = [&](const char* key, const std::vector<std::string>& values) {
				if (values.empty())
					return;
				writer.Key(key);
				writer.StartArray();
				for (const std::string& v : values)
					writer.String(v.c_str(), (rapidjson::SizeType)v.size());
				writer.EndArray();
			};
			writer.StartObject();
			str("id", e.Id);
			str("kind", e.Kind);
			str("name", e.Name);
			str("brief", e.Brief);
			str("body", e.Body);
			str("signature", e.Signature);
			str("type", e.Type);
			str("default", e.Default);
			str("range", e.Range);
			list("flags", e.Flags);
			list("seeAlso", e.SeeAlso);
			str("deprecated", e.Deprecated);
			str("source", e.Source);
			str("plugin", e.Plugin);
			str("section", e.Section);
			if (e.Order != 0)
			{
				writer.Key("order");
				writer.Int(e.Order);
			}
			writer.EndObject();
		}

		bool ReadEntries(const rapidjson::Value& array, std::vector<Entry>& out, std::string& error)
		{
			auto str = [](const rapidjson::Value& v, const char* key) {
				auto it = v.FindMember(key);
				return it != v.MemberEnd() && it->value.IsString() ? std::string(it->value.GetString(), it->value.GetStringLength()) : std::string();
			};
			auto list = [](const rapidjson::Value& v, const char* key) {
				std::vector<std::string> values;
				auto it = v.FindMember(key);
				if (it != v.MemberEnd() && it->value.IsArray())
					for (const auto& item : it->value.GetArray())
						if (item.IsString())
							values.emplace_back(item.GetString(), item.GetStringLength());
				return values;
			};
			for (const auto& v : array.GetArray())
			{
				if (!v.IsObject())
					continue;
				Entry e;
				e.Id = str(v, "id");
				e.Kind = str(v, "kind");
				e.Name = str(v, "name");
				e.Brief = str(v, "brief");
				e.Body = str(v, "body");
				e.Signature = str(v, "signature");
				e.Type = str(v, "type");
				e.Default = str(v, "default");
				e.Range = str(v, "range");
				e.Flags = list(v, "flags");
				e.SeeAlso = list(v, "seeAlso");
				e.Deprecated = str(v, "deprecated");
				e.Source = str(v, "source");
				e.Plugin = str(v, "plugin");
				e.Section = str(v, "section");
				if (auto it = v.FindMember("order"); it != v.MemberEnd() && it->value.IsInt())
					e.Order = it->value.GetInt();
				if (e.Id.empty())
				{
					error = "an entry without an id";
					return false;
				}
				out.push_back(std::move(e));
			}
			return true;
		}

		void WriteSections(Writer& writer, const std::vector<Section>& sections)
		{
			writer.StartArray();
			for (const Section& s : sections)
			{
				writer.StartObject();
				writer.Key("id");
				writer.String(s.Id.c_str(), (rapidjson::SizeType)s.Id.size());
				writer.Key("title");
				writer.String(s.Title.c_str(), (rapidjson::SizeType)s.Title.size());
				writer.Key("order");
				writer.Int(s.Order);
				writer.EndObject();
			}
			writer.EndArray();
		}

		bool ReadSections(const rapidjson::Value& array, std::vector<Section>& out, std::string& error)
		{
			for (const auto& v : array.GetArray())
			{
				if (!v.IsObject() || !v.HasMember("id") || !v["id"].IsString())
				{
					error = "a section without an id";
					return false;
				}
				Section s;
				s.Id = v["id"].GetString();
				s.Title = v.HasMember("title") && v["title"].IsString() ? v["title"].GetString() : s.Id;
				s.Order = v.HasMember("order") && v["order"].IsInt() ? v["order"].GetInt() : (int)out.size();
				out.push_back(std::move(s));
			}
			return true;
		}
	}

	std::string WriteEntriesJson(const std::vector<Entry>& entries)
	{
		rapidjson::StringBuffer buffer;
		Writer writer(buffer);
		writer.SetIndent(' ', 1);
		writer.StartObject();
		writer.Key("schema");
		writer.Int(1);
		writer.Key("entries");
		writer.StartArray();
		for (const Entry& e : entries)
			WriteEntry(writer, e);
		writer.EndArray();
		writer.EndObject();
		return std::string(buffer.GetString(), buffer.GetSize()) + "\n";
	}

	bool ReadEntriesJson(std::string_view json, std::vector<Entry>& out, std::string& error)
	{
		rapidjson::Document doc;
		doc.Parse(json.data(), json.size());
		if (doc.HasParseError() || !doc.IsObject() || !doc.HasMember("entries") || !doc["entries"].IsArray())
		{
			error = "not a docs.json document";
			return false;
		}
		return ReadEntries(doc["entries"], out, error);
	}

	std::string WriteDatabaseJson(const DatabaseFile& db)
	{
		rapidjson::StringBuffer buffer;
		Writer writer(buffer);
		writer.SetIndent(' ', 1);
		writer.StartObject();
		writer.Key("schema");
		writer.Int(1);
		writer.Key("plugin");
		writer.String(db.Plugin.c_str(), (rapidjson::SizeType)db.Plugin.size());
		writer.Key("build");
		writer.String(db.Build.c_str(), (rapidjson::SizeType)db.Build.size());
		writer.Key("sections");
		WriteSections(writer, db.Sections);
		writer.Key("entries");
		writer.StartArray();
		for (const Entry& e : db.Entries)
			WriteEntry(writer, e);
		writer.EndArray();
		writer.EndObject();
		return std::string(buffer.GetString(), buffer.GetSize()) + "\n";
	}

	bool ReadDatabaseJson(std::string_view json, DatabaseFile& out, std::string& error)
	{
		rapidjson::Document doc;
		doc.Parse(json.data(), json.size());
		if (doc.HasParseError() || !doc.IsObject() || !doc.HasMember("entries") || !doc["entries"].IsArray())
		{
			error = "not a doc database";
			return false;
		}
		if (doc.HasMember("plugin") && doc["plugin"].IsString())
			out.Plugin = doc["plugin"].GetString();
		if (doc.HasMember("build") && doc["build"].IsString())
			out.Build = doc["build"].GetString();
		if (doc.HasMember("sections") && doc["sections"].IsArray() && !ReadSections(doc["sections"], out.Sections, error))
			return false;
		return ReadEntries(doc["entries"], out.Entries, error);
	}

	bool ReadSectionsJson(std::string_view json, std::vector<Section>& out, std::string& error)
	{
		rapidjson::Document doc;
		doc.Parse(json.data(), json.size());
		if (doc.HasParseError() || !doc.IsObject() || !doc.HasMember("sections") || !doc["sections"].IsArray())
		{
			error = "not a _sections.json document ({\"sections\": [...]})";
			return false;
		}
		return ReadSections(doc["sections"], out, error);
	}

	std::vector<std::string> LinkIds(std::string_view markdown)
	{
		std::vector<std::string> out;
		size_t at = 0;
		while ((at = markdown.find("[[", at)) != std::string_view::npos)
		{
			const size_t end = markdown.find("]]", at + 2);
			if (end == std::string_view::npos)
				break;
			std::string_view inner = markdown.substr(at + 2, end - at - 2);
			if (const size_t bar = inner.find('|'); bar != std::string_view::npos)
				inner = inner.substr(0, bar);
			out.emplace_back(TrimView(inner));
			at = end + 2;
		}
		return out;
	}

	bool SaveDatabaseAsset(const std::string& path, const std::string& assetIdHex, const DatabaseFile& db, std::string& error)
	{
		const AssetID id = AssetID::FromString(assetIdHex);
		if (!id.IsValid())
		{
			error = "not an asset id: " + assetIdHex;
			return false;
		}
		const std::string json = WriteDatabaseJson(db);
		TinyAssetWriter writer;
		writer.AddChunk(kTinyAssetIdentityChunkType, &id, sizeof(id));
		const uint32_t noDeps = 0;
		writer.AddChunk(kTinyAssetDepsChunkType, &noDeps, sizeof(noDeps));
		writer.AddChunk(TinyAssetDocChunk::Json, json.data(), json.size());
		if (!writer.Save(path, TinyAssetType::DocDatabase))
		{
			error = "cannot write " + path;
			return false;
		}
		return true;
	}

	bool LoadDatabaseAsset(const std::vector<uint8_t>& bytes, DatabaseFile& out, std::string& error)
	{
		TinyAssetReader reader;
		if (!reader.LoadFromMemory(bytes.data(), bytes.size()) || reader.GetAssetType() != TinyAssetType::DocDatabase)
		{
			error = "not a DocDatabase asset";
			return false;
		}
		const std::vector<uint8_t> json = reader.GetChunk(TinyAssetDocChunk::Json);
		return ReadDatabaseJson(std::string_view((const char*)json.data(), json.size()), out, error);
	}

	std::vector<Entry> ScriptClassEntries(const std::string& path, const std::string& source, const std::string& plugin)
	{
		std::vector<Entry> out;
		std::vector<std::string> lines;
		{
			size_t at = 0;
			while (at <= source.size())
			{
				const size_t nl = source.find('\n', at);
				lines.push_back(source.substr(at, nl == std::string::npos ? std::string::npos : nl - at));
				if (nl == std::string::npos)
					break;
				at = nl + 1;
			}
		}
		std::string className;
		int depth = 0; // brace depth inside the class body
		auto stripComment = [](std::string_view t) {
			bool inString = false;
			char quote = 0;
			for (size_t i = 0; i + 1 < t.size(); i++)
			{
				const char c = t[i];
				if (inString)
				{
					if (c == '\\')
						i++;
					else if (c == quote)
						inString = false;
					continue;
				}
				if (c == '"' || c == '\'')
				{
					inString = true;
					quote = c;
				}
				else if (c == '/' && t[i + 1] == '/')
					return TrimView(t.substr(0, i));
			}
			return TrimView(t);
		};
		auto add = [&](size_t index, std::string id, std::string kind, std::string name) -> Entry& {
			Entry e;
			e.Id = std::move(id);
			e.Kind = std::move(kind);
			e.Name = std::move(name);
			const Comment c = ParseComment(UserDocLines(lines, index));
			e.Brief = c.Brief;
			e.Body = c.Body;
			e.SeeAlso = c.SeeAlso;
			e.Deprecated = c.Deprecated;
			e.Source = path + ":" + std::to_string(index + 1);
			e.Plugin = plugin;
			out.push_back(std::move(e));
			return out.back();
		};
		for (size_t i = 0; i < lines.size(); i++)
		{
			const std::string_view t = stripComment(lines[i]);
			if (t.empty())
				continue;
			if (className.empty())
			{
				if (t.rfind("class ", 0) == 0)
				{
					std::string_view rest = TrimView(t.substr(6));
					size_t end = 0;
					while (end < rest.size() && (std::isalnum((unsigned char)rest[end]) || rest[end] == '_'))
						end++;
					className = std::string(rest.substr(0, end));
					add(i, "class:" + className, "class", className).Signature = "class " + className;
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
				size_t end = 1;
				while (end < decl.size() && (std::isalnum((unsigned char)decl[end]) || decl[end] == '_'))
					end++;
				attrs.emplace_back(decl.substr(1, end - 1));
				decl = TrimView(decl.substr(end));
			}
			auto identAt = [](std::string_view s) {
				size_t end = 0;
				while (end < s.size() && (std::isalnum((unsigned char)s[end]) || s[end] == '_'))
					end++;
				return std::string(s.substr(0, end));
			};
			if (decl.rfind("static ", 0) == 0)
				continue;
			if (decl.rfind("signal ", 0) == 0)
			{
				const std::string name = identAt(TrimView(decl.substr(7)));
				if (!name.empty())
					add(i, "signal:" + className + "." + name, "signal", className + "." + name).Signature = std::string(decl);
				continue;
			}
			if (decl.rfind("function ", 0) == 0)
			{
				const std::string name = identAt(TrimView(decl.substr(9)));
				if (!name.empty() && !IsScriptHookName(name))
				{
					std::string sig(TrimView(decl.substr(9)));
					if (const size_t brace = sig.rfind('{'); brace != std::string::npos)
						sig = std::string(TrimView(std::string_view(sig).substr(0, brace)));
					add(i, "method:" + className + "." + name, "method", className + "." + name).Signature = className + ":" + sig;
				}
				continue;
			}
			// A field: `Name: Type = default` (an @export one is a property).
			const std::string name = identAt(decl);
			if (name.empty() || name.size() == decl.size() || decl[name.size()] != ':')
				continue;
			std::string_view rest = TrimView(decl.substr(name.size() + 1));
			std::string type(rest), value;
			if (const size_t eq = rest.find('='); eq != std::string_view::npos)
			{
				type = std::string(TrimView(rest.substr(0, eq)));
				value = std::string(TrimView(rest.substr(eq + 1)));
			}
			Entry& e = add(i, "field:" + className + "." + name, "field", className + "." + name);
			e.Type = type;
			e.Default = value;
			for (const std::string& a : attrs)
			{
				if (a == "export")
					e.Flags.push_back("Export");
				else if (a == "replicated")
					e.Flags.push_back("Replicated");
			}
		}
		return out;
	}

	void Database::Add(std::vector<Entry> entries)
	{
		for (Entry& e : entries)
		{
			if (m_Index.count(e.Id))
			{
				m_Duplicates.push_back(e.Id);
				continue;
			}
			m_Index.emplace(e.Id, m_Entries.size());
			m_Entries.push_back(std::move(e));
		}
	}

	void Database::Clear()
	{
		m_Entries.clear();
		m_Index.clear();
		m_Duplicates.clear();
	}

	const Entry* Database::Find(std::string_view id) const
	{
		const auto it = m_Index.find(std::string(id));
		return it == m_Index.end() ? nullptr : &m_Entries[it->second];
	}

	std::vector<const Entry*> Database::Children(std::string_view typeName) const
	{
		std::vector<const Entry*> out;
		const std::string prefix = std::string(typeName) + ".";
		for (const Entry& e : m_Entries)
		{
			if (e.Kind != "member" && e.Kind != "script" && e.Kind != "enumerator" && e.Kind != "signal" && e.Kind != "method" && e.Kind != "field")
				continue;
			const size_t colon = e.Id.find(':');
			if (colon != std::string::npos && e.Id.compare(colon + 1, prefix.size(), prefix) == 0
				&& e.Id.find('.', colon + 1 + prefix.size()) == std::string::npos)
				out.push_back(&e);
		}
		return out;
	}

	std::vector<const Entry*> Database::Backlinks(std::string_view id) const
	{
		std::vector<const Entry*> out;
		for (const Entry& e : m_Entries)
		{
			if (e.Id == id)
				continue;
			bool links = false;
			for (const std::string& link : LinkIds(e.Brief + "\n" + e.Body))
				links |= link == id;
			for (const std::string& see : e.SeeAlso)
				links |= see == id;
			if (links)
				out.push_back(&e);
		}
		return out;
	}

	int MatchScore(std::string_view query, std::string_view text)
	{
		if (query.empty())
			return 1;
		auto lower = [](char c) { return (char)std::tolower((unsigned char)c); };
		// A contiguous match ranks above a scattered one; a match at the
		// start or after a separator ranks above one mid-word.
		std::string q, t;
		for (char c : query)
			q += lower(c);
		for (char c : text)
			t += lower(c);
		if (const size_t at = t.find(q); at != std::string::npos)
		{
			int score = 1000 - (int)std::min<size_t>(at, 200) - (int)std::min<size_t>(t.size(), 200) / 4;
			if (at == 0 || !std::isalnum((unsigned char)t[at - 1]))
				score += 300;
			if (t.size() == q.size())
				score += 500;
			return score;
		}
		int score = 0;
		size_t ti = 0;
		for (size_t qi = 0; qi < q.size(); qi++)
		{
			const size_t at = t.find(q[qi], ti);
			if (at == std::string::npos)
				return 0;
			score += at == ti ? 8 : 2;
			if (at == 0 || !std::isalnum((unsigned char)t[at - 1]))
				score += 6;
			ti = at + 1;
		}
		return std::max(1, score);
	}

	std::vector<const Entry*> Database::Search(std::string_view query, size_t limit, std::string_view kindPrefix) const
	{
		std::vector<std::pair<int, const Entry*>> scored;
		for (const Entry& e : m_Entries)
		{
			if (!kindPrefix.empty() && e.Id.compare(0, kindPrefix.size(), kindPrefix) != 0)
				continue;
			const std::string name = DisplayName(e);
			int score = std::max(MatchScore(query, name) * 4, MatchScore(query, e.Name) * 4);
			if (score == 0 && query.size() >= 3)
				score = MatchScore(query, e.Brief) > 900 ? 300 : 0;
			if (score == 0)
				continue;
			// The kinds a user looks up first.
			if (e.Kind == "page")
				score += 400;
			else if (e.Kind == "type")
				score += 300;
			else if (e.Kind == "cvar" || e.Kind == "cmd" || e.Kind == "script" || e.Kind == "class")
				score += 150;
			else if (e.Kind == "enumerator")
				score -= 200;
			if (e.Brief.empty() && e.Body.empty())
				score -= 100;
			scored.push_back({ score, &e });
		}
		std::stable_sort(scored.begin(), scored.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
		std::vector<const Entry*> out;
		for (size_t i = 0; i < scored.size() && i < limit; i++)
			out.push_back(scored[i].second);
		return out;
	}

	namespace
	{
		bool HasFlag(const Entry& e, std::string_view flag)
		{
			return std::find(e.Flags.begin(), e.Flags.end(), flag) != e.Flags.end();
		}

		std::string ShortName(const std::string& name)
		{
			const size_t dot = name.rfind('.');
			return dot == std::string::npos ? name : name.substr(dot + 1);
		}

		std::string StripComponent(std::string name)
		{
			if (name.size() > 9 && name.compare(name.size() - 9, 9, "Component") == 0)
				name.resize(name.size() - 9);
			return name;
		}

		// A table cell: a pipe or a newline would end it.
		std::string Cell(std::string_view text)
		{
			std::string out;
			for (char c : text)
			{
				if (c == '|')
					out += "\\|";
				else if (c == '\n')
					out += ' ';
				else
					out += c;
			}
			return out;
		}

		std::string Code(std::string_view text)
		{
			return text.empty() ? std::string() : "`" + std::string(text) + "`";
		}

		std::string DefaultLabel(std::string_view value)
		{
			std::string v(TrimView(value));
			if (v.size() >= 2 && v.front() == '"' && v.back() == '"')
				return v.substr(1, v.size() - 2);
			// 1.0f -> 1.0, everywhere in the value.
			{
				std::string out;
				for (size_t i = 0; i < v.size(); i++)
					if (!(v[i] == 'f' && i > 0 && (std::isdigit((unsigned char)v[i - 1]) || v[i - 1] == '.')
							&& (i + 1 == v.size() || !std::isalnum((unsigned char)v[i + 1]))))
						out += v[i];
				v = out;
			}
			// A brace initializer reads as a tuple: { 0.0, 1.0 } -> (0.0, 1.0).
			if (v.size() >= 2 && v.front() == '{' && v.back() == '}')
			{
				const std::string inner(TrimView(std::string_view(v).substr(1, v.size() - 2)));
				return inner.empty() ? std::string() : "(" + inner + ")";
			}
			for (const char* prefix : { "glm::dvec3", "glm::vec3", "glm::vec4", "glm::vec2", "glm::quat" })
				if (v.rfind(prefix, 0) == 0)
				{
					v = v.substr(5);
					if (v.rfind("dvec", 0) == 0)
						v.erase(0, 1);
					// vec3(1.0f) / vec3{ 0.0f, 1.0f, 0.0f }: drop the f suffixes.
					std::string out;
					for (size_t i = 0; i < v.size(); i++)
						if (!(v[i] == 'f' && i > 0 && (std::isdigit((unsigned char)v[i - 1]) || v[i - 1] == '.')))
							out += v[i];
					return out;
				}
			// An enum value (PhysicsMotion::Dynamic): the value's name.
			if (const size_t colon = v.rfind("::"); colon != std::string::npos && v.find('(') == std::string::npos
				&& v.find('{') == std::string::npos)
				return v.substr(colon + 2);
			if (v == "{}")
				return {};
			return v;
		}

		std::string RangeLabel(std::string_view range)
		{
			std::string out;
			const size_t dots = range.find("..");
			if (dots == std::string_view::npos)
				return std::string(range);
			return DefaultLabel(range.substr(0, dots)) + " to " + DefaultLabel(range.substr(dots + 2));
		}
	}

	std::string TypeLabel(std::string_view cppType)
	{
		std::string t(TrimView(cppType));
		static const std::pair<const char*, const char*> kNames[] = {
			{ "glm::dvec3", "vec3" }, { "glm::vec3", "vec3" }, { "glm::vec2", "vec2" }, { "glm::vec4", "vec4" },
			{ "glm::quat", "quat" }, { "glm::mat4", "mat4" }, { "std::string", "string" }, { "bool", "boolean" },
			{ "float", "number" }, { "double", "number" }, { "int", "integer" }, { "int32_t", "integer" },
			{ "uint32_t", "integer" }, { "uint64_t", "integer" }, { "int64_t", "integer" }, { "uint8_t", "integer" },
			{ "uint16_t", "integer" }, { "size_t", "integer" }, { "TinyEngine::AssetID", "asset id" }, { "AssetID", "asset id" },
		};
		for (const auto& [from, to] : kNames)
			if (t == from)
				return to;
		if (t.rfind("AssetRef<", 0) == 0 && t.back() == '>')
			return t.substr(9, t.size() - 10) + " asset";
		if (t.rfind("std::vector<", 0) == 0 && t.back() == '>')
			return "list of " + TypeLabel(std::string_view(t).substr(12, t.size() - 13));
		if (const size_t colon = t.rfind("::"); colon != std::string::npos)
			t = t.substr(colon + 2);
		return StripComponent(t);
	}

	std::string ChordLabel(std::string_view expression)
	{
		std::string e(expression);
		if (e.find("NoChord") != std::string::npos || e.empty())
			return {};
		std::string key;
		if (const size_t k = e.find("TE_KEY_"); k != std::string::npos)
		{
			size_t end = k + 7;
			while (end < e.size() && (std::isalnum((unsigned char)e[end]) || e[end] == '_'))
				end++;
			key = e.substr(k + 7, end - k - 7);
			static const std::pair<const char*, const char*> kKeys[] = {
				{ "ESCAPE", "Escape" }, { "DELETE", "Delete" }, { "LEFT", "Left" }, { "RIGHT", "Right" }, { "UP", "Up" },
				{ "DOWN", "Down" }, { "ENTER", "Enter" }, { "TAB", "Tab" }, { "SPACE", "Space" }, { "BACKSPACE", "Backspace" },
				{ "HOME", "Home" }, { "END", "End" }, { "PAGE_UP", "Page Up" }, { "PAGE_DOWN", "Page Down" },
			};
			for (const auto& [from, to] : kKeys)
				if (key == from)
					key = to;
		}
		std::string out;
		if (e.find("ModCtrl") != std::string::npos)
			out += "Ctrl+";
		if (e.find("ModShift") != std::string::npos)
			out += "Shift+";
		if (e.find("ModAlt") != std::string::npos)
			out += "Alt+";
		return out + key;
	}

	std::string DisplayName(const Entry& e)
	{
		if (e.Kind == "type")
			return HasFlag(e, "Component") ? StripComponent(e.Name) : e.Name;
		if (e.Kind == "member" || e.Kind == "enumerator" || e.Kind == "field" || e.Kind == "signal" || e.Kind == "method")
			return ShortName(e.Name);
		return e.Name;
	}

	std::string KindLabel(const Entry& e)
	{
		if (e.Kind == "type")
			return HasFlag(e, "Component") ? "Component" : "Type";
		static const std::pair<const char*, const char*> kLabels[] = {
			{ "member", "Property" }, { "enum", "Enumeration" }, { "enumerator", "Value" }, { "script", "Script function" },
			{ "cvar", "Console variable" }, { "cmd", "Console command" }, { "shortcut", "Shortcut" }, { "setting", "Setting" },
			{ "action", "Input action" }, { "page", "Manual" }, { "class", "Script class" }, { "field", "Script property" },
			{ "method", "Script method" }, { "signal", "Signal" }, { "asset", "Asset type" }, { "scripttype", "Script type" },
		};
		for (const auto& [kind, label] : kLabels)
			if (e.Kind == kind)
				return label;
		return e.Kind;
	}

	std::string PageMarkdown(const Entry& e, const Database& db, std::string_view live)
	{
		std::string md;
		const std::string title = DisplayName(e);
		md += "# " + title + "\n\n";
		if (e.Kind == "page")
		{
			md += e.Body + "\n";
			return md;
		}
		// The kind line: the kind, the owner, the flags that change what a
		// user may do with it.
		std::string kind = "*" + KindLabel(e) + "*";
		if (e.Kind == "member" || e.Kind == "enumerator" || e.Kind == "field" || e.Kind == "signal" || e.Kind == "method")
		{
			const std::string owner = e.Name.substr(0, e.Name.rfind('.'));
			const std::string ownerId = (e.Kind == "enumerator" ? "enum:" : e.Kind == "member" ? "type:" : "class:") + owner;
			if (db.Find(ownerId))
				kind += " of [[" + ownerId + "]]";
		}
		std::vector<std::string> tags;
		for (const char* flag : { "Replicated", "Sim", "Presentation", "ReadOnly", "Transient" })
			if (HasFlag(e, flag))
				tags.push_back(flag);
		if (HasFlag(e, "Script") && e.Kind == "member")
			tags.push_back("scriptable");
		for (const std::string& tag : tags)
			kind += " · " + tag;
		md += kind + "\n\n";
		if (!e.Deprecated.empty())
			md += "> [!WARNING]\n> Deprecated: " + e.Deprecated + "\n\n";
		if (!e.Signature.empty() && (e.Kind == "cmd" || e.Kind == "script" || e.Kind == "method"))
			md += "```" + std::string(e.Kind == "cmd" ? "" : "luau") + "\n" + e.Signature + "\n```\n\n";
		if (!e.Brief.empty())
			md += e.Brief + "\n\n";
		else if (e.Body.empty())
			md += "*No description yet.*\n\n";
		if (!e.Body.empty())
			md += e.Body + "\n\n";

		// The entry's own facts.
		std::vector<std::pair<std::string, std::string>> facts;
		if (!e.Type.empty())
			facts.push_back({ "Type", Code(TypeLabel(e.Type)) });
		if (e.Kind == "shortcut")
		{
			const std::string chord = ChordLabel(e.Default);
			facts.push_back({ "Default chord", chord.empty() ? "none" : Code(chord) });
			if (!e.Flags.empty())
				facts.push_back({ "Where", Cell(e.Flags.front()) });
		}
		else if (!e.Default.empty() && e.Kind != "enumerator")
			facts.push_back({ "Default", Code(DefaultLabel(e.Default)) });
		if (!e.Range.empty())
			facts.push_back({ "Range", RangeLabel(e.Range) });
		if (e.Kind == "member" && HasFlag(e, "Script"))
		{
			const std::string owner = e.Name.substr(0, e.Name.rfind('.'));
			facts.push_back({ "In scripts", Code(StripComponent(owner) + "." + ShortName(e.Name)) });
		}
		if (e.Kind == "cvar")
			for (const std::string& f : e.Flags)
				if (f.rfind("Scope_", 0) == 0)
					facts.push_back({ "Scope", f.substr(6) });
		if (!facts.empty() || !live.empty())
		{
			md += "| | |\n|---|---|\n";
			for (const auto& [k, v] : facts)
				md += "| " + k + " | " + v + " |\n";
			if (!live.empty())
				md += std::string(live);
			md += "\n";
		}

		// A type's properties, an enum's values, a class's members.
		if (e.Kind == "type" || e.Kind == "enum" || e.Kind == "class" || e.Kind == "scripttype")
		{
			const std::vector<const Entry*> children = db.Children(e.Name);
			std::vector<const Entry*> props, state, functions, values, signals;
			for (const Entry* c : children)
			{
				// A script class's plain fields are its own state: listed
				// only when documented, after the @export properties.
				if (c->Kind == "member" || (c->Kind == "field" && HasFlag(*c, "Export")))
					props.push_back(c);
				else if (c->Kind == "field" && !c->Brief.empty())
					state.push_back(c);
				else if (c->Kind == "script" || c->Kind == "method")
					functions.push_back(c);
				else if (c->Kind == "enumerator")
					values.push_back(c);
				else if (c->Kind == "signal")
					signals.push_back(c);
			}
			if (!props.empty())
			{
				md += "## Properties\n\n| Name | Type | Default | Description |\n|---|---|---|---|\n";
				for (const Entry* c : props)
					md += "| [[" + c->Id + "|" + DisplayName(*c) + "]] | " + Code(TypeLabel(c->Type)) + " | " + Code(Cell(DefaultLabel(c->Default))) + " | "
						+ Cell(c->Brief) + " |\n";
				md += "\n";
			}
			if (!state.empty())
			{
				md += "## Fields\n\n| Name | Type | Description |\n|---|---|---|\n";
				for (const Entry* c : state)
					md += "| [[" + c->Id + "|" + DisplayName(*c) + "]] | " + Code(TypeLabel(c->Type)) + " | " + Cell(c->Brief) + " |\n";
				md += "\n";
			}
			if (!functions.empty())
			{
				md += "## Functions\n\n| Name | Description |\n|---|---|\n";
				for (const Entry* c : functions)
					md += "| [[" + c->Id + "|" + ShortName(c->Name) + "]] | " + Cell(c->Brief) + " |\n";
				md += "\n";
			}
			if (!signals.empty())
			{
				md += "## Signals\n\n| Name | Description |\n|---|---|\n";
				for (const Entry* c : signals)
					md += "| [[" + c->Id + "|" + DisplayName(*c) + "]] | " + Cell(c->Brief) + " |\n";
				md += "\n";
			}
			if (!values.empty())
			{
				md += "## Values\n\n| Name | Value | Description |\n|---|---|---|\n";
				for (const Entry* c : values)
					md += "| " + DisplayName(*c) + " | " + Code(c->Default) + " | " + Cell(c->Brief) + " |\n";
				md += "\n";
			}
		}
		// A member whose type is a documented enum shows its values.
		if (e.Kind == "member" && !e.Type.empty())
		{
			const std::string enumName = TypeLabel(e.Type);
			if (const Entry* en = db.Find("enum:" + enumName))
			{
				md += "## Values\n\n| Name | Description |\n|---|---|\n";
				for (const Entry* c : db.Children(en->Name))
					md += "| " + DisplayName(*c) + " | " + Cell(c->Brief) + " |\n";
				md += "\n";
			}
		}
		if (!e.SeeAlso.empty())
		{
			md += "## See also\n\n";
			for (const std::string& see : e.SeeAlso)
				md += "- [[" + see + "]]\n";
			md += "\n";
		}
		return md;
	}

	std::span<const IndexPage> IndexPages()
	{
		static constexpr IndexPage kPages[] = {
			{ "index:components", "Components" },
			{ "index:script", "Script API" },
			{ "index:classes", "Script classes" },
			{ "index:types", "Types and enumerations" },
			{ "index:cvars", "Console variables" },
			{ "index:commands", "Console commands" },
			{ "index:shortcuts", "Editor shortcuts" },
		};
		return kPages;
	}

	std::string IndexMarkdown(std::string_view id, const Database& db)
	{
		const IndexPage* page = nullptr;
		for (const IndexPage& p : IndexPages())
			if (p.Id == id)
				page = &p;
		if (!page)
			return {};
		std::vector<const Entry*> rows;
		auto pick = [&](auto&& keep) {
			for (const Entry& e : db.All())
				if (keep(e))
					rows.push_back(&e);
			std::stable_sort(rows.begin(), rows.end(), [](const Entry* a, const Entry* b) { return DisplayName(*a) < DisplayName(*b); });
		};
		std::string md = "# " + std::string(page->Title) + "\n\n";
		auto table = [&](const std::string& heading) {
			if (!heading.empty())
				md += "## " + heading + "\n\n";
			md += "| Name | Description |\n|---|---|\n";
			for (const Entry* e : rows)
				md += "| [[" + e->Id + "|" + DisplayName(*e) + "]] | " + Cell(e->Brief) + " |\n";
			md += "\n";
		};
		if (id == "index:components")
		{
			md += "Every component an entity can have. Add one in the Inspector with Add Component.\n\n";
			pick([](const Entry& e) { return e.Kind == "type" && HasFlag(e, "Component"); });
			table({});
		}
		else if (id == "index:types")
		{
			pick([](const Entry& e) { return e.Kind == "type" && !HasFlag(e, "Component"); });
			table("Types");
			rows.clear();
			pick([](const Entry& e) { return e.Kind == "enum"; });
			table("Enumerations");
		}
		else if (id == "index:script")
		{
			md += "What a script can call: the value types, the World and Entity functions, and the components' script members.\n\n";
			pick([](const Entry& e) { return e.Kind == "scripttype"; });
			if (!rows.empty())
				table("Types");
			rows.clear();
			pick([](const Entry& e) { return e.Kind == "script" && e.Name.find('.') == std::string::npos; });
			if (!rows.empty())
				table("Functions");
			rows.clear();
			pick([](const Entry& e) { return e.Kind == "type" && HasFlag(e, "Component"); });
			table("Components");
		}
		else if (id == "index:classes")
		{
			md += "The script classes of the project's content.\n\n";
			pick([](const Entry& e) { return e.Kind == "class"; });
			table({});
		}
		else if (id == "index:cvars")
		{
			md += "Console variables tune the engine. Set one with `cvar.set <name> <value>` in the Console, "
				  "`--cvar name=value` on the command line, or the Cvars panel.\n\n";
			pick([](const Entry& e) { return e.Kind == "cvar"; });
			std::stable_sort(rows.begin(), rows.end(), [](const Entry* a, const Entry* b) { return a->Name < b->Name; });
			std::string group = "\x01";
			for (const Entry* e : rows)
			{
				const std::string prefix = e->Name.substr(0, e->Name.find('.'));
				if (prefix != group)
				{
					group = prefix;
					md += "\n## " + prefix + "\n\n| Name | Default | Description |\n|---|---|---|\n";
				}
				md += "| [[" + e->Id + "|" + e->Name + "]] | " + Code(Cell(DefaultLabel(e->Default))) + " | " + Cell(e->Brief) + " |\n";
			}
			md += "\n";
		}
		else if (id == "index:commands")
		{
			md += "Type a command in the Console; `help <name>` shows its page there.\n\n";
			pick([](const Entry& e) { return e.Kind == "cmd"; });
			md += "| Command | Description |\n|---|---|\n";
			for (const Entry* e : rows)
				md += "| [[" + e->Id + "|" + Cell(e->Signature.empty() ? e->Name : e->Signature) + "]] | " + Cell(e->Brief) + " |\n";
			md += "\n";
		}
		else if (id == "index:shortcuts")
		{
			md += "Rebind any of them in the Shortcuts settings.\n\n";
			pick([](const Entry& e) { return e.Kind == "shortcut"; });
			std::stable_sort(rows.begin(), rows.end(), [](const Entry* a, const Entry* b) {
				const std::string ga = a->Flags.empty() ? "" : a->Flags.front(), gb = b->Flags.empty() ? "" : b->Flags.front();
				return ga < gb;
			});
			md += "| Where | Shortcut | Chord | Description |\n|---|---|---|---|\n";
			for (const Entry* e : rows)
			{
				const std::string chord = ChordLabel(e->Default);
				md += "| " + Cell(e->Flags.empty() ? "" : e->Flags.front()) + " | [[" + e->Id + "|" + e->Name + "]] | " + (chord.empty() ? "-" : Code(chord))
					+ " | " + Cell(e->Brief) + " |\n";
			}
			md += "\n";
		}
		return md;
	}

	std::string SitePath(std::string_view id)
	{
		if (id.empty() || id == "home")
			return "index.html";
		const size_t colon = id.find(':');
		if (colon == std::string_view::npos)
			return "index.html";
		std::string kind(id.substr(0, colon));
		std::string name(id.substr(colon + 1));
		if (kind == "page")
			kind = "manual";
		// A file name keeps letters, digits, '.', '-', '_' and '/' (a page's folders).
		for (char& c : name)
			if (!std::isalnum((unsigned char)c) && c != '.' && c != '-' && c != '_' && !(c == '/' && kind == "manual"))
				c = '_';
		return kind + "/" + name + ".html";
	}

	std::string HomeMarkdown(const Database& db, const std::vector<Section>& sections, std::string_view intro)
	{
		std::string md = "# TinyEngine documentation\n\n" + std::string(intro) + "\n\n";
		for (const Section& section : sections)
		{
			const std::vector<const Entry*> pages = SectionPages(db, section.Id);
			if (pages.empty())
				continue;
			md += "## " + section.Title + "\n\n";
			for (const Entry* page : pages)
				md += "- [[" + page->Id + "]]" + (page->Brief.empty() ? "" : " - " + page->Brief) + "\n";
			md += "\n";
		}
		md += "## Reference\n\n";
		for (const IndexPage& page : IndexPages())
			md += "- [[" + std::string(page.Id) + "]]\n";
		return md;
	}

	std::vector<const Entry*> SectionPages(const Database& db, std::string_view sectionId)
	{
		std::vector<const Entry*> out;
		for (const Entry& e : db.All())
			if (e.Kind == "page" && e.Section == sectionId)
				out.push_back(&e);
		std::stable_sort(out.begin(), out.end(), [](const Entry* a, const Entry* b) {
			return a->Order != b->Order ? a->Order < b->Order : a->Name < b->Name;
		});
		return out;
	}

} // namespace assetio::doc
