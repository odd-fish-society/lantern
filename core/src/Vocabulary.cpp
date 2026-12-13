// The vocabulary's JSON form (a database's "vocabulary", a project's
// declaration) and Lantern's general kinds - themselves that JSON, so the
// general kinds are data like any project's.

#include "Internal.h"

namespace lantern::doc {

	namespace {

		using Value = rapidjson::Value;
		using Writer = rapidjson::PrettyWriter<rapidjson::StringBuffer>;

		std::string Str(const Value& v, const char* key, std::string fallback = {})
		{
			const auto it = v.FindMember(key);
			return it != v.MemberEnd() && it->value.IsString() ? std::string(it->value.GetString(), it->value.GetStringLength()) : fallback;
		}

		bool Bool(const Value& v, const char* key)
		{
			const auto it = v.FindMember(key);
			return it != v.MemberEnd() && it->value.IsBool() && it->value.GetBool();
		}

		int Int(const Value& v, const char* key)
		{
			const auto it = v.FindMember(key);
			return it != v.MemberEnd() && it->value.IsInt() ? it->value.GetInt() : 0;
		}

		std::vector<std::string> Strs(const Value& v, const char* key)
		{
			std::vector<std::string> out;
			const auto it = v.FindMember(key);
			if (it != v.MemberEnd() && it->value.IsArray())
				for (const Value& s : it->value.GetArray())
					if (s.IsString())
						out.emplace_back(s.GetString(), s.GetStringLength());
			return out;
		}

		template <typename F>
		void Each(const Value& v, const char* key, F&& f)
		{
			const auto it = v.FindMember(key);
			if (it != v.MemberEnd() && it->value.IsArray())
				for (const Value& item : it->value.GetArray())
					if (item.IsObject())
						f(item);
		}

		std::vector<Select> Selects(const Value& v)
		{
			std::vector<Select> out;
			Each(v, "select", [&](const Value& s) {
				Select sel;
				sel.Kind = Str(s, "kind");
				sel.Flag = Str(s, "flag");
				sel.NoFlag = Str(s, "noFlag");
				sel.Documented = Bool(s, "documented");
				sel.TopLevel = Bool(s, "topLevel");
				out.push_back(std::move(sel));
			});
			return out;
		}

		std::vector<Column> Columns(const Value& v, const char* key = "columns")
		{
			std::vector<Column> out;
			Each(v, key, [&](const Value& c) { out.push_back({ Str(c, "header"), Str(c, "value"), Str(c, "prefix") }); });
			return out;
		}

		std::map<std::string, std::string> StrMap(const Value& v, const char* key)
		{
			std::map<std::string, std::string> out;
			const auto it = v.FindMember(key);
			if (it != v.MemberEnd() && it->value.IsObject())
				for (const auto& m : it->value.GetObject())
					if (m.value.IsString())
						out[m.name.GetString()] = m.value.GetString();
			return out;
		}

		void ReadKind(const Value& v, Kind& k)
		{
			k.Id = Str(v, "id");
			k.Label = Str(v, "label", k.Id);
			k.Folder = Str(v, "folder", k.Id);
			k.Page = Bool(v, "page");
			k.Child = Bool(v, "child");
			k.Owners = Strs(v, "owners");
			k.Short = Bool(v, "short");
			Each(v, "variants", [&](const Value& x) { k.Variants.push_back({ Str(x, "flag"), Str(x, "label"), Str(x, "strip") }); });
			if (const auto it = v.FindMember("signature"); it != v.MemberEnd() && it->value.IsString())
			{
				k.HasSignature = true;
				k.SignatureLanguage = it->value.GetString();
			}
			Each(v, "facts", [&](const Value& f) {
				Fact fact;
				fact.Label = Str(f, "label");
				fact.Value = Str(f, "value");
				fact.Flag = Str(f, "flag");
				fact.Prefix = Str(f, "prefix");
				fact.Always = Bool(f, "always");
				fact.Empty = Str(f, "empty");
				k.Facts.push_back(std::move(fact));
			});
			Each(v, "sections", [&](const Value& s) { k.Sections.push_back({ Str(s, "title"), Selects(s), Columns(s) }); });
			if (const auto it = v.FindMember("typeValues"); it != v.MemberEnd() && it->value.IsObject())
			{
				k.TypeValuesKind = Str(it->value, "kind");
				k.TypeValuesTitle = Str(it->value, "title");
				k.TypeValuesColumns = Columns(it->value);
			}
			k.Search = Int(v, "search");
			if (const auto it = v.FindMember("brief"); it != v.MemberEnd())
			{
				if (it->value.IsString())
					k.Brief = it->value.GetString();
				else if (it->value.IsArray())
				{
					k.Brief = "flags";
					k.BriefFlags = Strs(v, "brief");
				}
			}
		}

		bool ReadInto(const Value& v, Vocabulary& out, std::string& error)
		{
			if (!v.IsObject())
			{
				error = "a vocabulary is an object";
				return false;
			}
			Each(v, "kinds", [&](const Value& k) {
				Kind kind;
				ReadKind(k, kind);
				if (!kind.Id.empty())
					out.Kinds.push_back(std::move(kind));
			});
			Each(v, "tags", [&](const Value& t) { out.Tags.push_back({ Str(t, "flag"), Str(t, "text"), Strs(t, "kinds") }); });
			Each(v, "indexes", [&](const Value& p) {
				IndexPage page;
				page.Id = Str(p, "id");
				page.Title = Str(p, "title", page.Id);
				page.Intro = Str(p, "intro");
				if (const auto listed = p.FindMember("listed"); listed != p.MemberEnd() && listed->value.IsBool())
					page.Listed = listed->value.GetBool();
				Each(p, "blocks", [&](const Value& b) {
					IndexBlock block;
					block.Heading = Str(b, "heading");
					block.Intro = Str(b, "intro");
					block.Layout = Str(b, "layout");
					block.Selects = Selects(b);
					block.Columns = Columns(b);
					block.Sort = Str(b, "sort");
					block.Group = Str(b, "group");
					block.SkipEmpty = Bool(b, "skipEmpty");
					page.Blocks.push_back(std::move(block));
				});
				out.Indexes.push_back(std::move(page));
			});
			if (const auto it = v.FindMember("types"); it != v.MemberEnd() && it->value.IsObject())
			{
				const Value& t = it->value;
				out.Types.Names = StrMap(t, "names");
				Each(t, "templates", [&](const Value& x) { out.Types.Templates.push_back({ Str(x, "prefix"), Str(x, "label"), Bool(x, "recurse") }); });
				out.Types.StripNamespace = Bool(t, "stripNamespace");
				out.Types.StripSuffix = Str(t, "stripSuffix");
			}
			Each(v, "constructors", [&](const Value& c) { out.Constructors.push_back({ Str(c, "prefix"), Str(c, "name") }); });
			if (const auto it = v.FindMember("chords"); it != v.MemberEnd() && it->value.IsObject())
			{
				const Value& c = it->value;
				out.Chord.KeyPrefix = Str(c, "keyPrefix");
				out.Chord.Keys = StrMap(c, "keys");
				Each(c, "modifiers", [&](const Value& m) { out.Chord.Modifiers.push_back({ Str(m, "token"), Str(m, "label") }); });
				out.Chord.None = Str(c, "none");
			}
			return true;
		}

		void Key(Writer& w, const char* key, const std::string& value)
		{
			w.Key(key);
			w.String(value.c_str(), (rapidjson::SizeType)value.size());
		}

		void KeyIf(Writer& w, const char* key, const std::string& value)
		{
			if (!value.empty())
				Key(w, key, value);
		}

		void BoolIf(Writer& w, const char* key, bool value)
		{
			if (value)
			{
				w.Key(key);
				w.Bool(true);
			}
		}

		void StrList(Writer& w, const char* key, const std::vector<std::string>& values)
		{
			if (values.empty())
				return;
			w.Key(key);
			w.StartArray();
			for (const std::string& s : values)
				w.String(s.c_str(), (rapidjson::SizeType)s.size());
			w.EndArray();
		}

		void WriteSelects(Writer& w, const std::vector<Select>& selects)
		{
			if (selects.empty())
				return;
			w.Key("select");
			w.StartArray();
			for (const Select& s : selects)
			{
				w.StartObject();
				KeyIf(w, "kind", s.Kind);
				KeyIf(w, "flag", s.Flag);
				KeyIf(w, "noFlag", s.NoFlag);
				BoolIf(w, "documented", s.Documented);
				BoolIf(w, "topLevel", s.TopLevel);
				w.EndObject();
			}
			w.EndArray();
		}

		void WriteColumns(Writer& w, const std::vector<Column>& columns)
		{
			if (columns.empty())
				return;
			w.Key("columns");
			w.StartArray();
			for (const Column& c : columns)
			{
				w.StartObject();
				Key(w, "header", c.Header);
				Key(w, "value", c.Value);
				KeyIf(w, "prefix", c.Prefix);
				w.EndObject();
			}
			w.EndArray();
		}

		void WriteMap(Writer& w, const char* key, const std::map<std::string, std::string>& map)
		{
			if (map.empty())
				return;
			w.Key(key);
			w.StartObject();
			for (const auto& [k, v] : map)
				Key(w, k.c_str(), v);
			w.EndObject();
		}

		// Lantern's general kinds, for C and C++ libraries, command-line
		// tools and script classes. A project redefines a kind by its id.
		constexpr const char* kGeneral = R"({
"kinds": [
 {"id": "page", "label": "Manual", "folder": "manual", "page": true, "search": 400, "brief": "never"},
 {"id": "module", "label": "Module", "search": 200,
  "sections": [{"title": "Functions", "select": [{"kind": "export"}], "columns": [{"header": "Name", "value": "link-short"}, {"header": "Description", "value": "brief"}]}]},
 {"id": "export", "label": "Function", "child": true, "owners": ["module"], "short": true, "signature": "", "search": 100,
  "facts": [{"label": "Type", "value": "type"}]},
 {"id": "namespace", "label": "Namespace", "search": 100},
 {"id": "type", "label": "Type", "search": 300, "facts": [{"label": "Type", "value": "type"}],
  "sections": [
   {"title": "Members", "select": [{"kind": "member"}, {"kind": "field"}], "columns": [{"header": "Name", "value": "link"}, {"header": "Type", "value": "type"}, {"header": "Description", "value": "brief"}]},
   {"title": "Functions", "select": [{"kind": "method"}, {"kind": "function"}], "columns": [{"header": "Name", "value": "link-short"}, {"header": "Description", "value": "brief"}]},
   {"title": "Values", "select": [{"kind": "enumerator"}], "columns": [{"header": "Name", "value": "name"}, {"header": "Value", "value": "value"}, {"header": "Description", "value": "brief"}]}]},
 {"id": "class", "label": "Class", "search": 300,
  "sections": [
   {"title": "Fields", "select": [{"kind": "field"}], "columns": [{"header": "Name", "value": "link"}, {"header": "Type", "value": "type"}, {"header": "Description", "value": "brief"}]},
   {"title": "Methods", "select": [{"kind": "method"}], "columns": [{"header": "Name", "value": "link-short"}, {"header": "Description", "value": "brief"}]},
   {"title": "Signals", "select": [{"kind": "signal"}], "columns": [{"header": "Name", "value": "link"}, {"header": "Description", "value": "brief"}]}]},
 {"id": "member", "label": "Member", "child": true, "owners": ["type", "class"], "short": true,
  "facts": [{"label": "Type", "value": "type"}, {"label": "Default", "value": "default"}, {"label": "Range", "value": "range"}]},
 {"id": "field", "label": "Field", "child": true, "owners": ["class", "type"], "short": true,
  "facts": [{"label": "Type", "value": "type"}, {"label": "Default", "value": "default"}]},
 {"id": "method", "label": "Method", "child": true, "owners": ["type", "class"], "short": true, "signature": "", "search": 50},
 {"id": "signal", "label": "Signal", "child": true, "owners": ["class", "type"], "short": true, "signature": ""},
 {"id": "function", "label": "Function", "signature": "", "search": 150},
 {"id": "macro", "label": "Macro", "signature": "", "search": 50},
 {"id": "constant", "label": "Constant", "facts": [{"label": "Type", "value": "type"}, {"label": "Value", "value": "default"}]},
 {"id": "enum", "label": "Enumeration", "search": 100,
  "sections": [{"title": "Values", "select": [{"kind": "enumerator"}], "columns": [{"header": "Name", "value": "name"}, {"header": "Value", "value": "value"}, {"header": "Description", "value": "brief"}]}]},
 {"id": "enumerator", "label": "Value", "child": true, "owners": ["enum"], "short": true, "search": -200, "brief": "never"},
 {"id": "command", "label": "Command", "signature": "", "search": 300,
  "sections": [{"title": "Options", "select": [{"kind": "option"}], "columns": [{"header": "Option", "value": "link-signature"}, {"header": "Description", "value": "brief"}]}]},
 {"id": "option", "label": "Option", "child": true, "owners": ["command"], "short": true, "signature": "",
  "facts": [{"label": "Default", "value": "default"}]}
],
"indexes": [
 {"id": "index:types", "title": "Types", "blocks": [
  {"heading": "Types", "select": [{"kind": "type"}], "skipEmpty": true, "columns": [{"header": "Name", "value": "link"}, {"header": "Description", "value": "brief"}]},
  {"heading": "Classes", "select": [{"kind": "class"}], "skipEmpty": true, "columns": [{"header": "Name", "value": "link"}, {"header": "Description", "value": "brief"}]},
  {"heading": "Enumerations", "select": [{"kind": "enum"}], "skipEmpty": true, "columns": [{"header": "Name", "value": "link"}, {"header": "Description", "value": "brief"}]}]},
 {"id": "index:functions", "title": "Functions", "blocks": [
  {"heading": "Functions", "select": [{"kind": "function"}], "skipEmpty": true, "columns": [{"header": "Name", "value": "link"}, {"header": "Description", "value": "brief"}]},
  {"heading": "Macros", "select": [{"kind": "macro"}], "skipEmpty": true, "columns": [{"header": "Name", "value": "link"}, {"header": "Description", "value": "brief"}]},
  {"heading": "Constants", "select": [{"kind": "constant"}], "skipEmpty": true, "columns": [{"header": "Name", "value": "link"}, {"header": "Description", "value": "brief"}]}]},
 {"id": "index:modules", "title": "Modules", "blocks": [
  {"select": [{"kind": "module"}, {"kind": "namespace"}], "columns": [{"header": "Name", "value": "link"}, {"header": "Description", "value": "brief"}]}]},
 {"id": "index:commands", "title": "Commands", "blocks": [
  {"select": [{"kind": "command"}], "columns": [{"header": "Command", "value": "link-signature"}, {"header": "Description", "value": "brief"}]}]}
]
})";

	} // namespace

	const Kind* Vocabulary::FindKind(std::string_view id) const
	{
		for (const Kind& k : Kinds)
			if (k.Id == id)
				return &k;
		return nullptr;
	}

	Vocabulary Vocabulary::General()
	{
		Vocabulary v;
		std::string error;
		ReadVocabularyJson(kGeneral, v, error);
		return v;
	}

	bool ReadVocabularyJson(std::string_view json, Vocabulary& out, std::string& error)
	{
		rapidjson::Document doc;
		doc.Parse(json.data(), json.size());
		if (doc.HasParseError())
		{
			error = "the vocabulary is not JSON";
			return false;
		}
		return ReadInto(doc, out, error);
	}

	bool ReadVocabularyValue(const rapidjson::Value& value, Vocabulary& out, std::string& error) { return ReadInto(value, out, error); }

	void WriteVocabularyValue(rapidjson::PrettyWriter<rapidjson::StringBuffer>& w, const Vocabulary& v)
	{
		w.StartObject();
		w.Key("kinds");
		w.StartArray();
		for (const Kind& k : v.Kinds)
		{
			w.StartObject();
			Key(w, "id", k.Id);
			Key(w, "label", k.Label);
			if (k.Folder != k.Id)
				Key(w, "folder", k.Folder);
			BoolIf(w, "page", k.Page);
			BoolIf(w, "child", k.Child);
			StrList(w, "owners", k.Owners);
			BoolIf(w, "short", k.Short);
			if (!k.Variants.empty())
			{
				w.Key("variants");
				w.StartArray();
				for (const Variant& x : k.Variants)
				{
					w.StartObject();
					Key(w, "flag", x.Flag);
					KeyIf(w, "label", x.Label);
					KeyIf(w, "strip", x.Strip);
					w.EndObject();
				}
				w.EndArray();
			}
			if (k.HasSignature)
				Key(w, "signature", k.SignatureLanguage);
			if (!k.Facts.empty())
			{
				w.Key("facts");
				w.StartArray();
				for (const Fact& f : k.Facts)
				{
					w.StartObject();
					Key(w, "label", f.Label);
					Key(w, "value", f.Value);
					KeyIf(w, "flag", f.Flag);
					KeyIf(w, "prefix", f.Prefix);
					BoolIf(w, "always", f.Always);
					KeyIf(w, "empty", f.Empty);
					w.EndObject();
				}
				w.EndArray();
			}
			if (!k.Sections.empty())
			{
				w.Key("sections");
				w.StartArray();
				for (const ChildSection& s : k.Sections)
				{
					w.StartObject();
					Key(w, "title", s.Title);
					WriteSelects(w, s.Selects);
					WriteColumns(w, s.Columns);
					w.EndObject();
				}
				w.EndArray();
			}
			if (!k.TypeValuesKind.empty())
			{
				w.Key("typeValues");
				w.StartObject();
				Key(w, "kind", k.TypeValuesKind);
				Key(w, "title", k.TypeValuesTitle);
				WriteColumns(w, k.TypeValuesColumns);
				w.EndObject();
			}
			if (k.Search != 0)
			{
				w.Key("search");
				w.Int(k.Search);
			}
			if (k.Brief == "flags")
				StrList(w, "brief", k.BriefFlags);
			else if (k.Brief != "always")
				Key(w, "brief", k.Brief);
			w.EndObject();
		}
		w.EndArray();
		if (!v.Tags.empty())
		{
			w.Key("tags");
			w.StartArray();
			for (const Tag& t : v.Tags)
			{
				w.StartObject();
				Key(w, "flag", t.Flag);
				KeyIf(w, "text", t.Text);
				StrList(w, "kinds", t.Kinds);
				w.EndObject();
			}
			w.EndArray();
		}
		if (!v.Indexes.empty())
		{
			w.Key("indexes");
			w.StartArray();
			for (const IndexPage& p : v.Indexes)
			{
				w.StartObject();
				Key(w, "id", p.Id);
				Key(w, "title", p.Title);
				KeyIf(w, "intro", p.Intro);
				if (!p.Listed)
				{
					w.Key("listed");
					w.Bool(false);
				}
				w.Key("blocks");
				w.StartArray();
				for (const IndexBlock& b : p.Blocks)
				{
					w.StartObject();
					KeyIf(w, "heading", b.Heading);
					KeyIf(w, "intro", b.Intro);
					KeyIf(w, "layout", b.Layout);
					WriteSelects(w, b.Selects);
					WriteColumns(w, b.Columns);
					KeyIf(w, "sort", b.Sort);
					KeyIf(w, "group", b.Group);
					BoolIf(w, "skipEmpty", b.SkipEmpty);
					w.EndObject();
				}
				w.EndArray();
				w.EndObject();
			}
			w.EndArray();
		}
		if (!v.Types.Names.empty() || !v.Types.Templates.empty() || v.Types.StripNamespace || !v.Types.StripSuffix.empty())
		{
			w.Key("types");
			w.StartObject();
			WriteMap(w, "names", v.Types.Names);
			if (!v.Types.Templates.empty())
			{
				w.Key("templates");
				w.StartArray();
				for (const auto& t : v.Types.Templates)
				{
					w.StartObject();
					Key(w, "prefix", t.Prefix);
					Key(w, "label", t.Label);
					BoolIf(w, "recurse", t.Recurse);
					w.EndObject();
				}
				w.EndArray();
			}
			BoolIf(w, "stripNamespace", v.Types.StripNamespace);
			KeyIf(w, "stripSuffix", v.Types.StripSuffix);
			w.EndObject();
		}
		if (!v.Constructors.empty())
		{
			w.Key("constructors");
			w.StartArray();
			for (const auto& [prefix, name] : v.Constructors)
			{
				w.StartObject();
				Key(w, "prefix", prefix);
				Key(w, "name", name);
				w.EndObject();
			}
			w.EndArray();
		}
		if (!v.Chord.KeyPrefix.empty() || !v.Chord.Modifiers.empty())
		{
			w.Key("chords");
			w.StartObject();
			KeyIf(w, "keyPrefix", v.Chord.KeyPrefix);
			WriteMap(w, "keys", v.Chord.Keys);
			if (!v.Chord.Modifiers.empty())
			{
				w.Key("modifiers");
				w.StartArray();
				for (const auto& [token, label] : v.Chord.Modifiers)
				{
					w.StartObject();
					Key(w, "token", token);
					Key(w, "label", label);
					w.EndObject();
				}
				w.EndArray();
			}
			KeyIf(w, "none", v.Chord.None);
			w.EndObject();
		}
		w.EndObject();
	}

	std::string WriteVocabularyJson(const Vocabulary& vocab)
	{
		rapidjson::StringBuffer buffer;
		Writer writer(buffer);
		writer.SetIndent(' ', 1);
		WriteVocabularyValue(writer, vocab);
		return std::string(buffer.GetString(), buffer.GetSize()) + "\n";
	}

} // namespace lantern::doc
