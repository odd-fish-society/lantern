#pragma once

// The doc model's extraction rules
// (assetio/DocModel.h) and the entries tinyreflect generated for the engine
// plugin (its docs.json fragment, read from this binary's own gen folder).

#include "assetio/DocModel.h"
#include "TinyEngine/Console/ConsoleCommandRegistry.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>

namespace TinyEngine::doc_tests {

	TEST_CASE("docs: only the /// lines of a comment block are user doc; // notes never leak")
	{
		const std::vector<std::string> lines = {
			"\tint unrelated;",
			"\t// ENGINE_PLAN P2.11: the engineering note.",
			"\t/// The user's brief. More text.",
			"\t// FOUND_BUGS #4: another note, in the middle.",
			"\t///",
			"\t/// A second paragraph.",
			"\tTE_PROPERTY(Edit)",
		};
		const std::vector<std::string> doc = assetio::doc::UserDocLines(lines, 6);
		REQUIRE(doc.size() == 3);
		CHECK(doc[0] == "The user's brief. More text.");
		CHECK(doc[1].empty());
		CHECK(doc[2] == "A second paragraph.");
		for (const std::string& line : doc)
			CHECK(assetio::doc::LeakMarkers(line).empty());
		// A block of // lines only is no user doc; a code line ends a block.
		CHECK(assetio::doc::UserDocLines({ "// just a note", "TE_PROPERTY()" }, 1).empty());
		CHECK(assetio::doc::UserDocLines({ "/// above code", "int x;", "TE_PROPERTY()" }, 2).empty());
		// "////" is a divider, not a doc line.
		CHECK(assetio::doc::UserDocLines({ "//// banner", "TE_PROPERTY()" }, 1).empty());
	}

	TEST_CASE("docs: the brief is the first sentence; the body is the rest; tags parse")
	{
		const assetio::doc::Comment c = assetio::doc::ParseComment({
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
		CHECK(c.Body.find("**Example**\n\nlight.Intensity = 2") != std::string::npos);
		REQUIRE(c.SeeAlso.size() == 1);
		CHECK(c.SeeAlso[0] == "cvar:r.exposure.ev100");
		CHECK(c.Deprecated == "Use Intensity instead.");
		CHECK(assetio::doc::ParseComment({ "No full stop here" }).Brief == "No full stop here");
		CHECK(assetio::doc::ParseComment({}).Empty());
	}

	TEST_CASE("docs: the leak check finds the engineering markers")
	{
		CHECK(assetio::doc::LeakMarkers("See PHYSICS_PLAN for why.").size() == 1);
		CHECK(assetio::doc::LeakMarkers("Fixed by FOUND_BUGS #3.").size() == 1);
		CHECK(assetio::doc::LeakMarkers("Since P2.11, a cvar.").size() == 1);
		CHECK(assetio::doc::LeakMarkers("\xC2\xA7" "1.2 says so").size() == 1);
		CHECK(assetio::doc::LeakMarkers("A position in metres, version 2.11.").empty());
		CHECK(assetio::doc::LeakMarkers("PLAN the route; Map 2.5").empty());
		CHECK(assetio::doc::LeakMarkers("#define TE_SUN_SHADOW_PLANE_MIN 0.2").empty());
		CHECK(assetio::doc::LeakMarkers("See PIE_PLAN.md.").size() == 1);
	}

	TEST_CASE("docs: the reference scan finds pointers out of the repository; Kiln spec references resolve")
	{
		CHECK(assetio::doc::ReferenceMarkers("// the rule in AGENTS.md").size() == 1);
		CHECK(assetio::doc::ReferenceMarkers("// see plans/INDEX.md").size() == 1);
		CHECK(assetio::doc::ReferenceMarkers("// (RENDER_SCENE_PLAN \xC2\xA7" "1.4)").size() == 2);
		CHECK(assetio::doc::ReferenceMarkers("// layering disabled: inert (spec \xC2\xA7" "7.3)").empty());
		CHECK(assetio::doc::ReferenceMarkers("// the batch plans/flushes: no path").size() == 1);
		CHECK(assetio::doc::ReferenceMarkers("// the shadow plans/ of a light").size() == 1);
		CHECK(assetio::doc::ReferenceMarkers("// the subplans/ list").empty());
		CHECK(assetio::doc::ReferenceMarkers("// the toolchain fingerprint (KILN-fixes F10)").size() == 1);
		CHECK(assetio::doc::ReferenceMarkers("int x = 0; // a plain note").empty());

		const std::string spec = "# Title\n\n## 0. Global\n### 2.1 File hash cache\n## 7a. Self-hosting\n### 7a.1 `c_library` rule\n## Notes\n";
		const std::vector<std::string> ids = assetio::doc::SpecSections(spec);
		REQUIRE(ids.size() == 4);
		CHECK(ids[0] == "0");
		CHECK(ids[1] == "2.1");
		CHECK(ids[2] == "7a");
		CHECK(ids[3] == "7a.1");
		const std::vector<std::string> refs = assetio::doc::SpecReferences("v4 (spec \xC2\xA7" "7a.1); default (spec \xC2\xA7" "0). Then spec \xC2\xA7" " 2.1.");
		REQUIRE(refs.size() == 3);
		CHECK(refs[0] == "7a.1");
		CHECK(refs[1] == "0");
		CHECK(refs[2] == "2.1");
	}

	TEST_CASE("docs: entries round-trip through docs.json; a database merges fragments by id")
	{
		assetio::doc::Entry a;
		a.Id = "cvar:r.vsync";
		a.Kind = "cvar";
		a.Name = "r.vsync";
		a.Brief = "Vertical sync.";
		a.Body = "Line \"one\"\nline two";
		a.Flags = { "User" };
		a.SeeAlso = { "setting:Rendering.VSync" };
		std::vector<assetio::doc::Entry> read;
		std::string error;
		REQUIRE(assetio::doc::ReadEntriesJson(assetio::doc::WriteEntriesJson({ a }), read, error));
		REQUIRE(read.size() == 1);
		CHECK(read[0].Id == a.Id);
		CHECK(read[0].Body == a.Body);
		CHECK(read[0].Flags == a.Flags);
		CHECK(read[0].SeeAlso == a.SeeAlso);
		assetio::doc::Database db;
		db.Add(read);
		db.Add(read);
		CHECK(db.All().size() == 1);
		REQUIRE(db.Duplicates().size() == 1);
		CHECK(db.Find("cvar:r.vsync") != nullptr);
		CHECK(!assetio::doc::ReadEntriesJson("{}", read, error));
	}

	namespace {
		// This binary's config folder: <cfg>/bin/<exe> -> <cfg>/gen/engine/engine.docs.json.
		std::string ReadEngineFragment()
		{
			char exe[4096] = {};
			const ssize_t n = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
			if (n <= 0)
				return {};
			const std::filesystem::path path = std::filesystem::path(std::string(exe, (size_t)n)).parent_path().parent_path() / "gen/engine/engine.docs.json";
			std::ifstream f(path);
			std::ostringstream ss;
			ss << f.rdbuf();
			return ss.str();
		}
	}

	TEST_CASE("docs: tinyreflect's engine fragment carries the members, cvars and commands with their /// text")
	{
		const std::string json = ReadEngineFragment();
		REQUIRE_MESSAGE(!json.empty(), "the engine's docs.json fragment is missing (built by the reflect task)");
		std::vector<assetio::doc::Entry> entries;
		std::string error;
		REQUIRE(assetio::doc::ReadEntriesJson(json, entries, error));
		assetio::doc::Database db;
		db.Add(entries);
		CHECK(db.Duplicates().empty());

		// A member's `///` brief (the retired Tooltip's text) and its flags.
		const assetio::doc::Entry* mass = db.Find("member:RigidBodyComponent.Mass");
		REQUIRE(mass);
		CHECK(!mass->Brief.empty());
		CHECK(std::find(mass->Flags.begin(), mass->Flags.end(), "Edit") != mass->Flags.end());
		// A cvar: its Help is the brief, its `///` block the body.
		const assetio::doc::Entry* backend = db.Find("cvar:physics.backend");
		REQUIRE(backend);
		CHECK(!backend->Brief.empty());
		CHECK(!backend->Body.empty());
		// A command: the declaration's brief, its usage as the signature.
		const assetio::doc::Entry* stats = db.Find("cmd:net.stats");
		REQUIRE(stats);
		CHECK(!stats->Brief.empty());
		CHECK(stats->Signature.rfind("net.stats", 0) == 0);
		// No user doc anywhere carries an engineering marker.
		for (const assetio::doc::Entry& e : db.All())
			CHECK_MESSAGE(assetio::doc::LeakMarkers(e.Brief + "\n" + e.Body).empty(), e.Id);
	}

	// Plain handles (a TE_CONSOLE_COMMAND here would join the engine's
	// generated registrar: tinyreflect scans this header too).
	constexpr ConsoleCommandHandle TestBound{ "test.bound" };
	constexpr ConsoleCommandHandle TestUnbound{ "test.unbound" };

	TEST_CASE("docs: a declared command runs once bound; an unbound one is listed and refused; a re-declare updates")
	{
		ConsoleCommandRegistry registry;
		registry.Declare(TestBound, "test.bound <x>", "A bound test command.");
		registry.Declare(TestUnbound, "test.unbound", "A declared test command nothing binds.");
		registry.Bind(TestBound, [](const std::string& args) { return std::vector<std::string>{ "ran" + args }; });
		REQUIRE(registry.Unbound() == std::vector<std::string>{ "test.unbound" });
		CHECK(registry.Run("test.bound 7") == std::vector<std::string>{ "ran 7" });
		CHECK(registry.Run("test.unbound").front().find("not available") != std::string::npos);
		// Live code re-runs the registrars: the text updates, the binding stays.
		registry.Declare(TestBound, "test.bound <x> [y]", "A renamed brief.");
		const ConsoleCommand* command = registry.Find("test.bound");
		REQUIRE(command);
		CHECK(command->Brief == "A renamed brief.");
		CHECK(command->Help == "test.bound <x> [y] - A renamed brief.");
		CHECK(registry.Run("test.bound 8") == std::vector<std::string>{ "ran 8" });
		CHECK(registry.All().size() == 2);
	}

} // namespace TinyEngine::doc_tests
