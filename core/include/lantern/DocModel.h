#pragma once

// The doc model every documentation tool shares: the `///` comment reader,
// the entry schema and its JSON form (a fragment: `{"entries": [...]}`; a
// database: its project, plugin, build, sections, vocabulary and entries),
// the merged database with its lookups and search, and the Markdown of every
// generated page.
//
// Doc ids are `<kind>:<qualified name>` (`type:loom::Pool`,
// `member:TransformComponent.Position`, `cvar:r.exposure.ev100`), and
// `<project>/<kind>:<name>` from outside the project (`loom/type:loom::Pool`).
// What a kind is called, where its pages go, what its page shows and which
// index pages list it is data: a project's Vocabulary, carried in its
// databases (Lantern's general kinds when a database has none).

#include <cstdint>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace lantern::doc {

	struct Entry
	{
		std::string Id;
		std::string Kind;        // a kind of the project's vocabulary: type, member, function, cvar, ...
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
		// A picture of it (an icon, an illustration): a path relative to the
		// project's folder; the site copies it and shows it on the entry's
		// page and in an index's `image` column.
		std::string Image;
		std::string Plugin;
		std::string Section;     // a manual page's section id
		int Order = 0;           // its place: a manual page's in its section, any entry's in an index block sorted by "order"
		std::string Project;     // set by Database::AddFile (not written per entry)
	};

	// The manual's top-level sections (a `_sections.json`: `{"sections": [...]}`).
	struct Section
	{
		std::string Id;
		std::string Title;
		int Order = 0;
		// What the section covers, in a line (a home page's card shows it).
		std::string Description;
	};

	// ---- the vocabulary -------------------------------------------------------

	// Which entries a table or an index lists: of `Kind`, with `Flag` (when
	// set), without `NoFlag` (when set), with a brief (`Documented`), named
	// without a '.' (`TopLevel`).
	struct Select
	{
		std::string Kind;
		std::string Flag;
		std::string NoFlag;
		bool Documented = false;
		bool TopLevel = false;
	};

	// A table column: its header, and what a row shows - `link` (a link
	// labelled with the display name), `link-name` (labelled with the name),
	// `link-short` (with the name after its last '.'), `link-signature` (with
	// the signature, else the name), `name` (the display name), `type`,
	// `default`, `value` (the default as written), `brief`, `chord`,
	// `first-flag`, `image` (the entry's picture), `flag-suffix` (the rest of
	// the first flag that starts with `Prefix`: `rank:Greater` shows "Greater").
	struct Column
	{
		std::string Header;
		std::string Value;
		std::string Prefix; // a `flag-suffix` column's flag prefix ("rank:")
	};

	// A table of an entry's children on its page ("Properties", "Values"):
	// a child goes to the first section one of whose selects it matches.
	struct ChildSection
	{
		std::string Title;
		std::vector<Select> Selects;
		std::vector<Column> Columns;
	};

	// A row of an entry's facts table: its label and value - `type`,
	// `default`, `range`, `chord`, `first-flag`, `script-name` (the owner's
	// type label, '.', the short name) or `flag-suffix` (one row per flag
	// starting with `Prefix`, the rest of the flag). `Flag`: only for an
	// entry with that flag. `Always` shows the row with `Empty` when the
	// value is empty.
	struct Fact
	{
		std::string Label;
		std::string Value;
		std::string Flag;
		std::string Prefix;
		bool Always = false;
		std::string Empty;
	};

	// A flag that changes what a kind is called and shown as: a `type`
	// with `Component` is a "Component", its name without "Component".
	struct Variant
	{
		std::string Flag;
		std::string Label;
		std::string Strip;
	};

	struct Kind
	{
		std::string Id;
		std::string Label;               // "Console variable"
		std::string Folder;              // its pages' folder in a site (default: the id)
		bool Page = false;               // a manual page: its title, then its body
		bool Child = false;              // `<kind>:<Owner>.<name>`, listed on its owner's page
		std::vector<std::string> Owners; // its owner's kinds: the kind line links the owner
		bool Short = false;              // shown by the name after its last '.'
		std::vector<Variant> Variants;
		bool HasSignature = false;       // the signature as a fenced block
		std::string SignatureLanguage;   // the fence's language ("" for none)
		std::vector<Fact> Facts;
		std::vector<ChildSection> Sections;
		std::string TypeValuesKind;      // an entry whose Type names one of these lists its values
		std::string TypeValuesTitle;
		std::vector<Column> TypeValuesColumns;
		int Search = 0;                  // the search ranking's boost
		std::string Brief = "always";    // coverage: "always", "never", or "flags" (any of BriefFlags)
		std::vector<std::string> BriefFlags;
	};

	// A flag shown on an entry's kind line (" · Replicated"); `Text` replaces
	// the flag's name, `Kinds` limits it to those kinds.
	struct Tag
	{
		std::string Flag;
		std::string Text;
		std::vector<std::string> Kinds;
	};

	// A block of an index page: a heading (or none) and an `Intro` under it,
	// the entries it selects, sorted by display name and then by `Sort`
	// ("name", "first-flag", or "order": the entries' own order), shown as
	// `Layout` says - "table" (the default: one table, or one per name prefix
	// with `Group` "prefix") or "sections" (each entry a section of its own:
	// its name as a heading that links its page, its picture beside it, and
	// what its page shows under the title; a catalogue). `SkipEmpty` leaves
	// out a block with nothing to list.
	struct IndexBlock
	{
		std::string Heading;
		std::string Intro;   // Markdown under the heading
		std::vector<Select> Selects;
		std::vector<Column> Columns;
		std::string Sort;
		std::string Group;
		std::string Layout;  // "table" (the default) or "sections" (a catalogue)
		bool SkipEmpty = false;
	};

	// An index page. A manual page shows one in place with a paragraph of
	// only `![[index:<name>]]`; one `Listed` false is left out of the lists
	// of index pages (a sidebar's, a home page's) and is only reached that
	// way or by a link.
	struct IndexPage
	{
		std::string Id;    // `index:<name>`
		std::string Title;
		std::string Intro;
		std::vector<IndexBlock> Blocks;
		bool Listed = true; // false: only embedded or linked, not in the lists of index pages
	};

	// How a type is named on a page: exact names, then templates (`prefix`
	// ... '>' read as `label` with "{}" the argument, labelled again when
	// `Recurse`), then the namespace and `StripSuffix` dropped.
	struct TypeNames
	{
		std::map<std::string, std::string> Names;
		struct Template
		{
			std::string Prefix;
			std::string Label;
			bool Recurse = false;
		};
		std::vector<Template> Templates;
		bool StripNamespace = false;
		std::string StripSuffix;
	};

	// How a chord expression reads: `KeyPrefix` then the key's name (renamed
	// through `Keys`), each modifier token present adds its label, `None` (a
	// token) or nothing reads as no chord.
	struct Chords
	{
		std::string KeyPrefix;
		std::map<std::string, std::string> Keys;
		std::vector<std::pair<std::string, std::string>> Modifiers;
		std::string None;
	};

	// A project's words for its entries: its kinds, tags, index pages, and
	// how its types, defaults and chords read.
	struct Vocabulary
	{
		std::vector<Kind> Kinds;
		std::vector<Tag> Tags;
		std::vector<IndexPage> Indexes;
		TypeNames Types;
		std::vector<std::pair<std::string, std::string>> Constructors; // a default's constructor prefix -> its name
		Chords Chord;

		const Kind* FindKind(std::string_view id) const;
		bool Empty() const { return Kinds.empty() && Indexes.empty(); }

		// Lantern's general kinds: module, namespace, type, member, function,
		// method, enum, enumerator, macro, constant, class, field, signal,
		// command, option, page (a new copy each call: a Database keeps one).
		static Vocabulary General();
	};

	std::string WriteVocabularyJson(const Vocabulary& vocab);
	bool ReadVocabularyJson(std::string_view json, Vocabulary& out, std::string& error);

	// ---- the files ------------------------------------------------------------

	// A project another one's links reach, at the version they were made
	// against.
	struct Reach
	{
		std::string Project;
		std::string Version;
	};

	// A database: one project's (or one plugin of it's) reference entries and
	// manual pages, its sections and vocabulary, the build it was made by.
	struct DatabaseFile
	{
		std::string Project;
		std::string Version;
		std::string Commit;
		std::string Plugin;
		std::string Build;
		std::vector<Section> Sections;
		Vocabulary Vocab;
		std::vector<Reach> Reached;
		std::vector<Entry> Entries;
	};

	// The readers refuse a document whose "schema" is newer than they know.
	std::string WriteDatabaseJson(const DatabaseFile& db);
	bool ReadDatabaseJson(std::string_view json, DatabaseFile& out, std::string& error);
	bool ReadSectionsJson(std::string_view json, std::vector<Section>& out, std::string& error);

	std::string WriteEntriesJson(const std::vector<Entry>& entries);
	bool ReadEntriesJson(std::string_view json, std::vector<Entry>& out, std::string& error);

	// ---- ids -----------------------------------------------------------------

	// Splits `project/kind:name` (the project empty for an id without one; a
	// '/' after the ':' is the name's, as in `page:editor/viewport`).
	std::pair<std::string_view, std::string_view> SplitProject(std::string_view id);
	// `project/id`, or `id` for the empty project.
	std::string Qualify(std::string_view project, std::string_view id);

	// The `[[id]]` / `[[id|label]]` / `[[id#anchor]]` links of a Markdown
	// text, as the parser reads them (a link inside code is code): the ids,
	// without their anchors.
	std::vector<std::string> LinkIds(std::string_view markdown);

	// ---- the comment reader ---------------------------------------------------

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

	// ---- the database --------------------------------------------------------

	// The merged entries of several databases. The first project added is
	// the default one: its ids stay as written; another project's entries
	// are kept under `project/id`. A link inside a project's text resolves in
	// that project first, then in the default one.
	class Database
	{
	public:
		// A database file: its vocabulary (a project's first one kept), its
		// entries (the first to define an id wins; Duplicates() lists the
		// ids defined twice). A file that names no project is the default
		// project's.
		void AddFile(DatabaseFile file);
		// Entries of the default project.
		void Add(std::vector<Entry> entries);
		void Clear();

		const std::string& DefaultProject() const { return m_DefaultProject; }
		// The projects added, the default first, with their versions.
		const std::vector<Reach>& Projects() const { return m_Projects; }
		bool HasProject(std::string_view project) const;
		// A project's manual sections (its first database's that has any).
		const std::vector<Section>& SectionsOf(std::string_view project) const;

		const Entry* Find(std::string_view id) const;
		// The entry `id` names from inside `project`'s text: `project/id`,
		// then `id` itself.
		const Entry* Resolve(std::string_view id, std::string_view project) const;
		const std::vector<Entry>& All() const { return m_Entries; }
		const std::vector<std::string>& Duplicates() const { return m_Duplicates; }

		// A project's vocabulary (Vocabulary::General() for one without);
		// an entry's is its project's.
		const Vocabulary& VocabularyOf(std::string_view project) const;
		const Vocabulary& VocabularyOf(const Entry& e) const { return VocabularyOf(e.Project); }
		// Every index page, as ids: the default project's as written, the
		// others' as `project/index:<name>`.
		std::vector<std::pair<std::string, const IndexPage*>> IndexPages() const;
		const IndexPage* FindIndex(std::string_view id) const;

		// The entries under an owner, in declaration order: `<child
		// kind>:<owner name>.<name>` in the owner's project.
		std::vector<const Entry*> Children(const Entry& owner) const;
		std::vector<const Entry*> Children(std::string_view ownerName) const { return ChildrenIn({}, ownerName); }
		std::vector<const Entry*> ChildrenIn(std::string_view project, std::string_view ownerName) const;
		// The entries whose text or see-also links `id`.
		std::vector<const Entry*> Backlinks(std::string_view id) const;
		// The best matches for `query` (name first, then brief; an exact
		// name and the kinds ranked higher by their vocabulary first).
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

		void AddEntries(std::vector<Entry> entries, const std::string& project);
		void UpdateIndexPages();

		std::vector<Entry> m_Entries;
		Map<size_t> m_Index;
		Map<std::vector<size_t>> m_Children;  // [project/]owner name -> its child entries, in order
		Map<std::vector<size_t>> m_Backlinks; // id -> the entries linking it, in order
		std::vector<std::string> m_Duplicates;
		std::string m_DefaultProject;
		bool m_HasDefault = false;
		std::vector<Reach> m_Projects;
		std::map<std::string, Vocabulary, std::less<>> m_Vocabularies;
		std::map<std::string, std::vector<Section>, std::less<>> m_Sections;
		std::vector<Section> m_NoSections;
		// The index pages with something to list: their ids, projects and
		// places in their vocabularies (no pointers: a Database moves).
		struct IndexRef
		{
			std::string Id;
			std::string Project;
			size_t At = 0;
		};
		std::vector<IndexRef> m_IndexPages; // kept current by every add
		Vocabulary m_General = Vocabulary::General();
	};

	// ---- the pages -----------------------------------------------------------

	// The name a user reads: a member's without its owner ("Position"), a
	// variant's without its suffix (a component's without "Component"), a
	// page's title.
	std::string DisplayName(const Entry& e, const Vocabulary& vocab);
	inline std::string DisplayName(const Entry& e, const Database& db) { return DisplayName(e, db.VocabularyOf(e)); }
	// The kind as a label ("Component", "Property", "Console variable").
	std::string KindLabel(const Entry& e, const Vocabulary& vocab);
	inline std::string KindLabel(const Entry& e, const Database& db) { return KindLabel(e, db.VocabularyOf(e)); }
	// A type as the project names it (glm::dvec3 -> vec3 for TinyEngine's
	// scripts).
	std::string TypeLabel(std::string_view type, const Vocabulary& vocab);
	// A chord expression's label ("Chord(TE_KEY_S, ModCtrl)" -> "Ctrl+S").
	std::string ChordLabel(std::string_view expression, const Vocabulary& vocab);
	// A default value as a reader writes it (1.0f -> 1.0, Motion::Dynamic ->
	// Dynamic, { 0, 1 } -> (0, 1), a constructor by the project's name).
	std::string DefaultLabel(std::string_view value, const Vocabulary& vocab);
	// A subsequence match score of `query` in `text` (0 = no match).
	int MatchScore(std::string_view query, std::string_view text);

	// The page's Markdown: the title, the kind and flags, the brief and body,
	// then the entry's own table (its facts) and its children's tables, and
	// the see-also links. `live` adds lines a running application knows (a
	// cvar's current value), appended to the facts as given. A manual page's
	// paragraph of only `![[index:<name>]]` is that index's intro and blocks.
	std::string PageMarkdown(const Entry& e, const Database& db, std::string_view live = {});
	// The Markdown of an index page; empty for an unknown id.
	std::string IndexMarkdown(std::string_view id, const Database& db);
	// Every Markdown heading in `md` (not in a fenced block) moved `by` levels
	// down, to at most the sixth.
	std::string ShiftHeadings(std::string_view md, int by);
	// The home page: `title` as its heading, `intro`, then each section's
	// pages, then the index pages - the default project's; in a database of
	// several projects, then a list of the others (each with its version,
	// linking its own home page, `<project>/home`).
	std::string HomeMarkdown(const Database& db, const std::vector<Section>& sections, std::string_view title, std::string_view intro);
	// Another project's home page in a combined site.
	std::string ProjectHomeMarkdown(const Database& db, std::string_view project);
	// The manual's pages of a section, in their order (the default
	// project's, or `project`'s).
	std::vector<const Entry*> SectionPages(const Database& db, std::string_view sectionId);
	std::vector<const Entry*> SectionPages(const Database& db, std::string_view project, std::string_view sectionId);

	// An id's page in a site, relative to the site root: `type:Foo` ->
	// "type/Foo.html" (the kind's folder), `index:cvars` ->
	// "index/cvars.html", "home" -> "index.html", `loom/type:Pool` ->
	// "loom/type/Pool.html". Distinct ids get distinct paths (a byte outside
	// letters, digits and ".-_" is "~XX"), and none leads outside its folder.
	std::string SitePath(std::string_view id, const Database& db);
	// The same with the general kinds' folders (a manual page's is "manual").
	std::string SitePath(std::string_view id);

	// Where an id's page is in a site that gives every project its own
	// folder: the project (the default one for an id without a project),
	// its folder's name, and the page's path in it without ".html"
	// ("type/loom.Pool", "manual/guide/setup", "index/cvars"; home "").
	struct PagePlace
	{
		// The id's project.
		std::string Project;
		// The project's folder: its name as a file name.
		std::string Folder;
		// The page in the folder, without ".html"; "" for the home page.
		std::string Path;
	};
	// Where `id`'s page is when every project has its own folder.
	PagePlace PagePath(std::string_view id, const Database& db);

	// Whether a link target is a relative link to a Markdown file
	// ("syntax.md", "../guide/setup.md#install"): no scheme, not an anchor
	// or an absolute path, its path ending ".md".
	bool IsRelativePageLink(std::string_view target);
	// A relative link written on `from`'s page to another manual page's
	// source file, as that page's id and the link's anchor
	// ("page:syntax#classes", from docs/manual/scripting.md to
	// docs/manual/syntax.md); "" when no page of `from`'s project has that
	// source.
	std::string RelativePageTarget(const Entry& from, std::string_view target, const Database& db);

	// Ids of one database that share a site path ("type:a::b and type:a.b
	// are both type/a.b.html"), one message per path after its first id, in
	// id order. SitePath maps "::" to '.', so distinctness is this check.
	std::vector<std::string> PathCollisions(const Database& db);

} // namespace lantern::doc
