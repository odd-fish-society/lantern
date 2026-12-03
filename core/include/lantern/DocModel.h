#pragma once

// The doc model every tool shares - the `///` comment reader, the entry
// schema and its JSON form. tinyreflect writes the entries
// (<plugin>.docs.json), tinydoc checks them, the doc cook merges them,
// and tinytest covers the extraction rules here.
//
// Doc ids are `<kind>:<qualified name>` (`member:TransformComponent.Position`,
// `cvar:r.exposure.ev100`, `cmd:net.stats`, `shortcut:Edit.Undo`).

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace assetio::doc {

	struct Entry
	{
		std::string Id;
		std::string Kind;        // type member enum enumerator script cvar cmd shortcut setting action ...
		std::string Name;
		std::string Brief;       // the first sentence (tooltips, completion, search)
		std::string Body;        // the rest, Markdown
		std::string Signature;
		std::string Type;
		std::string Default;
		std::string Range;
		std::vector<std::string> Flags;
		std::vector<std::string> SeeAlso;
		std::string Deprecated;
		std::string Source;      // path:line
		std::string Plugin;
		std::string Section;     // a manual page's section id
		int Order = 0;           // a manual page's place in its section
	};

	// The manual's top-level sections (the engine's docs/manual/_sections.json).
	struct Section
	{
		std::string Id;
		std::string Title;
		int Order = 0;
	};

	// A cooked DocDatabase asset's payload: one plugin's reference
	// entries and manual pages, the sections, the build it was cooked by.
	struct DatabaseFile
	{
		std::string Plugin;
		std::string Build;
		std::vector<Section> Sections;
		std::vector<Entry> Entries;
	};

	std::string WriteDatabaseJson(const DatabaseFile& db);
	bool ReadDatabaseJson(std::string_view json, DatabaseFile& out, std::string& error);
	bool ReadSectionsJson(std::string_view json, std::vector<Section>& out, std::string& error);

	// The `[[id]]` / `[[id|label]]` links of a Markdown text (the ids).
	std::vector<std::string> LinkIds(std::string_view markdown);

	// The container: the DocDatabase TinyAsset with its identity.
	bool SaveDatabaseAsset(const std::string& path, const std::string& assetIdHex, const DatabaseFile& db, std::string& error);
	bool LoadDatabaseAsset(const std::vector<uint8_t>& bytes, DatabaseFile& out, std::string& error);

	// The user doc of a declaration: the `///` lines of the comment block
	// that ends right above `index` (`//` lines may mix into the block and
	// are skipped - they are engineering notes; any other line ends it). Each
	// returned line has its `///` and one following space stripped.
	std::vector<std::string> UserDocLines(const std::vector<std::string>& lines, size_t index);

	struct Comment
	{
		std::string Brief;
		std::string Body;
		std::vector<std::string> SeeAlso;
		std::string Deprecated;
		bool Empty() const { return Brief.empty() && Body.empty(); }
	};

	// Splits the user doc into the brief (its first sentence) and the body
	// (the rest, paragraphs kept), and reads the trailing tags: `@see <id>`,
	// `@deprecated <text>`, `@example` (the lines after it become an
	// "Example" section of the body).
	Comment ParseComment(const std::vector<std::string>& docLines);

	// The first sentence of a text: up to the first '.', '!' or '?' followed
	// by whitespace or the end (a decimal point or "e.g." does not end it).
	std::string FirstSentence(std::string_view text);

	// The engineering markers a user doc must not carry (a plan name, the
	// bug log's name, a section sign, the temporary-hook marker, a roadmap
	// id); the matches.
	std::vector<std::string> LeakMarkers(std::string_view text);

	// The markers no tracked file may carry: a pointer at material that is not
	// in the repository (`tinydoc check`'s reference scan). LeakMarkers' list
	// plus the local agent notes' file name and the planning folder's path; a
	// section sign right after "spec " is a reference to Kiln's own spec and is
	// checked by SpecReferences instead.
	std::vector<std::string> ReferenceMarkers(std::string_view line);

	// Kiln's spec section ids ("0", "7a", "7a.1") from its numbered headings.
	std::vector<std::string> SpecSections(std::string_view markdown);

	// The section ids a text cites as `spec §n`, in order.
	std::vector<std::string> SpecReferences(std::string_view text);

	std::string WriteEntriesJson(const std::vector<Entry>& entries);
	bool ReadEntriesJson(std::string_view json, std::vector<Entry>& out, std::string& error);

	// A cluau script's class as doc entries -
	// `class:<Name>`, `field:<Name>.<field>` (Flags "Export", "Replicated";
	// Type and Default from the declaration), `signal:<Name>.<s>` and
	// `method:<Name>.<m>` (the engine hooks are not entries) - each with the
	// `///` lines right above its declaration. Empty for a source without a
	// class. `path` is the entries' Source.
	std::vector<Entry> ScriptClassEntries(const std::string& path, const std::string& source, const std::string& plugin);

	// The merged entries of several fragments, by id (the first fragment to
	// define an id wins; Duplicates() lists the ids defined twice).
	class Database
	{
	public:
		void Add(std::vector<Entry> entries);
		void Clear();
		const Entry* Find(std::string_view id) const;
		const std::vector<Entry>& All() const { return m_Entries; }
		const std::vector<std::string>& Duplicates() const { return m_Duplicates; }
		// The entries under a type, in declaration order: its members,
		// script functions and enum values (`<kind>:<Type>.<name>`).
		std::vector<const Entry*> Children(std::string_view typeName) const;
		// The entries whose text links `id`.
		std::vector<const Entry*> Backlinks(std::string_view id) const;
		// The best matches for `query` (name first, then brief; an exact
		// name and the kinds a user looks up first rank higher).
		std::vector<const Entry*> Search(std::string_view query, size_t limit, std::string_view kindPrefix = {}) const;

	private:
		std::vector<Entry> m_Entries;
		std::unordered_map<std::string, size_t> m_Index;
		std::vector<std::string> m_Duplicates;
	};

	// The pieces of an entry's page, shared by the editor's Help panel and
	// tinydoc's site.
	//
	// The name a user reads: a type's without "Component", a member's without
	// its type ("Position"), a page's title.
	std::string DisplayName(const Entry& e);
	// The kind as a label ("Component", "Property", "Console variable").
	std::string KindLabel(const Entry& e);
	// A C++ type as the script and the Inspector name it (glm::dvec3 -> vec3,
	// std::string -> string, float -> number).
	std::string TypeLabel(std::string_view cppType);
	// A shortcut's default chord ("Chord(TE_KEY_S, ModCtrl)" -> "Ctrl+S").
	std::string ChordLabel(std::string_view expression);
	// A subsequence match score of `query` in `text` (0 = no match).
	int MatchScore(std::string_view query, std::string_view text);
	// The page's Markdown: the title, the kind and flags, the brief and body,
	// then the entry's own table (a type's properties, an enum's values, a
	// cvar's type/default/range) and the see-also links. `live` adds lines
	// a running editor knows (a cvar's current value), appended as given.
	std::string PageMarkdown(const Entry& e, const Database& db, std::string_view live = {});

	// The reference's index pages (`index:<name>`): every component, type,
	// enum, script type, console variable, command, shortcut or script
	// class, as a linked table (cvars grouped by prefix).
	struct IndexPage
	{
		const char* Id;
		const char* Title;
	};
	// A constant table (no run-time initialised global: the global-state rule).
	std::span<const IndexPage> IndexPages();
	// The Markdown of an index page; empty for an unknown id.
	std::string IndexMarkdown(std::string_view id, const Database& db);
	// An id's page in the site (tinydoc render), relative to the site root:
	// `type:Foo` -> "type/Foo.html", `page:a/b` -> "manual/a/b.html",
	// `index:cvars` -> "index/cvars.html", "home" -> "index.html".
	std::string SitePath(std::string_view id);
	// The home page: `intro`, then each section's pages, then the indexes.
	std::string HomeMarkdown(const Database& db, const std::vector<Section>& sections, std::string_view intro);
	// The manual's pages of a section, in their order.
	std::vector<const Entry*> SectionPages(const Database& db, std::string_view sectionId);

} // namespace assetio::doc
