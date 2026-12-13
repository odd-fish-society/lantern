// The comment reader and the JSON forms: a fragment's entries, a database
// file (its project, sections, vocabulary and entries), a sections file.

#include "Internal.h"

#include "lantern/Markdown.h"

#include <algorithm>
#include <cctype>
#include <unordered_map>

namespace lantern::doc {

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
			// Code and doc links are not prose: a '.' inside them ends nothing.
			if (c == '`')
			{
				size_t run = 0;
				while (i + run < text.size() && text[i + run] == '`')
					run++;
				const size_t close = text.find(std::string(run, '`'), i + run);
				if (close != std::string_view::npos)
				{
					i = close + run - 1;
					continue;
				}
				i += run - 1;
				continue;
			}
			if (c == '[' && i + 1 < text.size() && text[i + 1] == '[')
			{
				if (const size_t close = text.find("]]", i + 2); close != std::string_view::npos)
				{
					i = close + 1;
					continue;
				}
			}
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
		{
			// An example is code: fenced unless its author fenced it.
			std::string code = TrimLines(Join(example, 0, example.size()));
			const std::string_view first = TrimView(code);
			if (first.rfind("```", 0) != 0 && first.rfind("~~~", 0) != 0)
				code = md::CodeFence(code, {});
			out.Body += std::string(out.Body.empty() ? "" : "\n\n") + "**Example**\n\n" + code;
		}
		return out;
	}

	namespace
	{
		using Writer = rapidjson::PrettyWriter<rapidjson::StringBuffer>;

		// 2: a database carries its project, version, commit, the projects its
		// links reach, and its vocabulary. A fragment reads the same in both.
		constexpr int kSchema = 2;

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
			str("image", e.Image);
			str("plugin", e.Plugin);
			str("section", e.Section);
			if (e.Order != 0)
			{
				writer.Key("order");
				writer.Int(e.Order);
			}
			writer.EndObject();
		}

		// The schema a document says it follows: 1 (or none said) is the
		// one this Lantern reads.
		bool CheckSchema(const rapidjson::Document& doc, std::string& error)
		{
			const auto it = doc.FindMember("schema");
			if (it == doc.MemberEnd())
				return true;
			if (!it->value.IsInt() || it->value.GetInt() < 1)
			{
				error = "its schema is not a version number";
				return false;
			}
			if (it->value.GetInt() > kSchema)
			{
				error = "its schema is " + std::to_string(it->value.GetInt()) + ", newer than this Lantern reads (" + std::to_string(kSchema) + ")";
				return false;
			}
			return true;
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
				e.Image = str(v, "image");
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
				if (!s.Description.empty())
				{
					writer.Key("description");
					writer.String(s.Description.c_str(), (rapidjson::SizeType)s.Description.size());
				}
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
				if (v.HasMember("description") && v["description"].IsString())
					s.Description = v["description"].GetString();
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
		writer.Int(kSchema);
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
		if (!CheckSchema(doc, error))
			return false;
		return ReadEntries(doc["entries"], out, error);
	}

	std::string WriteDatabaseJson(const DatabaseFile& db)
	{
		rapidjson::StringBuffer buffer;
		Writer writer(buffer);
		writer.SetIndent(' ', 1);
		auto str = [&](const char* key, const std::string& value) {
			writer.Key(key);
			writer.String(value.c_str(), (rapidjson::SizeType)value.size());
		};
		writer.StartObject();
		writer.Key("schema");
		writer.Int(kSchema);
		if (!db.Project.empty())
			str("project", db.Project);
		if (!db.Version.empty())
			str("version", db.Version);
		if (!db.Commit.empty())
			str("commit", db.Commit);
		str("plugin", db.Plugin);
		str("build", db.Build);
		writer.Key("sections");
		WriteSections(writer, db.Sections);
		if (!db.Reached.empty())
		{
			writer.Key("reached");
			writer.StartArray();
			for (const Reach& r : db.Reached)
			{
				writer.StartObject();
				str("project", r.Project);
				str("version", r.Version);
				writer.EndObject();
			}
			writer.EndArray();
		}
		if (!db.Vocab.Empty())
		{
			writer.Key("vocabulary");
			WriteVocabularyValue(writer, db.Vocab);
		}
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
		if (!CheckSchema(doc, error))
			return false;
		auto str = [&](const char* key) {
			const auto it = doc.FindMember(key);
			return it != doc.MemberEnd() && it->value.IsString() ? std::string(it->value.GetString(), it->value.GetStringLength()) : std::string();
		};
		out.Project = str("project");
		out.Version = str("version");
		out.Commit = str("commit");
		out.Plugin = str("plugin");
		out.Build = str("build");
		if (doc.HasMember("sections") && doc["sections"].IsArray() && !ReadSections(doc["sections"], out.Sections, error))
			return false;
		if (const auto it = doc.FindMember("reached"); it != doc.MemberEnd() && it->value.IsArray())
			for (const auto& r : it->value.GetArray())
				if (r.IsObject() && r.HasMember("project") && r["project"].IsString())
					out.Reached.push_back({ r["project"].GetString(), r.HasMember("version") && r["version"].IsString() ? r["version"].GetString() : "" });
		if (const auto it = doc.FindMember("vocabulary"); it != doc.MemberEnd() && !ReadVocabularyValue(it->value, out.Vocab, error))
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
		for (const std::string& target : md::DocLinks(md::Parse(markdown)))
			out.emplace_back(md::SplitAnchor(target).first);
		return out;
	}

} // namespace lantern::doc
