#pragma once

// The doc model every tool shares - the `///` comment reader, the entry
// schema and its JSON form. tinyreflect writes the entries
// (<plugin>.docs.json), tinydoc checks them, the doc cook merges them,
// and tinytest covers the extraction rules here.
//
// Doc ids are `<kind>:<qualified name>` (`member:TransformComponent.Position`,
// `cvar:r.exposure.ev100`, `cmd:net.stats`, `shortcut:Edit.Undo`).

#include <string>
#include <string_view>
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
	};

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
	// bug log's name, a section sign, `XHOOK`, a roadmap id); the matches.
	std::vector<std::string> LeakMarkers(std::string_view text);

	std::string WriteEntriesJson(const std::vector<Entry>& entries);
	bool ReadEntriesJson(std::string_view json, std::vector<Entry>& out, std::string& error);

	// The merged entries of several fragments, by id (the first fragment to
	// define an id wins; Duplicates() lists the ids defined twice).
	class Database
	{
	public:
		void Add(std::vector<Entry> entries);
		const Entry* Find(std::string_view id) const;
		const std::vector<Entry>& All() const { return m_Entries; }
		const std::vector<std::string>& Duplicates() const { return m_Duplicates; }

	private:
		std::vector<Entry> m_Entries;
		std::vector<std::string> m_Duplicates;
	};

} // namespace assetio::doc
