#include "assetio/DocModel.h"

#include "rapidjson/document.h"
#include "rapidjson/prettywriter.h"
#include "rapidjson/stringbuffer.h"

#include <algorithm>
#include <cctype>
#include <unordered_map>

namespace assetio::doc {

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
		has("_PLAN");
		has("FOUND_BUGS");
		has("\xC2\xA7"); // §
		has("XHOOK");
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

	std::string WriteEntriesJson(const std::vector<Entry>& entries)
	{
		rapidjson::StringBuffer buffer;
		rapidjson::PrettyWriter<rapidjson::StringBuffer> writer(buffer);
		writer.SetIndent(' ', 1);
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
		writer.Key("schema");
		writer.Int(1);
		writer.Key("entries");
		writer.StartArray();
		for (const Entry& e : entries)
		{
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
			writer.EndObject();
		}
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
		for (const auto& v : doc["entries"].GetArray())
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
			if (e.Id.empty())
			{
				error = "an entry without an id";
				return false;
			}
			out.push_back(std::move(e));
		}
		return true;
	}

	void Database::Add(std::vector<Entry> entries)
	{
		for (Entry& e : entries)
		{
			if (Find(e.Id))
			{
				m_Duplicates.push_back(e.Id);
				continue;
			}
			m_Entries.push_back(std::move(e));
		}
	}

	const Entry* Database::Find(std::string_view id) const
	{
		for (const Entry& e : m_Entries)
			if (e.Id == id)
				return &e;
		return nullptr;
	}

} // namespace assetio::doc
