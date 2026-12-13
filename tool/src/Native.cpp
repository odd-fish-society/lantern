#include "Native.h"

#include "lantern/DocModel.h"
#include "lantern/Html.h"
#include "lantern/Image.h"
#include "lantern/Markdown.h"
#include "lantern/Cpp.h"
#include "lantern/Paradox.h"
#include "lantern/Scripts.h"
#include "lantern/Version.h"

#include "cluau/runtime.h"
#include "lua.h"
#include "lualib.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace lantern::tool {

	namespace {

		// ---- values -------------------------------------------------------

		std::string CheckString(lua_State* L, int index)
		{
			size_t size = 0;
			const char* text = luaL_checklstring(L, index, &size);
			return std::string(text, size);
		}

		void SetString(lua_State* L, const char* key, const std::string& value)
		{
			lua_pushlstring(L, value.data(), value.size());
			lua_setfield(L, -2, key);
		}

		void SetInt(lua_State* L, const char* key, int value)
		{
			lua_pushinteger(L, value);
			lua_setfield(L, -2, key);
		}

		void PushStrings(lua_State* L, const std::vector<std::string>& values)
		{
			lua_createtable(L, (int)values.size(), 0);
			for (size_t i = 0; i < values.size(); i++)
			{
				lua_pushlstring(L, values[i].data(), values[i].size());
				lua_rawseti(L, -2, (int)i + 1);
			}
		}

		std::string FieldString(lua_State* L, int table, const char* key)
		{
			lua_getfield(L, table, key);
			std::string out;
			if (lua_isstring(L, -1))
			{
				size_t size = 0;
				const char* text = lua_tolstring(L, -1, &size);
				out.assign(text, size);
			}
			lua_pop(L, 1);
			return out;
		}

		std::vector<std::string> Strings(lua_State* L, int index)
		{
			std::vector<std::string> out;
			if (!lua_istable(L, index))
				return out;
			const int n = lua_objlen(L, index);
			for (int i = 1; i <= n; i++)
			{
				lua_rawgeti(L, index, i);
				if (lua_isstring(L, -1))
				{
					size_t size = 0;
					const char* text = lua_tolstring(L, -1, &size);
					out.emplace_back(text, size);
				}
				lua_pop(L, 1);
			}
			return out;
		}

		std::vector<std::string> FieldStrings(lua_State* L, int table, const char* key)
		{
			lua_getfield(L, table, key);
			std::vector<std::string> out = Strings(L, lua_gettop(L));
			lua_pop(L, 1);
			return out;
		}

		void PushEntry(lua_State* L, const doc::Entry& e)
		{
			lua_createtable(L, 0, 16);
			SetString(L, "id", e.Id);
			auto opt = [&](const char* key, const std::string& value) {
				if (!value.empty())
					SetString(L, key, value);
			};
			opt("kind", e.Kind);
			opt("name", e.Name);
			opt("brief", e.Brief);
			opt("body", e.Body);
			opt("signature", e.Signature);
			opt("type", e.Type);
			opt("default", e.Default);
			opt("range", e.Range);
			PushStrings(L, e.Flags);
			lua_setfield(L, -2, "flags");
			PushStrings(L, e.SeeAlso);
			lua_setfield(L, -2, "seeAlso");
			opt("deprecated", e.Deprecated);
			opt("source", e.Source);
			opt("image", e.Image);
			opt("plugin", e.Plugin);
			opt("section", e.Section);
			if (e.Order != 0)
				SetInt(L, "order", e.Order);
			opt("project", e.Project);
		}

		doc::Entry ToEntry(lua_State* L, int index)
		{
			if (!lua_istable(L, index))
				luaL_error(L, "an entry is a table");
			doc::Entry e;
			e.Id = FieldString(L, index, "id");
			if (e.Id.empty())
				luaL_error(L, "an entry without an id");
			e.Kind = FieldString(L, index, "kind");
			e.Name = FieldString(L, index, "name");
			e.Brief = FieldString(L, index, "brief");
			e.Body = FieldString(L, index, "body");
			e.Signature = FieldString(L, index, "signature");
			e.Type = FieldString(L, index, "type");
			e.Default = FieldString(L, index, "default");
			e.Range = FieldString(L, index, "range");
			e.Flags = FieldStrings(L, index, "flags");
			e.SeeAlso = FieldStrings(L, index, "seeAlso");
			e.Deprecated = FieldString(L, index, "deprecated");
			e.Source = FieldString(L, index, "source");
			e.Image = FieldString(L, index, "image");
			e.Plugin = FieldString(L, index, "plugin");
			e.Section = FieldString(L, index, "section");
			lua_getfield(L, index, "order");
			if (lua_isnumber(L, -1))
				e.Order = (int)lua_tointeger(L, -1);
			lua_pop(L, 1);
			return e;
		}

		std::vector<doc::Entry> ToEntries(lua_State* L, int index)
		{
			luaL_checktype(L, index, LUA_TTABLE);
			std::vector<doc::Entry> out;
			const int n = lua_objlen(L, index);
			out.reserve((size_t)n);
			for (int i = 1; i <= n; i++)
			{
				lua_rawgeti(L, index, i);
				out.push_back(ToEntry(L, lua_gettop(L)));
				lua_pop(L, 1);
			}
			return out;
		}

		void PushEntries(lua_State* L, const std::vector<doc::Entry>& entries)
		{
			lua_createtable(L, (int)entries.size(), 0);
			for (size_t i = 0; i < entries.size(); i++)
			{
				PushEntry(L, entries[i]);
				lua_rawseti(L, -2, (int)i + 1);
			}
		}

		void PushEntryPointers(lua_State* L, const std::vector<const doc::Entry*>& entries)
		{
			lua_createtable(L, (int)entries.size(), 0);
			for (size_t i = 0; i < entries.size(); i++)
			{
				PushEntry(L, *entries[i]);
				lua_rawseti(L, -2, (int)i + 1);
			}
		}

		void PushSections(lua_State* L, const std::vector<doc::Section>& sections)
		{
			lua_createtable(L, (int)sections.size(), 0);
			for (size_t i = 0; i < sections.size(); i++)
			{
				lua_createtable(L, 0, 4);
				SetString(L, "id", sections[i].Id);
				SetString(L, "title", sections[i].Title);
				SetInt(L, "order", sections[i].Order);
				if (!sections[i].Description.empty())
					SetString(L, "description", sections[i].Description);
				lua_rawseti(L, -2, (int)i + 1);
			}
		}

		std::vector<doc::Section> ToSections(lua_State* L, int index)
		{
			std::vector<doc::Section> out;
			if (!lua_istable(L, index))
				return out;
			const int n = lua_objlen(L, index);
			for (int i = 1; i <= n; i++)
			{
				lua_rawgeti(L, index, i);
				const int t = lua_gettop(L);
				doc::Section s;
				s.Id = FieldString(L, t, "id");
				s.Title = FieldString(L, t, "title");
				s.Description = FieldString(L, t, "description");
				lua_getfield(L, t, "order");
				s.Order = lua_isnumber(L, -1) ? (int)lua_tointeger(L, -1) : (int)out.size();
				lua_pop(L, 2);
				out.push_back(std::move(s));
			}
			return out;
		}

		// ---- the JSON forms and the comment reader -------------------------

		int ReadEntries(lua_State* L)
		{
			const std::string json = CheckString(L, 1);
			std::vector<doc::Entry> entries;
			std::string error;
			if (!doc::ReadEntriesJson(json, entries, error))
				luaL_error(L, "%s", error.c_str());
			PushEntries(L, entries);
			return 1;
		}

		int WriteEntries(lua_State* L)
		{
			const std::string json = doc::WriteEntriesJson(ToEntries(L, 1));
			lua_pushlstring(L, json.data(), json.size());
			return 1;
		}

		int ReadDatabase(lua_State* L)
		{
			const std::string json = CheckString(L, 1);
			doc::DatabaseFile db;
			std::string error;
			if (!doc::ReadDatabaseJson(json, db, error))
				luaL_error(L, "%s", error.c_str());
			lua_createtable(L, 0, 9);
			SetString(L, "project", db.Project);
			SetString(L, "version", db.Version);
			SetString(L, "commit", db.Commit);
			SetString(L, "plugin", db.Plugin);
			SetString(L, "build", db.Build);
			if (!db.Vocab.Empty())
				SetString(L, "vocabulary", doc::WriteVocabularyJson(db.Vocab));
			lua_createtable(L, (int)db.Reached.size(), 0);
			for (size_t i = 0; i < db.Reached.size(); i++)
			{
				lua_createtable(L, 0, 2);
				SetString(L, "project", db.Reached[i].Project);
				SetString(L, "version", db.Reached[i].Version);
				lua_rawseti(L, -2, (int)i + 1);
			}
			lua_setfield(L, -2, "reached");
			PushSections(L, db.Sections);
			lua_setfield(L, -2, "sections");
			PushEntries(L, db.Entries);
			lua_setfield(L, -2, "entries");
			return 1;
		}

		int WriteDatabase(lua_State* L)
		{
			luaL_checktype(L, 1, LUA_TTABLE);
			doc::DatabaseFile db;
			db.Project = FieldString(L, 1, "project");
			db.Version = FieldString(L, 1, "version");
			db.Commit = FieldString(L, 1, "commit");
			db.Plugin = FieldString(L, 1, "plugin");
			db.Build = FieldString(L, 1, "build");
			if (const std::string vocab = FieldString(L, 1, "vocabulary"); !vocab.empty())
			{
				std::string error;
				if (!doc::ReadVocabularyJson(vocab, db.Vocab, error))
					luaL_error(L, "the vocabulary: %s", error.c_str());
			}
			lua_getfield(L, 1, "reached");
			if (lua_istable(L, -1))
			{
				const int t = lua_gettop(L);
				const int n = lua_objlen(L, t);
				for (int i = 1; i <= n; i++)
				{
					lua_rawgeti(L, t, i);
					db.Reached.push_back({ FieldString(L, lua_gettop(L), "project"), FieldString(L, lua_gettop(L), "version") });
					lua_pop(L, 1);
				}
			}
			lua_pop(L, 1);
			lua_getfield(L, 1, "sections");
			db.Sections = ToSections(L, lua_gettop(L));
			lua_pop(L, 1);
			lua_getfield(L, 1, "entries");
			if (lua_istable(L, -1))
				db.Entries = ToEntries(L, lua_gettop(L));
			lua_pop(L, 1);
			const std::string json = doc::WriteDatabaseJson(db);
			lua_pushlstring(L, json.data(), json.size());
			return 1;
		}

		int ReadSections(lua_State* L)
		{
			const std::string json = CheckString(L, 1);
			std::vector<doc::Section> sections;
			std::string error;
			if (!doc::ReadSectionsJson(json, sections, error))
				luaL_error(L, "%s", error.c_str());
			PushSections(L, sections);
			return 1;
		}

		int FirstSentence(lua_State* L)
		{
			const std::string out = doc::FirstSentence(CheckString(L, 1));
			lua_pushlstring(L, out.data(), out.size());
			return 1;
		}

		int ParseComment(lua_State* L)
		{
			luaL_checktype(L, 1, LUA_TTABLE);
			const doc::Comment c = doc::ParseComment(Strings(L, 1));
			lua_createtable(L, 0, 4);
			SetString(L, "brief", c.Brief);
			SetString(L, "body", c.Body);
			PushStrings(L, c.SeeAlso);
			lua_setfield(L, -2, "seeAlso");
			SetString(L, "deprecated", c.Deprecated);
			return 1;
		}

		// userDocLines(lines, line): the `///` doc of the declaration on
		// `line` (1-based).
		int UserDocLines(lua_State* L)
		{
			luaL_checktype(L, 1, LUA_TTABLE);
			const int line = luaL_checkinteger(L, 2);
			PushStrings(L, doc::UserDocLines(Strings(L, 1), line > 0 ? (size_t)(line - 1) : 0));
			return 1;
		}

		int LinkIds(lua_State* L)
		{
			PushStrings(L, doc::LinkIds(CheckString(L, 1)));
			return 1;
		}

		// analyze(markdown): what a checker wants of a text without
		// rendering it - the parser's diagnostics, the doc links (with the
		// line of the block that holds each) and the outline.
		int Analyze(lua_State* L)
		{
			const md::Document doc = md::Parse(CheckString(L, 1));
			lua_createtable(L, 0, 3);
			lua_createtable(L, (int)doc.Diagnostics.size(), 0);
			for (size_t i = 0; i < doc.Diagnostics.size(); i++)
			{
				lua_createtable(L, 0, 2);
				SetInt(L, "line", doc.Diagnostics[i].Line);
				SetString(L, "message", doc.Diagnostics[i].Message);
				lua_rawseti(L, -2, (int)i + 1);
			}
			lua_setfield(L, -2, "diagnostics");
			lua_newtable(L);
			int n = 0;
			md::ForEachInline(doc, [&](const md::Inline& in, const md::Block& block) {
				if (in.Kind != md::InlineKind::DocLink)
					return;
				lua_createtable(L, 0, 2);
				SetString(L, "target", in.Target);
				SetInt(L, "line", block.Line);
				lua_rawseti(L, -2, ++n);
			});
			lua_setfield(L, -2, "links");
			const std::vector<md::Heading> outline = md::Outline(doc);
			lua_createtable(L, (int)outline.size(), 0);
			for (size_t i = 0; i < outline.size(); i++)
			{
				lua_createtable(L, 0, 4);
				SetInt(L, "level", outline[i].Level);
				SetInt(L, "line", outline[i].Line);
				SetString(L, "text", outline[i].Text);
				SetString(L, "anchor", outline[i].Anchor);
				lua_rawseti(L, -2, (int)i + 1);
			}
			lua_setfield(L, -2, "outline");
			return 1;
		}

		int SitePath(lua_State* L)
		{
			const std::string out = doc::SitePath(CheckString(L, 1));
			lua_pushlstring(L, out.data(), out.size());
			return 1;
		}

		int RootFor(lua_State* L)
		{
			const std::string out = html::RootFor(CheckString(L, 1));
			lua_pushlstring(L, out.data(), out.size());
			return 1;
		}

		int EscapeHtml(lua_State* L)
		{
			const std::string out = html::Escape(CheckString(L, 1));
			lua_pushlstring(L, out.data(), out.size());
			return 1;
		}

		// A JSON string literal, quotes included, written the way the site's
		// search index always has been (so the index is byte-stable).
		int JsonString(lua_State* L)
		{
			const std::string text = CheckString(L, 1);
			std::string out = "\"";
			for (char c : text)
			{
				switch (c)
				{
				case '"': out += "\\\""; break;
				case '\\': out += "\\\\"; break;
				case '\n': out += "\\n"; break;
				case '\t': out += "\\t"; break;
				default:
					if ((unsigned char)c < 0x20)
					{
						static constexpr char kHex[] = "0123456789abcdef";
						out += "\\u00";
						out += kHex[(unsigned char)c >> 4];
						out += kHex[(unsigned char)c & 15];
					}
					else
						out += c;
				}
			}
			out += '"';
			lua_pushlstring(L, out.data(), out.size());
			return 1;
		}

		bool BoolField(lua_State* L, int table, const char* key)
		{
			lua_getfield(L, table, key);
			const bool v = lua_toboolean(L, -1);
			lua_pop(L, 1);
			return v;
		}

		// ---- the Paradox producer's readers (lantern/Paradox.h) ----

		void PushWarnings(lua_State* L, const std::vector<paradox::Warning>& warnings)
		{
			lua_createtable(L, (int)warnings.size(), 0);
			for (size_t i = 0; i < warnings.size(); i++)
			{
				lua_createtable(L, 0, 2);
				SetInt(L, "line", warnings[i].Line);
				SetString(L, "message", warnings[i].Message);
				lua_rawseti(L, -2, (int)i + 1);
			}
		}

		void PushNode(lua_State* L, const paradox::Node& n)
		{
			// A node's table and its children's stay on the stack while its
			// block is pushed: script nests deeper than a C function's 20 slots.
			luaL_checkstack(L, 4, "a script nested too deep");
			lua_createtable(L, 0, 9);
			if (!n.Key.empty())
				SetString(L, "key", n.Key);
			if (!n.Op.empty())
				SetString(L, "op", n.Op);
			if (!n.Value.empty() || n.Quoted)
				SetString(L, "value", n.Value);
			if (n.Quoted)
			{
				lua_pushboolean(L, 1);
				lua_setfield(L, -2, "quoted");
			}
			SetInt(L, "line", n.Line);
			SetInt(L, "endLine", n.EndLine);
			if (!n.Comment.empty())
				SetString(L, "comment", n.Comment);
			if (n.Block)
			{
				lua_createtable(L, (int)n.Children.size(), 0);
				for (size_t i = 0; i < n.Children.size(); i++)
				{
					PushNode(L, n.Children[i]);
					lua_rawseti(L, -2, (int)i + 1);
				}
				lua_setfield(L, -2, "children");
			}
		}

		// parseParadox(text) -> nodes, warnings
		int ParseParadoxFn(lua_State* L)
		{
			const paradox::Script s = paradox::ParseScript(CheckString(L, 1));
			lua_createtable(L, (int)s.Nodes.size(), 0);
			for (size_t i = 0; i < s.Nodes.size(); i++)
			{
				PushNode(L, s.Nodes[i]);
				lua_rawseti(L, -2, (int)i + 1);
			}
			PushWarnings(L, s.Warnings);
			return 2;
		}

		// parseLocalisation(text) -> { language, entries = { { key, text, line } } }, warnings
		int ParseLocalisationFn(lua_State* L)
		{
			const paradox::Localisation l = paradox::ParseLocalisation(CheckString(L, 1));
			lua_createtable(L, 0, 2);
			SetString(L, "language", l.Language);
			lua_createtable(L, (int)l.Entries.size(), 0);
			for (size_t i = 0; i < l.Entries.size(); i++)
			{
				lua_createtable(L, 0, 3);
				SetString(L, "key", l.Entries[i].Key);
				SetString(L, "text", l.Entries[i].Text);
				SetInt(L, "line", l.Entries[i].Line);
				lua_rawseti(L, -2, (int)i + 1);
			}
			lua_setfield(L, -2, "entries");
			PushWarnings(L, l.Warnings);
			return 2;
		}

		// gameText(text, texts) -> Markdown, `texts` a table of key -> text for `$KEY$`, game concepts
		// (`game_concept_<term>`), things named by their key and script values (`script_value:<key>`)
		int GameTextFn(lua_State* L)
		{
			const std::string text = CheckString(L, 1);
			const bool haveTable = lua_istable(L, 2);
			const paradox::Lookup look = [L, haveTable](std::string_view key) -> std::optional<std::string> {
				if (!haveTable)
					return std::nullopt;
				const std::string k(key);
				lua_getfield(L, 2, k.c_str());
				std::optional<std::string> out;
				if (lua_isstring(L, -1))
				{
					size_t size = 0;
					const char* t = lua_tolstring(L, -1, &size);
					out = std::string(t, size);
				}
				lua_pop(L, 1);
				return out;
			};
			const std::string md = paradox::GameText(text, look);
			lua_pushlstring(L, md.data(), md.size());
			return 1;
		}

		// ---- pictures (lantern/Image.h) ----

		// convertImage(source, destination, { maxSide, frames, frame }?) ->
		// "converted" | "cached" | nil, error: a picture as a PNG at `destination`
		// (its folders made): a `.dds` decoded, one frame of a strip of `frames`
		// taken (`frame` from 1), scaled to fit `maxSide`. "cached" when the
		// destination is newer than the source (nothing written).
		int ConvertImageFn(lua_State* L)
		{
			namespace fs = std::filesystem;
			const fs::path from = CheckString(L, 1), to = CheckString(L, 2);
			int maxSide = 0, frames = 1, frame = 1;
			if (lua_istable(L, 3))
			{
				lua_getfield(L, 3, "maxSide");
				maxSide = (int)luaL_optinteger(L, -1, 0);
				lua_getfield(L, 3, "frames");
				frames = (int)luaL_optinteger(L, -1, 1);
				lua_getfield(L, 3, "frame");
				frame = (int)luaL_optinteger(L, -1, 1);
				lua_pop(L, 3);
			}
			std::error_code ec;
			if (fs::exists(to, ec) && fs::last_write_time(to, ec) >= fs::last_write_time(from, ec) && !ec)
			{
				lua_pushstring(L, "cached");
				return 1;
			}
			std::ifstream in(from, std::ios::binary);
			if (!in)
			{
				lua_pushnil(L);
				lua_pushstring(L, ("cannot read " + from.string()).c_str());
				return 2;
			}
			std::ostringstream bytes;
			bytes << in.rdbuf();
			image::Pixels px;
			std::string error;
			if (!image::ReadDds(bytes.str(), px, error))
			{
				lua_pushnil(L);
				lua_pushstring(L, (from.string() + ": " + error).c_str());
				return 2;
			}
			if (frames < 1 || frame < 1 || frame > frames)
			{
				lua_pushnil(L);
				lua_pushstring(L, (from.string() + ": frame " + std::to_string(frame) + " of " + std::to_string(frames) + " is no frame").c_str());
				return 2;
			}
			const std::string png = image::WritePng(image::FitWithin(image::Frame(px, frames, frame - 1), maxSide));
			if (to.has_parent_path())
				fs::create_directories(to.parent_path(), ec);
			std::ofstream out(to, std::ios::binary | std::ios::trunc);
			out.write(png.data(), (std::streamsize)png.size());
			if (!out)
			{
				lua_pushnil(L);
				lua_pushstring(L, ("cannot write " + to.string()).c_str());
				return 2;
			}
			lua_pushstring(L, "converted");
			return 1;
		}

		// scanCpp(text, { source, plugin, plain, skip, documentedOnly }):
		// the header's entries and its warnings ({ line, message }).
		int ScanCpp(lua_State* L)
		{
			const std::string text = CheckString(L, 1);
			luaL_checktype(L, 2, LUA_TTABLE);
			cpp::Options o;
			o.Source = FieldString(L, 2, "source");
			o.Plugin = FieldString(L, 2, "plugin");
			o.PlainComments = BoolField(L, 2, "plain");
			o.DocumentedOnly = BoolField(L, 2, "documentedOnly");
			lua_getfield(L, 2, "skip");
			if (lua_istable(L, -1))
				o.SkipNamespaces = Strings(L, lua_gettop(L));
			lua_pop(L, 1);
			const cpp::Result r = cpp::Scan(text, o);
			PushEntries(L, r.Entries);
			lua_createtable(L, (int)r.Warnings.size(), 0);
			for (size_t i = 0; i < r.Warnings.size(); i++)
			{
				lua_createtable(L, 0, 2);
				SetInt(L, "line", r.Warnings[i].Line);
				SetString(L, "message", r.Warnings[i].Message);
				lua_rawseti(L, -2, (int)i + 1);
			}
			return 2;
		}

		scripts::Options ScriptOptions(lua_State* L, int table)
		{
			luaL_checktype(L, table, LUA_TTABLE);
			scripts::Options o;
			o.Source = FieldString(L, table, "source");
			o.Plugin = FieldString(L, table, "plugin");
			o.Module = FieldString(L, table, "module");
			o.PlainComments = BoolField(L, table, "plain");
			lua_getfield(L, table, "hooks");
			if (lua_istable(L, -1))
				o.Hooks = Strings(L, lua_gettop(L));
			lua_pop(L, 1);
			lua_getfield(L, table, "attributes");
			if (lua_istable(L, -1))
			{
				o.Attributes.clear();
				const int t = lua_gettop(L);
				lua_pushnil(L);
				while (lua_next(L, t) != 0)
				{
					if (lua_isstring(L, -2) && lua_isstring(L, -1))
						o.Attributes[lua_tostring(L, -2)] = lua_tostring(L, -1);
					lua_pop(L, 1);
				}
			}
			lua_pop(L, 1);
			return o;
		}

		int ClassEntriesFn(lua_State* L)
		{
			PushEntries(L, scripts::ClassEntries(CheckString(L, 1), ScriptOptions(L, 2)));
			return 1;
		}

		int ModuleEntriesFn(lua_State* L)
		{
			PushEntries(L, scripts::ModuleEntries(CheckString(L, 1), ScriptOptions(L, 2)));
			return 1;
		}

		int DeclarationEntriesFn(lua_State* L)
		{
			PushEntries(L, scripts::DeclarationEntries(CheckString(L, 1), ScriptOptions(L, 2)));
			return 1;
		}

		int GeneralVocabulary(lua_State* L)
		{
			const std::string json = doc::WriteVocabularyJson(doc::Vocabulary::General());
			lua_pushlstring(L, json.data(), json.size());
			return 1;
		}

		int SiteFileFn(lua_State* L)
		{
			const std::string name = CheckString(L, 1);
			size_t size = 0;
			if (const char* data = SiteFile(name.c_str(), size))
				lua_pushlstring(L, data, size);
			else
				lua_pushnil(L);
			return 1;
		}

		constexpr const char* kRuntimeKey = "lantern.runtime";

		// runFile(path): runs a script (a project's docs.cluau) in this
		// runtime, so the modules it requires are the ones the commands
		// use; its exit status (an error is reported on stderr).
		int RunFile(lua_State* L)
		{
			const std::string path = CheckString(L, 1);
			lua_getfield(L, LUA_REGISTRYINDEX, kRuntimeKey);
			auto* runtime = static_cast<cluau::runtime::Runtime*>(lua_tolightuserdata(L, -1));
			lua_pop(L, 1);
			if (!runtime)
				luaL_error(L, "runFile: no runtime");
			lua_pushinteger(L, runtime->RunFile(path));
			return 1;
		}

		int ServeFn(lua_State* L)
		{
			const std::string dir = CheckString(L, 1);
			const int port = luaL_optinteger(L, 2, 8040);
			lua_pushinteger(L, Serve(dir.c_str(), port));
			return 1;
		}

		// ---- the database ---------------------------------------------------

		constexpr const char* kDatabase = "lantern.database";
		constexpr const char* kRenderer = "lantern.renderer";

		struct DatabaseBox
		{
			std::shared_ptr<doc::Database> Db;
		};

		doc::Database& CheckDb(lua_State* L, int index)
		{
			return *static_cast<DatabaseBox*>(luaL_checkudata(L, index, kDatabase))->Db;
		}

		const doc::Entry& CheckEntry(lua_State* L, const doc::Database& db, int index)
		{
			const std::string id = CheckString(L, index);
			const doc::Entry* e = db.Find(id);
			if (!e)
				luaL_error(L, "no entry %s", id.c_str());
			return *e;
		}

		int DbAdd(lua_State* L)
		{
			CheckDb(L, 1).Add(ToEntries(L, 2));
			return 0;
		}

		int DbFind(lua_State* L)
		{
			const std::string id = CheckString(L, 2);
			if (const doc::Entry* e = CheckDb(L, 1).Find(id))
				PushEntry(L, *e);
			else
				lua_pushnil(L);
			return 1;
		}

		int DbAll(lua_State* L)
		{
			PushEntries(L, CheckDb(L, 1).All());
			return 1;
		}

		int DbIds(lua_State* L)
		{
			const auto& all = CheckDb(L, 1).All();
			lua_createtable(L, (int)all.size(), 0);
			for (size_t i = 0; i < all.size(); i++)
			{
				lua_pushlstring(L, all[i].Id.data(), all[i].Id.size());
				lua_rawseti(L, -2, (int)i + 1);
			}
			return 1;
		}

		int DbCount(lua_State* L)
		{
			lua_pushinteger(L, (int)CheckDb(L, 1).All().size());
			return 1;
		}

		int DbDuplicates(lua_State* L)
		{
			PushStrings(L, CheckDb(L, 1).Duplicates());
			return 1;
		}

		// pagePath(id): { project, folder, path } (doc::PagePath).
		int DbPagePath(lua_State* L)
		{
			const doc::PagePlace place = doc::PagePath(CheckString(L, 2), CheckDb(L, 1));
			lua_createtable(L, 0, 3);
			SetString(L, "project", place.Project);
			SetString(L, "folder", place.Folder);
			SetString(L, "path", place.Path);
			return 1;
		}

		int DbPathCollisions(lua_State* L)
		{
			PushStrings(L, doc::PathCollisions(CheckDb(L, 1)));
			return 1;
		}

		int DbChildren(lua_State* L)
		{
			PushEntryPointers(L, CheckDb(L, 1).Children(CheckString(L, 2)));
			return 1;
		}

		int DbBacklinks(lua_State* L)
		{
			PushEntryPointers(L, CheckDb(L, 1).Backlinks(CheckString(L, 2)));
			return 1;
		}

		int DbSearch(lua_State* L)
		{
			const doc::Database& db = CheckDb(L, 1);
			const std::string query = CheckString(L, 2);
			const int limit = luaL_optinteger(L, 3, 20);
			const std::string prefix = lua_isstring(L, 4) ? CheckString(L, 4) : std::string();
			PushEntryPointers(L, db.Search(query, (size_t)std::max(0, limit), prefix));
			return 1;
		}

		int DbPage(lua_State* L)
		{
			const doc::Database& db = CheckDb(L, 1);
			const doc::Entry& e = CheckEntry(L, db, 2);
			const std::string live = lua_isstring(L, 3) ? CheckString(L, 3) : std::string();
			const std::string md = doc::PageMarkdown(e, db, live);
			lua_pushlstring(L, md.data(), md.size());
			return 1;
		}

		int DbIndex(lua_State* L)
		{
			const std::string md = doc::IndexMarkdown(CheckString(L, 2), CheckDb(L, 1));
			lua_pushlstring(L, md.data(), md.size());
			return 1;
		}

		int DbHome(lua_State* L)
		{
			const doc::Database& db = CheckDb(L, 1);
			const std::vector<doc::Section> sections = ToSections(L, 2);
			const std::string md = doc::HomeMarkdown(db, sections, CheckString(L, 3), CheckString(L, 4));
			lua_pushlstring(L, md.data(), md.size());
			return 1;
		}

		int DbSectionPages(lua_State* L)
		{
			// sectionPages(section [, project]): the default project's, or
			// the named one's.
			const doc::Database& db = CheckDb(L, 1);
			if (lua_isstring(L, 3))
				PushEntryPointers(L, doc::SectionPages(db, CheckString(L, 3), CheckString(L, 2)));
			else
				PushEntryPointers(L, doc::SectionPages(db, CheckString(L, 2)));
			return 1;
		}

		int DbDisplayName(lua_State* L)
		{
			const doc::Database& db = CheckDb(L, 1);
			const std::string out = doc::DisplayName(CheckEntry(L, db, 2), db);
			lua_pushlstring(L, out.data(), out.size());
			return 1;
		}

		int DbKindLabel(lua_State* L)
		{
			const doc::Database& db = CheckDb(L, 1);
			const std::string out = doc::KindLabel(CheckEntry(L, db, 2), db);
			lua_pushlstring(L, out.data(), out.size());
			return 1;
		}

		// addFile(json): a database file, merged (its vocabulary, its
		// project's entries); its project, version, commit, plugin, build
		// and sections.
		int DbAddFile(lua_State* L)
		{
			doc::Database& db = CheckDb(L, 1);
			doc::DatabaseFile file;
			std::string error;
			if (!doc::ReadDatabaseJson(CheckString(L, 2), file, error))
				luaL_error(L, "%s", error.c_str());
			lua_createtable(L, 0, 6);
			SetString(L, "project", file.Project);
			SetString(L, "version", file.Version);
			SetString(L, "commit", file.Commit);
			SetString(L, "plugin", file.Plugin);
			SetString(L, "build", file.Build);
			PushSections(L, file.Sections);
			lua_setfield(L, -2, "sections");
			lua_createtable(L, (int)file.Reached.size(), 0);
			for (size_t i = 0; i < file.Reached.size(); i++)
			{
				lua_createtable(L, 0, 2);
				SetString(L, "project", file.Reached[i].Project);
				SetString(L, "version", file.Reached[i].Version);
				lua_rawseti(L, -2, (int)i + 1);
			}
			lua_setfield(L, -2, "reached");
			db.AddFile(std::move(file));
			return 1;
		}

		int DbIndexPages(lua_State* L)
		{
			const auto pages = CheckDb(L, 1).IndexPages();
			lua_createtable(L, (int)pages.size(), 0);
			for (size_t i = 0; i < pages.size(); i++)
			{
				lua_createtable(L, 0, 3);
				SetString(L, "id", pages[i].first);
				SetString(L, "title", pages[i].second->Title);
				lua_pushboolean(L, pages[i].second->Listed);
				lua_setfield(L, -2, "listed");
				lua_rawseti(L, -2, (int)i + 1);
			}
			return 1;
		}

		int DbSitePath(lua_State* L)
		{
			const std::string out = doc::SitePath(CheckString(L, 2), CheckDb(L, 1));
			lua_pushlstring(L, out.data(), out.size());
			return 1;
		}

		int DbResolve(lua_State* L)
		{
			const doc::Database& db = CheckDb(L, 1);
			const std::string project = lua_isstring(L, 3) ? CheckString(L, 3) : db.DefaultProject();
			if (const doc::Entry* e = db.Resolve(CheckString(L, 2), project))
				PushEntry(L, *e);
			else
				lua_pushnil(L);
			return 1;
		}

		int DbIsIndex(lua_State* L)
		{
			lua_pushboolean(L, CheckDb(L, 1).FindIndex(CheckString(L, 2)) != nullptr);
			return 1;
		}

		// The default project's kinds' search boosts, in its vocabulary's
		// order (the site's search ranks as the database's does).
		int DbSearchBoosts(lua_State* L)
		{
			// searchBoosts([project]): the default project's vocabulary's, or
			// the named one's.
			const doc::Database& db = CheckDb(L, 1);
			const std::string project = lua_isstring(L, 2) ? CheckString(L, 2) : db.DefaultProject();
			lua_newtable(L);
			int n = 0;
			for (const doc::Kind& k : db.VocabularyOf(project).Kinds)
				if (k.Search != 0)
				{
					lua_createtable(L, 0, 2);
					SetString(L, "kind", k.Id);
					SetInt(L, "boost", k.Search);
					lua_rawseti(L, -2, ++n);
				}
			return 1;
		}

		// needsBrief(id): whether the entry's kind wants a brief (coverage).
		int DbNeedsBrief(lua_State* L)
		{
			const doc::Database& db = CheckDb(L, 1);
			const doc::Entry& e = CheckEntry(L, db, 2);
			const doc::Kind* kind = db.VocabularyOf(e).FindKind(e.Kind);
			bool needs = false;
			if (kind)
			{
				if (kind->Brief == "always")
					needs = true;
				else if (kind->Brief == "flags")
					for (const std::string& flag : kind->BriefFlags)
						needs = needs || std::find(e.Flags.begin(), e.Flags.end(), flag) != e.Flags.end();
			}
			lua_pushboolean(L, needs);
			return 1;
		}

		int DbHasProject(lua_State* L)
		{
			lua_pushboolean(L, CheckDb(L, 1).HasProject(CheckString(L, 2)));
			return 1;
		}

		int DbProjectHome(lua_State* L)
		{
			const std::string md = doc::ProjectHomeMarkdown(CheckDb(L, 1), CheckString(L, 2));
			lua_pushlstring(L, md.data(), md.size());
			return 1;
		}

		// links(): every doc link of every entry, with the linking entry and
		// its project ({ from, project, target }), for a combination's check.
		int DbLinks(lua_State* L)
		{
			const doc::Database& db = CheckDb(L, 1);
			lua_newtable(L);
			int n = 0;
			for (const doc::Entry& e : db.All())
			{
				std::vector<std::string> links = doc::LinkIds(e.Brief + "\n" + e.Body);
				links.insert(links.end(), e.SeeAlso.begin(), e.SeeAlso.end());
				for (const std::string& link : links)
				{
					lua_createtable(L, 0, 4);
					SetString(L, "from", e.Id);
					SetString(L, "source", e.Source);
					SetString(L, "project", e.Project);
					SetString(L, "target", link);
					lua_rawseti(L, -2, ++n);
				}
			}
			return 1;
		}

		int DbProjects(lua_State* L)
		{
			const auto& projects = CheckDb(L, 1).Projects();
			lua_createtable(L, (int)projects.size(), 0);
			for (size_t i = 0; i < projects.size(); i++)
			{
				lua_createtable(L, 0, 2);
				SetString(L, "project", projects[i].Project);
				SetString(L, "version", projects[i].Version);
				lua_rawseti(L, -2, (int)i + 1);
			}
			return 1;
		}

		int NewDatabase(lua_State* L)
		{
			void* memory = lua_newuserdatadtor(L, sizeof(DatabaseBox), [](lua_State*, void* p) { static_cast<DatabaseBox*>(p)->~DatabaseBox(); });
			new (memory) DatabaseBox{ std::make_shared<doc::Database>() };
			luaL_getmetatable(L, kDatabase);
			lua_setmetatable(L, -2);
			if (lua_istable(L, 1))
			{
				std::vector<doc::Entry> entries = ToEntries(L, 1);
				static_cast<DatabaseBox*>(memory)->Db->Add(std::move(entries));
			}
			return 1;
		}

		// ---- the renderer ---------------------------------------------------

		struct RendererBox
		{
			std::shared_ptr<doc::Database> Db; // kept alive: the renderer reads it
			std::map<std::string, std::vector<std::string>, std::less<>> Anchors;
			std::unique_ptr<html::Renderer> R;
		};

		RendererBox& CheckRenderer(lua_State* L, int index)
		{
			return *static_cast<RendererBox*>(luaL_checkudata(L, index, kRenderer));
		}

		int NewRenderer(lua_State* L)
		{
			auto* db = static_cast<DatabaseBox*>(luaL_checkudata(L, 1, kDatabase));
			const bool highlight = lua_isnoneornil(L, 2) || lua_toboolean(L, 2);
			void* memory = lua_newuserdatadtor(L, sizeof(RendererBox), [](lua_State*, void* p) { static_cast<RendererBox*>(p)->~RendererBox(); });
			auto* box = new (memory) RendererBox{ db->Db, {}, nullptr };
			box->R = std::make_unique<html::Renderer>(*box->Db, highlight ? html::CodeHighlighter() : html::HighlighterFor());
			luaL_getmetatable(L, kRenderer);
			lua_setmetatable(L, -2);
			return 1;
		}

		int RBegin(lua_State* L)
		{
			CheckRenderer(L, 1).R->BeginPage(CheckString(L, 2));
			return 0;
		}

		int RPage(lua_State* L)
		{
			const std::string out = CheckRenderer(L, 1).R->Page(CheckString(L, 2));
			lua_pushlstring(L, out.data(), out.size());
			return 1;
		}

		int RSidebar(lua_State* L)
		{
			RendererBox& r = CheckRenderer(L, 1);
			const std::string out = r.R->Sidebar(ToSections(L, 2), CheckString(L, 3));
			lua_pushlstring(L, out.data(), out.size());
			return 1;
		}

		// markdown(markdown, base): { text, headings = { { level, text, anchor } } }
		int RMarkdown(lua_State* L)
		{
			const html::Renderer::GfmPage page = CheckRenderer(L, 1).R->Markdown(CheckString(L, 2), CheckString(L, 3));
			lua_createtable(L, 0, 2);
			SetString(L, "text", page.Text);
			lua_createtable(L, (int)page.Headings.size(), 0);
			for (size_t i = 0; i < page.Headings.size(); i++)
			{
				lua_createtable(L, 0, 3);
				SetInt(L, "level", page.Headings[i].Level);
				SetString(L, "text", page.Headings[i].Text);
				SetString(L, "anchor", page.Headings[i].Anchor);
				lua_rawseti(L, -2, (int)i + 1);
			}
			lua_setfield(L, -2, "headings");
			return 1;
		}

		int RAbsoluteHref(lua_State* L)
		{
			const std::string out = CheckRenderer(L, 1).R->AbsoluteHref(CheckString(L, 2), CheckString(L, 3));
			lua_pushlstring(L, out.data(), out.size());
			return 1;
		}

		int RErrors(lua_State* L)
		{
			PushStrings(L, CheckRenderer(L, 1).R->Errors());
			return 1;
		}

		// files(): the files at the site's root the current page shows or
		// links, as paths in the project (Renderer::Files).
		int RFiles(lua_State* L)
		{
			PushStrings(L, CheckRenderer(L, 1).R->Files());
			return 1;
		}

		int RHref(lua_State* L)
		{
			const std::string out = CheckRenderer(L, 1).R->Href(CheckString(L, 2));
			lua_pushlstring(L, out.data(), out.size());
			return 1;
		}

		int RLabel(lua_State* L)
		{
			const std::string out = CheckRenderer(L, 1).R->LabelOf(CheckString(L, 2));
			lua_pushlstring(L, out.data(), out.size());
			return 1;
		}

		int RResolves(lua_State* L)
		{
			lua_pushboolean(L, CheckRenderer(L, 1).R->Resolves(CheckString(L, 2)));
			return 1;
		}

		// setAnchors({ [id] = { anchor, ... } }): `[[id#anchor]]` links are
		// checked against these.
		int RSetAnchors(lua_State* L)
		{
			RendererBox& r = CheckRenderer(L, 1);
			luaL_checktype(L, 2, LUA_TTABLE);
			r.Anchors.clear();
			lua_pushnil(L);
			while (lua_next(L, 2) != 0)
			{
				if (lua_isstring(L, -2))
				{
					size_t size = 0;
					const char* key = lua_tolstring(L, -2, &size);
					r.Anchors[std::string(key, size)] = Strings(L, lua_gettop(L));
				}
				lua_pop(L, 1);
			}
			RendererBox* box = &r;
			r.R->SetAnchors([box](std::string_view id) {
				const auto it = box->Anchors.find(id);
				return it == box->Anchors.end() ? std::vector<std::string>{} : it->second;
			});
			return 0;
		}

		void Methods(lua_State* L, const char* name, std::initializer_list<std::pair<const char*, lua_CFunction>> methods)
		{
			luaL_newmetatable(L, name);
			lua_createtable(L, 0, (int)methods.size());
			for (const auto& [method, fn] : methods)
			{
				lua_pushcfunction(L, fn, method);
				lua_setfield(L, -2, method);
			}
			lua_setfield(L, -2, "__index");
			lua_pop(L, 1);
		}

	} // namespace

	void SetRuntime(lua_State* L, cluau::runtime::Runtime* runtime)
	{
		lua_pushlightuserdata(L, runtime);
		lua_setfield(L, LUA_REGISTRYINDEX, kRuntimeKey);
	}

	int OpenNative(lua_State* L)
	{
		Methods(L, kDatabase,
			{ { "add", DbAdd }, { "find", DbFind }, { "all", DbAll }, { "ids", DbIds }, { "count", DbCount }, { "duplicates", DbDuplicates }, { "pathCollisions", DbPathCollisions }, { "pagePath", DbPagePath },
				{ "children", DbChildren }, { "backlinks", DbBacklinks }, { "search", DbSearch }, { "page", DbPage }, { "index", DbIndex },
				{ "home", DbHome }, { "sectionPages", DbSectionPages }, { "displayName", DbDisplayName }, { "kindLabel", DbKindLabel },
				{ "addFile", DbAddFile }, { "indexPages", DbIndexPages }, { "sitePath", DbSitePath }, { "resolve", DbResolve },
				{ "isIndex", DbIsIndex }, { "searchBoosts", DbSearchBoosts }, { "needsBrief", DbNeedsBrief }, { "projects", DbProjects },
				{ "hasProject", DbHasProject }, { "projectHome", DbProjectHome }, { "links", DbLinks } });
		Methods(L, kRenderer,
			{ { "begin", RBegin }, { "page", RPage }, { "sidebar", RSidebar }, { "errors", RErrors }, { "files", RFiles }, { "href", RHref }, { "label", RLabel },
				{ "resolves", RResolves }, { "setAnchors", RSetAnchors }, { "markdown", RMarkdown }, { "absoluteHref", RAbsoluteHref } });

		static constexpr std::pair<const char*, lua_CFunction> kFunctions[] = {
			{ "readEntries", ReadEntries }, { "writeEntries", WriteEntries }, { "readDatabase", ReadDatabase },
			{ "writeDatabase", WriteDatabase }, { "readSections", ReadSections }, { "firstSentence", FirstSentence },
			{ "parseComment", ParseComment }, { "userDocLines", UserDocLines }, { "linkIds", LinkIds }, { "analyze", Analyze },
			{ "sitePath", SitePath }, { "rootFor", RootFor }, { "escapeHtml", EscapeHtml }, { "jsonString", JsonString },
			{ "siteFile", SiteFileFn }, { "generalVocabulary", GeneralVocabulary }, { "scanCpp", ScanCpp },
			{ "parseParadox", ParseParadoxFn }, { "parseLocalisation", ParseLocalisationFn }, { "gameText", GameTextFn }, { "convertImage", ConvertImageFn },
			{ "classEntries", ClassEntriesFn }, { "moduleEntries", ModuleEntriesFn }, { "declarationEntries", DeclarationEntriesFn }, { "serve", ServeFn }, { "database", NewDatabase },
			{ "renderer", NewRenderer }, { "runFile", RunFile },
		};
		lua_createtable(L, 0, (int)std::size(kFunctions) + 1);
		for (const auto& [name, fn] : kFunctions)
		{
			lua_pushcfunction(L, fn, name);
			lua_setfield(L, -2, name);
		}
		lua_pushstring(L, LANTERN_VERSION_STRING);
		lua_setfield(L, -2, "version");
		return 1;
	}

} // namespace lantern::tool
