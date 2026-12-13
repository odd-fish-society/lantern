// The doc model: the comment reader's extraction rules, the entry and
// database JSON forms, the merged database's lookups and search, and the
// Markdown of the generated pages.

#include "hamr/test.h"
#include "lantern/DocModel.h"
#include "Fixtures.h"

#include <string>
#include <vector>

namespace lantern_doc_model_tests {

	using namespace lantern;
	using lantern_test_fixtures::TinyEngine;

	TEST_CASE("docs: only the /// lines of a comment block are user doc; // notes never leak")
	{
		const std::vector<std::string> lines = {
			"\tint unrelated;",
			"\t// An engineering note.",
			"\t/// The user's brief. More text.",
			"\t// Another note, in the middle.",
			"\t///",
			"\t/// A second paragraph.",
			"\tTE_PROPERTY(Edit)",
		};
		const std::vector<std::string> doc = doc::UserDocLines(lines, 6);
		REQUIRE(doc.size() == 3);
		CHECK(doc[0] == "The user's brief. More text.");
		CHECK(doc[1].empty());
		CHECK(doc[2] == "A second paragraph.");
		// A block of // lines only is no user doc; a code line ends a block.
		CHECK(doc::UserDocLines({ "// just a note", "TE_PROPERTY()" }, 1).empty());
		CHECK(doc::UserDocLines({ "/// above code", "int x;", "TE_PROPERTY()" }, 2).empty());
		// "////" is a divider, not a doc line.
		CHECK(doc::UserDocLines({ "//// banner", "TE_PROPERTY()" }, 1).empty());
	}

	TEST_CASE("docs: the brief is the first sentence; the body is the rest; tags parse")
	{
		const doc::Comment c = doc::ParseComment({
			"Scales the light by 0.5 (e.g. a dim bulb). It falls off",
			"with distance.",
			"",
			"A second paragraph.",
			"@see cvar:r.exposure.ev100",
			"@deprecated Use Intensity instead.",
			"@example",
			"light.Intensity = 2",
		});
		CHECK(c.Brief == "Scales the light by 0.5 (e.g. a dim bulb).");
		CHECK(c.Body.rfind("It falls off\nwith distance.\n\nA second paragraph.", 0) == 0);
		CHECK(c.Body.find("**Example**\n\n```\nlight.Intensity = 2\n```") != std::string::npos);
		REQUIRE(c.SeeAlso.size() == 1);
		CHECK(c.SeeAlso[0] == "cvar:r.exposure.ev100");
		CHECK(c.Deprecated == "Use Intensity instead.");
		CHECK(doc::ParseComment({ "No full stop here" }).Brief == "No full stop here");
		CHECK(doc::ParseComment({}).Empty());
		// A bare @deprecated still marks the entry.
		CHECK(doc::ParseComment({ "Old.", "@deprecated" }).Deprecated == "Deprecated.");
	}

	TEST_CASE("docs: a sentence ends at punctuation followed by a space or the end")
	{
		CHECK(doc::FirstSentence("  One. Two.") == "One.");
		CHECK(doc::FirstSentence("Version 2.5 is out! Yes.") == "Version 2.5 is out!");
		CHECK(doc::FirstSentence("Why? Because.") == "Why?");
		CHECK(doc::FirstSentence("A path like a/b.c") == "A path like a/b.c");
	}

	TEST_CASE("docs: entries round-trip through docs.json; a database merges fragments by id")
	{
		doc::Entry a;
		a.Id = "cvar:r.vsync";
		a.Kind = "cvar";
		a.Name = "r.vsync";
		a.Brief = "Vertical sync.";
		a.Body = "Line \"one\"\nline two";
		a.Flags = { "User" };
		a.SeeAlso = { "setting:Rendering.VSync" };
		std::vector<doc::Entry> read;
		std::string error;
		REQUIRE(doc::ReadEntriesJson(doc::WriteEntriesJson({ a }), read, error));
		REQUIRE(read.size() == 1);
		CHECK(read[0].Id == a.Id);
		CHECK(read[0].Body == a.Body);
		CHECK(read[0].Flags == a.Flags);
		CHECK(read[0].SeeAlso == a.SeeAlso);
		doc::Database db;
		db.Add(read);
		db.Add(read);
		CHECK(db.All().size() == 1);
		REQUIRE(db.Duplicates().size() == 1);
		CHECK(db.Find("cvar:r.vsync") != nullptr);
		CHECK(!doc::ReadEntriesJson("{}", read, error));
		// An entry needs its id.
		read.clear();
		CHECK(!doc::ReadEntriesJson("{\"entries\": [{\"kind\": \"cvar\"}]}", read, error));
		CHECK(error == "an entry without an id");
	}

	TEST_CASE("docs: a database file round-trips with its sections; a sections file reads alone")
	{
		doc::DatabaseFile file;
		file.Plugin = "engine";
		file.Build = "abc123";
		file.Sections = { { "start", "Getting started", 0, "The first steps." }, { "editor", "The editor", 1, "" } };
		doc::Entry page;
		page.Id = "page:start/intro";
		page.Kind = "page";
		page.Name = "Introduction";
		page.Section = "start";
		page.Order = 2;
		file.Entries = { page };
		const std::string json = doc::WriteDatabaseJson(file);
		doc::DatabaseFile read;
		std::string error;
		REQUIRE(doc::ReadDatabaseJson(json, read, error));
		CHECK(read.Plugin == "engine");
		CHECK(read.Build == "abc123");
		REQUIRE(read.Sections.size() == 2);
		CHECK(read.Sections[1].Title == "The editor");
		CHECK(read.Sections[1].Order == 1);
		CHECK(read.Sections[0].Description == "The first steps.");
		CHECK(read.Sections[1].Description.empty());
		REQUIRE(read.Entries.size() == 1);
		CHECK(read.Entries[0].Order == 2);
		CHECK(read.Entries[0].Section == "start");
		// Written twice, the same bytes.
		CHECK(doc::WriteDatabaseJson(read) == json);

		std::vector<doc::Section> sections;
		REQUIRE(doc::ReadSectionsJson("{\"sections\": [{\"id\": \"a\"}, {\"id\": \"b\", \"title\": \"Bee\", \"order\": 7}]}", sections, error));
		REQUIRE(sections.size() == 2);
		CHECK(sections[0].Title == "a");
		CHECK(sections[0].Order == 0);
		CHECK(sections[1].Order == 7);
		CHECK(!doc::ReadSectionsJson("{\"sections\": [{\"title\": \"no id\"}]}", sections, error));
	}

	TEST_CASE("docs: doc links are read from Markdown with or without a label")
	{
		const std::vector<std::string> ids = doc::LinkIds("See [[type:Foo]] and [[ cvar:r.x | the cvar ]]; [[unclosed");
		REQUIRE(ids.size() == 2);
		CHECK(ids[0] == "type:Foo");
		CHECK(ids[1] == "cvar:r.x");
	}

	namespace {
		doc::Entry Make(std::string id, std::string kind, std::string name, std::string brief = {})
		{
			doc::Entry e;
			e.Id = std::move(id);
			e.Kind = std::move(kind);
			e.Name = std::move(name);
			e.Brief = std::move(brief);
			return e;
		}

		doc::Database Sample()
		{
			doc::Entry light = Make("type:LightComponent", "type", "LightComponent", "A light.");
			light.Flags = { "Component", "Presentation" };
			doc::Entry intensity = Make("member:LightComponent.Intensity", "member", "LightComponent.Intensity", "How bright it is.");
			intensity.Type = "float";
			intensity.Default = "1.0f";
			intensity.Range = "0.0f..100.0f";
			intensity.Flags = { "Edit", "Script" };
			intensity.SeeAlso = { "cvar:r.exposure.ev100" };
			doc::Entry kind = Make("member:LightComponent.Kind", "member", "LightComponent.Kind", "Its shape.");
			kind.Type = "LightKind";
			kind.Default = "LightKind::Point";
			doc::Entry nested = Make("member:LightComponent.Shadow.Bias", "member", "LightComponent.Shadow.Bias");
			doc::Entry ev = Make("cvar:r.exposure.ev100", "cvar", "r.exposure.ev100", "The exposure.");
			ev.Body = "Raise it for [[type:LightComponent]] scenes.";
			ev.Default = "9.7f";
			doc::Entry stats = Make("cmd:net.stats", "cmd", "net.stats", "Prints the sessions.");
			stats.Signature = "net.stats [world]";
			doc::Entry save = Make("shortcut:File.Save", "shortcut", "File.Save", "Saves the scene.");
			save.Default = "Chord(TE_KEY_S, ModCtrl)";
			save.Flags = { "Editor" };
			doc::Database db = TinyEngine();
			db.Add({ light, intensity, kind, nested, ev, stats, save,
				Make("enum:LightKind", "enum", "LightKind", "A light's shape."),
				Make("enumerator:LightKind.Point", "enumerator", "LightKind.Point", "Every way."),
				Make("enumerator:LightKind.Spot", "enumerator", "LightKind.Spot", "A cone."),
				Make("page:start/intro", "page", "Introduction", "Where to begin.") });
			return db;
		}
	}

	TEST_CASE("docs: a type's children are its direct members; backlinks find the linking entries")
	{
		const doc::Database db = Sample();
		const std::vector<const doc::Entry*> children = db.Children("LightComponent");
		REQUIRE(children.size() == 2);
		CHECK(children[0]->Id == "member:LightComponent.Intensity");
		CHECK(children[1]->Id == "member:LightComponent.Kind");
		const std::vector<const doc::Entry*> links = db.Backlinks("type:LightComponent");
		REQUIRE(links.size() == 1);
		CHECK(links[0]->Id == "cvar:r.exposure.ev100");
		// A see-also counts as a link.
		REQUIRE(db.Backlinks("cvar:r.exposure.ev100").size() == 1);
	}

	TEST_CASE("docs: search ranks an exact name first and filters by kind")
	{
		const doc::Database db = Sample();
		const std::vector<const doc::Entry*> hits = db.Search("light", 3);
		REQUIRE(!hits.empty());
		CHECK(hits[0]->Id == "type:LightComponent");
		const std::vector<const doc::Entry*> cvars = db.Search("e", 10, "cvar:");
		REQUIRE(cvars.size() == 1);
		CHECK(cvars[0]->Id == "cvar:r.exposure.ev100");
		CHECK(db.Search("zzzz", 10).empty());
		CHECK(doc::MatchScore("", "anything") == 1);
		CHECK(doc::MatchScore("abc", "abc") > doc::MatchScore("abc", "xabcx"));
		CHECK(doc::MatchScore("lc", "LightComponent") > 0);
		CHECK(doc::MatchScore("cl", "abc") == 0);
	}

	TEST_CASE("docs: names, kinds, types and chords read as a user reads them")
	{
		const doc::Database db = Sample();
		const doc::Vocabulary& v = db.VocabularyOf("tinyengine");
		CHECK(doc::DisplayName(*db.Find("type:LightComponent"), db) == "Light");
		CHECK(doc::DisplayName(*db.Find("member:LightComponent.Intensity"), db) == "Intensity");
		CHECK(doc::KindLabel(*db.Find("type:LightComponent"), db) == "Component");
		CHECK(doc::KindLabel(*db.Find("cvar:r.exposure.ev100"), db) == "Console variable");
		CHECK(doc::TypeLabel("glm::dvec3", v) == "vec3");
		CHECK(doc::TypeLabel("std::vector<float>", v) == "list of number");
		CHECK(doc::TypeLabel("AssetRef<Mesh>", v) == "Mesh asset");
		CHECK(doc::TypeLabel("game::CameraComponent", v) == "Camera");
		CHECK(doc::ChordLabel("Chord(TE_KEY_S, ModCtrl | ModShift)", v) == "Ctrl+Shift+S");
		CHECK(doc::ChordLabel("Chord(TE_KEY_PAGE_UP)", v) == "Page Up");
		CHECK(doc::ChordLabel("NoChord", v) == "");
		CHECK(doc::DefaultLabel("glm::dvec3(0.0f, 1.5f, 0.0f)", v) == "vec3(0.0, 1.5, 0.0)");
		CHECK(doc::DefaultLabel("{ 0.0f, 1.0f }", v) == "(0.0, 1.0)");
		CHECK(doc::DefaultLabel("\"text\"", v) == "text");
		// Lantern's general vocabulary names a C++ type as written.
		const doc::Vocabulary general = doc::Vocabulary::General();
		CHECK(doc::TypeLabel("std::vector<loom::Job>", general) == "std::vector<loom::Job>");
		CHECK(doc::ChordLabel("Ctrl+S", general) == "Ctrl+S");
	}

	TEST_CASE("docs: site paths by kind")
	{
		CHECK(doc::SitePath("home") == "index.html");
		CHECK(doc::SitePath("") == "index.html");
		CHECK(doc::SitePath("type:Foo") == "type/Foo.html");
		CHECK(doc::SitePath("page:editor/viewport") == "manual/editor/viewport.html");
		CHECK(doc::SitePath("index:cvars") == "index/cvars.html");
		CHECK(doc::SitePath("cmd:a b/c") == "cmd/a~20b/c.html");
		CHECK(doc::SitePath("module:@std/csv") == "module/std/csv.html");
		CHECK(doc::SitePath("export:@std/csv.encode") == "export/std/csv.encode.html");
		CHECK(doc::SitePath("type:@") == "type/~40.html");
		CHECK(doc::SitePath("member:Foo.Bar_baz") == "member/Foo.Bar_baz.html");
		CHECK(doc::SitePath("type:loom::Pool") == "type/loom.Pool.html");
		CHECK(doc::SitePath("member:loom::Pool.Submit") == "member/loom.Pool.Submit.html");
		CHECK(doc::SitePath("type:a:::b") == "type/a.~3Ab.html");
		CHECK(doc::SitePath("loom/type:loom::Pool") == "loom/type/loom.Pool.html");
	}

	TEST_CASE("docs: a relative link to a manual page's source file names that page")
	{
		doc::Database db;
		auto page = [](const char* id, const char* source) {
			doc::Entry e;
			e.Id = id;
			e.Kind = "page";
			e.Name = id;
			e.Source = source;
			return e;
		};
		db.Add({ page("page:scripting", "docs/manual/scripting.md:1"), page("page:syntax", "docs/manual/syntax.md:1"),
			page("page:guide/setup", "docs/manual/guide/setup.md:1") });
		const doc::Entry& from = *db.Find("page:guide/setup");
		CHECK(doc::RelativePageTarget(from, "../syntax.md#classes", db) == "page:syntax#classes");
		CHECK(doc::RelativePageTarget(from, "./setup.md", db) == "page:guide/setup");
		CHECK(doc::RelativePageTarget(from, "../missing.md", db).empty());
		CHECK(doc::RelativePageTarget(from, "../../../outside.md", db).empty());
		CHECK(doc::RelativePageTarget(from, "https://x.test/a.md", db).empty());
		CHECK(!doc::IsRelativePageLink("#anchor"));
		CHECK(!doc::IsRelativePageLink("/abs/a.md"));
		CHECK(!doc::IsRelativePageLink("picture.png"));
		CHECK(doc::IsRelativePageLink("a.md#x"));
	}

	TEST_CASE("docs: ids alike but for '::' and '.', or a leading '@', are a path collision")
	{
		doc::Database db;
		auto type = [](const char* name) {
			doc::Entry e;
			e.Id = std::string("type:") + name;
			e.Kind = "type";
			e.Name = name;
			return e;
		};
		db.Add({ type("a::b"), type("a.b"), type("c::d"), type("@std/x"), type("std/x") });
		const std::vector<std::string> collisions = doc::PathCollisions(db);
		REQUIRE(collisions.size() == 2);
		CHECK(collisions[0] == "type:a.b and type:a::b are both type/a.b.html");
		CHECK(collisions[1] == "type:@std/x and type:std/x are both type/std/x.html");
	}

	TEST_CASE("docs: two ids never share a site path, and no page leaves its folder")
	{
		CHECK(doc::SitePath("type:Foo<Bar>") != doc::SitePath("type:Foo_Bar_"));
		CHECK(doc::SitePath("type:Foo<Bar>") == "type/Foo~3CBar~3E.html");
		CHECK(doc::SitePath("type:a~b") == "type/a~7Eb.html");
		CHECK(doc::SitePath("page:../../evil") == "manual/~2E~2E/~2E~2E/evil.html");
		CHECK(doc::SitePath("page:a//b") == "manual/a/~/b.html");
		CHECK(doc::SitePath("page:/abs") == "manual/~/abs.html");
		CHECK(doc::SitePath("page:./x") == "manual/~2E/x.html");
		CHECK(doc::SitePath("page:::/x") == "manual/~3A~3A/x.html");
		CHECK(doc::SitePath("page::::/x") == "manual/.~3A/x.html");
	}

	TEST_CASE("docs: a brief never ends inside code or a doc link")
	{
		CHECK(doc::FirstSentence("Calls `Foo.Bar. baz` once. Then more.") == "Calls `Foo.Bar. baz` once.");
		CHECK(doc::FirstSentence("See [[page:a. b]] here. More.") == "See [[page:a. b]] here.");
		CHECK(doc::FirstSentence("An `unclosed. tick") == "An `unclosed.");
		CHECK(doc::ParseComment({ "Runs ``a ` b. c`` first. Second." }).Brief == "Runs ``a ` b. c`` first.");
	}

	TEST_CASE("docs: an example is fenced code unless its author fenced it")
	{
		const doc::Comment plain = doc::ParseComment({ "Spawns.", "@example", "local a = 1", "local b = 2" });
		CHECK(plain.Body == "**Example**\n\n```\nlocal a = 1\nlocal b = 2\n```");
		const doc::Comment fenced = doc::ParseComment({ "Spawns.", "@example", "```luau", "local a = 1", "```" });
		CHECK(fenced.Body == "**Example**\n\n```luau\nlocal a = 1\n```");
		// A backtick run inside the code gets a longer fence.
		const doc::Comment ticks = doc::ParseComment({ "Quotes.", "@example", "print(```)" });
		CHECK(ticks.Body == "**Example**\n\n````\nprint(```)\n````");
	}

	TEST_CASE("docs: readers refuse a newer schema")
	{
		std::vector<doc::Entry> entries;
		std::string error;
		CHECK_FALSE(doc::ReadEntriesJson(R"({"schema": 99, "entries": []})", entries, error));
		CHECK(error.find("99") != std::string::npos);
		doc::DatabaseFile db;
		CHECK_FALSE(doc::ReadDatabaseJson(R"({"schema": 3, "entries": []})", db, error));
		CHECK(doc::ReadDatabaseJson(R"({"schema": 2, "entries": []})", db, error));
		CHECK_FALSE(doc::ReadDatabaseJson(R"({"schema": "1", "entries": []})", db, error));
		CHECK(doc::ReadDatabaseJson(R"({"schema": 1, "entries": []})", db, error));
		CHECK(doc::ReadEntriesJson(R"({"entries": []})", entries, error));
	}

	TEST_CASE("docs: a hexadecimal default keeps its digit f")
	{
		doc::Entry e;
		e.Id = "cvar:a.mask";
		e.Kind = "cvar";
		e.Name = "a.mask";
		e.Default = "0x1f";
		doc::Database db;
		db.Add({ e });
		CHECK(doc::PageMarkdown(e, db).find("`0x1f`") != std::string::npos);
		e.Default = "0.5f";
		CHECK(doc::PageMarkdown(e, db).find("`0.5`") != std::string::npos);
		e.Default = "0xFFf";
		CHECK(doc::PageMarkdown(e, db).find("`0xFFf`") != std::string::npos);
	}

	TEST_CASE("docs: links inside code are not links; an anchor is not part of the id")
	{
		const auto ids = doc::LinkIds("Use [[type:A]] and `[[type:B]]`.\n\n```\n[[type:C]]\n```\n\n[[type:D#properties|D]]");
		REQUIRE(ids.size() == 2);
		CHECK(ids[0] == "type:A");
		CHECK(ids[1] == "type:D");
	}

	TEST_CASE("docs: a default with a backtick is still one code span")
	{
		doc::Entry e;
		e.Id = "cvar:a.tick";
		e.Kind = "cvar";
		e.Name = "a.tick";
		e.Default = "\"`\"";
		doc::Database db;
		db.Add({ e });
		CHECK(doc::PageMarkdown(e, db).find("| Default | `` ` `` |") != std::string::npos);
	}

	TEST_CASE("docs: an entry's page carries its kind, text, facts, values and links")
	{
		const doc::Database db = Sample();
		const std::string intensity = doc::PageMarkdown(*db.Find("member:LightComponent.Intensity"), db);
		CHECK(intensity.rfind("# Intensity\n\n*Property* of [[type:LightComponent]] · scriptable\n\nHow bright it is.\n\n", 0) == 0);
		CHECK(intensity.find("| Type | `number` |") != std::string::npos);
		CHECK(intensity.find("| Default | `1.0` |") != std::string::npos);
		CHECK(intensity.find("| Range | 0.0 to 100.0 |") != std::string::npos);
		CHECK(intensity.find("| In scripts | `Light.Intensity` |") != std::string::npos);
		CHECK(intensity.find("## See also\n\n- [[cvar:r.exposure.ev100]]\n") != std::string::npos);

		const std::string light = doc::PageMarkdown(*db.Find("type:LightComponent"), db);
		CHECK(light.find("*Component* · Presentation") != std::string::npos);
		CHECK(light.find("## Properties\n\n| Name | Type | Default | Description |\n|---|---|---|---|\n"
						 "| [[member:LightComponent.Intensity|Intensity]] | `number` | `1.0` | How bright it is. |\n"
						 "| [[member:LightComponent.Kind|Kind]] | `LightKind` | `Point` | Its shape. |\n") != std::string::npos);

		// A member of an enum type lists the enum's values.
		const std::string kind = doc::PageMarkdown(*db.Find("member:LightComponent.Kind"), db);
		CHECK(kind.find("## Values\n\n| Name | Description |\n|---|---|\n| Point | Every way. |\n| Spot | A cone. |\n") != std::string::npos);

		const std::string cmd = doc::PageMarkdown(*db.Find("cmd:net.stats"), db, "| Live | yes |\n");
		CHECK(cmd.find("```\nnet.stats [world]\n```\n") != std::string::npos);
		CHECK(cmd.find("| | |\n|---|---|\n| Live | yes |\n") != std::string::npos);

		const std::string save = doc::PageMarkdown(*db.Find("shortcut:File.Save"), db);
		CHECK(save.find("| Default chord | `Ctrl+S` |\n| Where | Editor |") != std::string::npos);

		doc::Entry bare = Make("cvar:r.none", "cvar", "r.none");
		bare.Deprecated = "Gone.";
		const std::string none = doc::PageMarkdown(bare, db);
		CHECK(none.find("> [!WARNING]\n> Deprecated: Gone.\n") != std::string::npos);
		CHECK(none.find("*No description yet.*") != std::string::npos);

		doc::Entry page = Make("page:start/intro", "page", "Introduction");
		page.Body = "Hello.";
		CHECK(doc::PageMarkdown(page, db) == "# Introduction\n\nHello.\n");
	}

	TEST_CASE("docs: the index pages list their entries; the home page lists sections and indexes")
	{
		const doc::Database db = Sample();
		// An index page with nothing to list is left out (there are no
		// script classes here).
		REQUIRE(db.IndexPages().size() == 6);
		CHECK(db.FindIndex("index:classes") == nullptr);
		CHECK(doc::IndexMarkdown("index:classes", db).empty());
		CHECK(doc::IndexMarkdown("index:nope", db).empty());
		const std::string components = doc::IndexMarkdown("index:components", db);
		CHECK(components.find("| [[type:LightComponent|Light]] | A light. |") != std::string::npos);
		const std::string cvars = doc::IndexMarkdown("index:cvars", db);
		CHECK(cvars.find("## r\n\n| Name | Default | Description |\n|---|---|---|\n| [[cvar:r.exposure.ev100|r.exposure.ev100]] | `9.7` | The exposure. |") != std::string::npos);
		const std::string commands = doc::IndexMarkdown("index:commands", db);
		CHECK(commands.find("| [[cmd:net.stats|net.stats [world]]] | Prints the sessions. |") != std::string::npos);
		const std::string shortcuts = doc::IndexMarkdown("index:shortcuts", db);
		CHECK(shortcuts.find("| Editor | [[shortcut:File.Save|File.Save]] | `Ctrl+S` | Saves the scene. |") != std::string::npos);
		const std::string types = doc::IndexMarkdown("index:types", db);
		CHECK(types.find("## Enumerations") != std::string::npos);
		CHECK(types.find("[[enum:LightKind|LightKind]]") != std::string::npos);

		doc::Database withPage = Sample();
		doc::Entry page = Make("page:start/guide", "page", "Guide", "Where to begin.");
		page.Section = "start";
		withPage.Add({ page });
		const std::string home = doc::HomeMarkdown(withPage, { { "start", "Getting started", 0, "" }, { "empty", "Empty", 1, "" } }, "Lantern", "The intro.");
		CHECK(home.rfind("# Lantern\n\nThe intro.\n\n## Getting started\n\n- [[page:start/guide]] - Where to begin.\n\n## Reference\n\n", 0) == 0);
		CHECK(home.find("## Empty") == std::string::npos);
		CHECK(home.find("- [[index:shortcuts]]\n") != std::string::npos);
	}

	TEST_CASE("docs: a section's pages come in their order, then by name")
	{
		doc::Database db = TinyEngine();
		doc::Entry a = Make("page:a", "page", "Beta");
		a.Section = "s";
		a.Order = 1;
		doc::Entry b = Make("page:b", "page", "Alpha");
		b.Section = "s";
		b.Order = 1;
		doc::Entry c = Make("page:c", "page", "Zed");
		c.Section = "s";
		doc::Entry other = Make("page:d", "page", "Other");
		other.Section = "t";
		db.Add({ a, b, c, other });
		const std::vector<const doc::Entry*> pages = doc::SectionPages(db, "s");
		REQUIRE(pages.size() == 3);
		CHECK(pages[0]->Id == "page:c");
		CHECK(pages[1]->Id == "page:b");
		CHECK(pages[2]->Id == "page:a");
	}


	namespace {
		// A bestiary: a catalogue index (only embedded) and a plain one.
		const char* CatalogueVocabulary = R"({"kinds": [
			{"id": "beast", "label": "Beast", "folder": "beasts"},
			{"id": "lord", "label": "Beast-lord", "folder": "lords"},
			{"id": "page", "label": "Page", "page": true}],
		 "indexes": [
			{"id": "index:bestiary", "title": "Bestiary", "listed": false, "intro": "Every beast.", "blocks": [
				{"heading": "At a glance", "select": [{"kind": "beast"}, {"kind": "lord"}], "sort": "order",
				 "columns": [{"header": "Beast", "value": "link"}, {"header": "Rank", "value": "flag-suffix", "prefix": "rank:"}]},
				{"heading": "North", "intro": "Cold.", "layout": "sections", "sort": "order",
				 "select": [{"kind": "beast", "flag": "world:north"}, {"kind": "lord", "flag": "world:north"}]},
				{"heading": "South", "layout": "sections", "select": [{"kind": "beast", "flag": "world:south"}]}]},
			{"id": "index:beasts", "title": "Beasts", "blocks": [
				{"select": [{"kind": "beast"}], "columns": [{"header": "Name", "value": "link"}]}]}]})";

		doc::Database Catalogue()
		{
			doc::DatabaseFile file;
			file.Project = "zoo";
			std::string error;
			REQUIRE(doc::ReadVocabularyJson(CatalogueVocabulary, file.Vocab, error));
			doc::Entry hare = Make("beast:hare", "beast", "Hare", "A hare.");
			hare.Flags = { "rank:Dire", "world:north" };
			hare.Order = 1;
			doc::Entry ram = Make("beast:ram", "beast", "Ram", "A ram.");
			ram.Flags = { "rank:Greater", "world:north" };
			ram.Order = 2;
			ram.Image = "images/ram.png";
			ram.Body = "Lore.\n\n## Rewards\n\nA horn.\n\n```\n# not a heading\n```";
			doc::Entry king = Make("lord:king", "lord", "King", "The king.");
			king.Flags = { "world:north" };
			king.Order = 3;
			doc::Entry wolf = Make("beast:wolf", "beast", "Wolf", "A wolf.");
			wolf.Flags = { "rank:Dire", "world:south" };
			wolf.Order = 4;
			doc::Entry page = Make("page:beasts/bestiary", "page", "Bestiary");
			page.Section = "beasts";
			page.Body = "Intro.\n\n![[index:bestiary]]\n\nAfter.\n\n```\n![[index:bestiary]]\n```\n\nSee ![[index:bestiary]] here.";
			file.Entries = { hare, ram, king, wolf, page };
			doc::Database db;
			db.AddFile(std::move(file));
			return db;
		}
	}

	TEST_CASE("docs: a catalogue index shows each entry as a section, in its order, its headings below the section's")
	{
		const doc::Database db = Catalogue();
		const std::string md = doc::IndexMarkdown("index:bestiary", db);
		// A table block sorted by order, with a flag's value as a column.
		CHECK(md.rfind("# Bestiary\n\nEvery beast.\n\n## At a glance\n\n| Beast | Rank |\n|---|---|\n"
					   "| [[beast:hare|Hare]] | Dire |\n| [[beast:ram|Ram]] | Greater |\n| [[lord:king|King]] |  |\n| [[beast:wolf|Wolf]] | Dire |\n", 0) == 0);
		// A sections block: its heading and intro, then each entry under a
		// heading a level below, linked; a block of two kinds keeps the kind line.
		CHECK(md.find("## North\n\nCold.\n\n### [[beast:hare|Hare]]\n\n*Beast*\n\nA hare.\n\n") != std::string::npos);
		CHECK(md.find("### [[beast:ram|Ram]]\n\n![Ram](/images/ram.png)\n\n*Beast*\n\nA ram.\n\nLore.\n\n#### Rewards\n\nA horn.\n\n```\n# not a heading\n```") != std::string::npos);
		CHECK(md.find("### [[lord:king|King]]\n\n*Beast-lord*\n\nThe king.") != std::string::npos);
		CHECK(md.find("### [[beast:hare") < md.find("### [[beast:ram"));
		// A block of one kind has no kind line: its heading says what they are.
		CHECK(md.find("## South\n\n### [[beast:wolf|Wolf]]\n\nA wolf.\n\n") != std::string::npos);
	}

	TEST_CASE("docs: a manual page embeds an index with a paragraph of only its link; an unlisted index is not listed")
	{
		const doc::Database db = Catalogue();
		const std::string page = doc::PageMarkdown(*db.Find("page:beasts/bestiary"), db);
		CHECK(page.rfind("# Bestiary\n\nIntro.\n\nEvery beast.\n\n## At a glance\n\n", 0) == 0);
		CHECK(page.find("### [[beast:wolf|Wolf]]") != std::string::npos);
		CHECK(page.find("After.") != std::string::npos);
		// Not in a fenced block, not inside a sentence.
		CHECK(page.find("```\n![[index:bestiary]]\n```") != std::string::npos);
		CHECK(page.find("See ![[index:bestiary]] here.") != std::string::npos);
		// Still a page of its own, but only the listed index is listed.
		CHECK(db.FindIndex("index:bestiary") != nullptr);
		const std::string home = doc::HomeMarkdown(db, { { "beasts", "Beasts", 0, "" } }, "Zoo", "");
		CHECK(home.find("- [[index:beasts]]") != std::string::npos);
		CHECK(home.find("- [[index:bestiary]]") == std::string::npos);
	}

	TEST_CASE("docs: an index's layout, intro, unlisting and a column's prefix round-trip through the vocabulary")
	{
		doc::Vocabulary v;
		std::string error;
		REQUIRE(doc::ReadVocabularyJson(CatalogueVocabulary, v, error));
		doc::Vocabulary again;
		REQUIRE(doc::ReadVocabularyJson(doc::WriteVocabularyJson(v), again, error));
		REQUIRE(again.Indexes.size() == 2);
		CHECK(!again.Indexes[0].Listed);
		CHECK(again.Indexes[1].Listed);
		REQUIRE(again.Indexes[0].Blocks.size() == 3);
		CHECK(again.Indexes[0].Blocks[0].Columns[1].Prefix == "rank:");
		CHECK(again.Indexes[0].Blocks[1].Layout == "sections");
		CHECK(again.Indexes[0].Blocks[1].Intro == "Cold.");
		CHECK(again.Indexes[0].Blocks[1].Sort == "order");
	}

	TEST_CASE("docs: headings move down a level count outside fenced blocks, to the sixth at most")
	{
		CHECK(doc::ShiftHeadings("# a\n## b\n```\n# c\n```\n###### d\nx#y\n#nospace\n", 2) == "### a\n#### b\n```\n# c\n```\n###### d\nx#y\n#nospace\n");
		CHECK(doc::ShiftHeadings("# a", 0) == "# a");
		CHECK(doc::ShiftHeadings("  ## indented\n~~~\n## in\n~~~", 1) == "  ### indented\n~~~\n## in\n~~~");
	}

} // namespace lantern_doc_model_tests
