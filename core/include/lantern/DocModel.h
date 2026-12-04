#pragma once

// The doc model every documentation tool shares: the `///` comment reader,
// the entry schema and its JSON form (a fragment: `{"entries": [...]}`; a
// database: its plugin, build, sections and entries), the merged database
// with its lookups and search, and the Markdown of every generated page.
//
// Doc ids are `<kind>:<qualified name>` (`member:TransformComponent.Position`,
// `cvar:r.exposure.ev100`, `cmd:net.stats`, `shortcut:Edit.Undo`). The kinds
// and their labels are still a built-in table here.

#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace lantern::doc {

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

	// The manual's top-level sections (a `_sections.json`: `{"sections": [...]}`).
	struct Section
	{
		std::string Id;
		std::string Title;
		int Order = 0;
	};

	// A database: one plugin's reference entries and manual pages, the
	// sections, the build it was made by.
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

	// The `[[id]]` / `[[id|label]]` / `[[id#anchor]]` links of a Markdown
	// text, as the parser reads them (a link inside code is code): the ids,
	// without their anchors.
	std::vector<std::string> LinkIds(std::string_view markdown);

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
	// "Example" section of the body, fenced as code unless they are).
	Comment ParseComment(const std::vector<std::string>& docLines);

	// The first sentence of a text: up to the first '.', '!' or '?' followed
	// by whitespace or the end (a decimal point, "e.g.", or a '.' inside a
	// code span or a doc link does not end it).
	std::string FirstSentence(std::string_view text);

	// The readers refuse a document whose "schema" is newer than they know.
	std::string WriteEntriesJson(const std::vector<Entry>& entries);
	bool ReadEntriesJson(std::string_view json, std::vector<Entry>& out, std::string& error);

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
		// Lookups by a string_view without a copy of the key.
		struct KeyHash
		{
			using is_transparent = void;
			size_t operator()(std::string_view s) const { return std::hash<std::string_view>{}(s); }
		};
		template <typename T>
		using Map = std::unordered_map<std::string, T, KeyHash, std::equal_to<>>;

		std::vector<Entry> m_Entries;
		Map<size_t> m_Index;
		Map<std::vector<size_t>> m_Children;  // owner name -> its child entries, in order
		Map<std::vector<size_t>> m_Backlinks; // id -> the entries linking it, in order
		std::vector<std::string> m_Duplicates;
	};

	// The pieces of an entry's page, shared by every renderer (a site, an
	// in-application help panel).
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
	// A constant table (no global initialised at run time).
	std::span<const IndexPage> IndexPages();
	// The Markdown of an index page; empty for an unknown id.
	std::string IndexMarkdown(std::string_view id, const Database& db);
	// An id's page in a site, relative to the site root:
	// `type:Foo` -> "type/Foo.html", `page:a/b` -> "manual/a/b.html",
	// `index:cvars` -> "index/cvars.html", "home" -> "index.html". Distinct
	// ids get distinct paths (a byte outside letters, digits and ".-_" is
	// "~XX"), and none leads outside its kind's folder.
	std::string SitePath(std::string_view id);
	// The home page: `title` as its heading, `intro`, then each section's
	// pages, then the indexes.
	std::string HomeMarkdown(const Database& db, const std::vector<Section>& sections, std::string_view title, std::string_view intro);
	// The manual's pages of a section, in their order.
	std::vector<const Entry*> SectionPages(const Database& db, std::string_view sectionId);

} // namespace lantern::doc
