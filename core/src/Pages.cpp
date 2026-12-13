// The generated pages - an entry's, an index's, the home page - and the
// labels they use, every one read from the entry's project's vocabulary; and
// where an id's page goes in a site.

#include "Internal.h"

#include "lantern/Markdown.h"

#include <algorithm>
#include <cctype>
#include <map>

namespace lantern::doc {

	namespace {

		std::string_view TrimView(std::string_view s)
		{
			while (!s.empty() && std::isspace((unsigned char)s.front()))
				s.remove_prefix(1);
			while (!s.empty() && std::isspace((unsigned char)s.back()))
				s.remove_suffix(1);
			return s;
		}

		bool HasFlag(const Entry& e, std::string_view flag)
		{
			return std::find(e.Flags.begin(), e.Flags.end(), flag) != e.Flags.end();
		}

		std::string ShortName(const std::string& name)
		{
			const size_t dot = name.rfind('.');
			return dot == std::string::npos ? name : name.substr(dot + 1);
		}

		std::string StripSuffix(std::string name, std::string_view suffix)
		{
			if (!suffix.empty() && name.size() > suffix.size() && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0)
				name.resize(name.size() - suffix.size());
			return name;
		}

		// A table cell: a pipe or a newline would end it.
		std::string Cell(std::string_view text)
		{
			std::string out;
			for (char c : text)
			{
				if (c == '|')
					out += "\\|";
				else if (c == '\n')
					out += ' ';
				else
					out += c;
			}
			return out;
		}

		std::string Code(std::string_view text)
		{
			return text.empty() ? std::string() : md::CodeSpan(text);
		}

		// 1.0f -> 1.0 where an 'f' ends a number; with `wordEnd`, only an
		// 'f' that ends the word, and never a hexadecimal number's digit.
		std::string StripFloatSuffix(const std::string& v, bool wordEnd)
		{
			std::string out;
			for (size_t i = 0; i < v.size(); i++)
			{
				if (v[i] == 'f' && i > 0 && (std::isdigit((unsigned char)v[i - 1]) || v[i - 1] == '.')
					&& (!wordEnd || i + 1 == v.size() || !std::isalnum((unsigned char)v[i + 1])))
				{
					if (!wordEnd)
						continue;
					size_t start = i;
					while (start > 0 && (std::isalnum((unsigned char)v[start - 1]) || v[start - 1] == '.'))
						start--;
					const bool hex = i - start >= 2 && v[start] == '0' && (v[start + 1] == 'x' || v[start + 1] == 'X');
					if (!hex)
						continue;
				}
				out += v[i];
			}
			return out;
		}

		std::string RangeLabel(std::string_view range, const Vocabulary& vocab)
		{
			const size_t dots = range.find("..");
			if (dots == std::string_view::npos)
				return std::string(range);
			return DefaultLabel(range.substr(0, dots), vocab) + " to " + DefaultLabel(range.substr(dots + 2), vocab);
		}

		std::string Table(const std::vector<Column>& columns)
		{
			std::string head = "|", rule = "|";
			for (const Column& c : columns)
			{
				head += " " + c.Header + " |";
				rule += "---|";
			}
			return head + "\n" + rule + "\n";
		}

		std::string ColumnValue(const Column& column, const Entry& e, const Vocabulary& vocab)
		{
			const std::string& v = column.Value;
			const std::string id = md::DocLinkText(e.Id);
			if (v == "link")
				return "[[" + id + "|" + md::DocLinkText(DisplayName(e, vocab)) + "]]";
			if (v == "link-name")
				return "[[" + id + "|" + md::DocLinkText(e.Name) + "]]";
			if (v == "link-short")
				return "[[" + id + "|" + md::DocLinkText(ShortName(e.Name)) + "]]";
			if (v == "link-signature")
				return "[[" + id + "|" + Cell(e.Signature.empty() ? e.Name : e.Signature) + "]]";
			if (v == "name")
				return DisplayName(e, vocab);
			if (v == "type")
				return Code(TypeLabel(e.Type, vocab));
			if (v == "default")
				return Code(Cell(DefaultLabel(e.Default, vocab)));
			if (v == "value")
				return Code(e.Default);
			if (v == "brief")
				return Cell(e.Brief);
			if (v == "first-flag")
				return Cell(e.Flags.empty() ? std::string() : e.Flags.front());
			if (v == "image")
				return e.Image.empty() ? std::string() : "![](/" + e.Image + ")";
			if (v == "flag-suffix")
			{
				for (const std::string& flag : e.Flags)
					if (flag.size() > column.Prefix.size() && flag.compare(0, column.Prefix.size(), column.Prefix) == 0)
						return Cell(flag.substr(column.Prefix.size()));
				return {};
			}
			if (v == "chord")
			{
				const std::string chord = ChordLabel(e.Default, vocab);
				return chord.empty() ? "-" : Code(chord);
			}
			return {};
		}

		std::string Row(const std::vector<Column>& columns, const Entry& e, const Vocabulary& vocab)
		{
			std::string row = "|";
			for (const Column& c : columns)
				row += " " + ColumnValue(c, e, vocab) + " |";
			return row + "\n";
		}

		// The facts an entry of an unknown kind shows.
		std::vector<Fact> DefaultFacts()
		{
			std::vector<Fact> facts(3);
			facts[0].Label = "Type";
			facts[0].Value = "type";
			facts[1].Label = "Default";
			facts[1].Value = "default";
			facts[2].Label = "Range";
			facts[2].Value = "range";
			return facts;
		}

	} // namespace

	std::string TypeLabel(std::string_view type, const Vocabulary& vocab)
	{
		std::string t(TrimView(type));
		const TypeNames& names = vocab.Types;
		if (const auto it = names.Names.find(t); it != names.Names.end())
			return it->second;
		for (const TypeNames::Template& tmpl : names.Templates)
			if (t.size() > tmpl.Prefix.size() && t.rfind(tmpl.Prefix, 0) == 0 && t.back() == '>')
			{
				std::string inner = t.substr(tmpl.Prefix.size(), t.size() - tmpl.Prefix.size() - 1);
				if (tmpl.Recurse)
					inner = TypeLabel(inner, vocab);
				std::string label = tmpl.Label;
				if (const size_t at = label.find("{}"); at != std::string::npos)
					label.replace(at, 2, inner);
				return label;
			}
		if (names.StripNamespace)
			if (const size_t colon = t.rfind("::"); colon != std::string::npos)
				t = t.substr(colon + 2);
		return StripSuffix(t, names.StripSuffix);
	}

	std::string ChordLabel(std::string_view expression, const Vocabulary& vocab)
	{
		const Chords& chords = vocab.Chord;
		if (chords.KeyPrefix.empty() && chords.Modifiers.empty())
			return std::string(TrimView(expression));
		const std::string e(expression);
		if (e.empty() || (!chords.None.empty() && e.find(chords.None) != std::string::npos))
			return {};
		std::string key;
		if (const size_t k = e.find(chords.KeyPrefix); !chords.KeyPrefix.empty() && k != std::string::npos)
		{
			const size_t from = k + chords.KeyPrefix.size();
			size_t end = from;
			while (end < e.size() && (std::isalnum((unsigned char)e[end]) || e[end] == '_'))
				end++;
			key = e.substr(from, end - from);
			if (const auto it = chords.Keys.find(key); it != chords.Keys.end())
				key = it->second;
		}
		std::string out;
		for (const auto& [token, label] : chords.Modifiers)
			if (e.find(token) != std::string::npos)
				out += label;
		return out + key;
	}

	std::string DefaultLabel(std::string_view value, const Vocabulary& vocab)
	{
		std::string v(TrimView(value));
		if (v.size() >= 2 && v.front() == '"' && v.back() == '"')
			return v.substr(1, v.size() - 2);
		v = StripFloatSuffix(v, true);
		// A brace initializer reads as a tuple: { 0.0, 1.0 } -> (0.0, 1.0).
		if (v.size() >= 2 && v.front() == '{' && v.back() == '}')
		{
			const std::string inner(TrimView(std::string_view(v).substr(1, v.size() - 2)));
			return inner.empty() ? std::string() : "(" + inner + ")";
		}
		for (const auto& [prefix, name] : vocab.Constructors)
			if (v.rfind(prefix, 0) == 0)
				return StripFloatSuffix(name + v.substr(prefix.size()), false);
		// A scoped value (Motion::Dynamic): the value's name.
		if (const size_t colon = v.rfind("::"); colon != std::string::npos && v.find('(') == std::string::npos && v.find('{') == std::string::npos)
			return v.substr(colon + 2);
		if (v == "{}")
			return {};
		return v;
	}

	std::string DisplayName(const Entry& e, const Vocabulary& vocab)
	{
		const Kind* kind = vocab.FindKind(e.Kind);
		if (!kind)
			return e.Name;
		std::string name = kind->Short ? ShortName(e.Name) : e.Name;
		for (const Variant& v : kind->Variants)
			if (HasFlag(e, v.Flag))
				name = StripSuffix(name, v.Strip);
		return name;
	}

	std::string KindLabel(const Entry& e, const Vocabulary& vocab)
	{
		const Kind* kind = vocab.FindKind(e.Kind);
		if (!kind)
			return e.Kind;
		for (const Variant& v : kind->Variants)
			if (!v.Label.empty() && HasFlag(e, v.Flag))
				return v.Label;
		return kind->Label;
	}

	namespace {

		// An entry's picture, as a paragraph of its own (`/` is the site's
		// root, whatever the page's folder).
		std::string Picture(const Entry& e, const Vocabulary& vocab)
		{
			return e.Image.empty() ? std::string() : "![" + md::DocLinkText(DisplayName(e, vocab)) + "](/" + e.Image + ")\n\n";
		}

		std::string IndexBody(const IndexPage& page, std::string_view project, const Database& db);

		// A manual page's body with each paragraph of only `![[index:<name>]]`
		// (outside a fenced block) replaced by that index's intro and blocks.
		std::string EmbedIndexes(std::string_view body, const Database& db, std::string_view project)
		{
			std::string out;
			std::string_view fence;
			std::string_view previous;
			size_t pos = 0;
			while (pos < body.size())
			{
				const size_t end = body.find('\n', pos);
				const std::string_view line = body.substr(pos, end == std::string_view::npos ? std::string_view::npos : end - pos);
				pos = end == std::string_view::npos ? body.size() : end + 1;
				const std::string_view t = TrimView(line);
				if (fence.empty() && (t.substr(0, 3) == "```" || t.substr(0, 3) == "~~~"))
					fence = t.substr(0, 3);
				else if (!fence.empty() && t.substr(0, 3) == fence)
					fence = {};
				else if (fence.empty() && TrimView(previous).empty() && t.size() > 5 && t.substr(0, 3) == "![[" && t.substr(t.size() - 2) == "]]"
					&& t.find("]]") == t.size() - 2)
				{
					const std::string_view next = pos < body.size() ? body.substr(pos, body.find('\n', pos) - pos) : std::string_view();
					const std::string id(t.substr(3, t.size() - 5));
					const std::string qualified = SplitProject(id).first.empty() && project != db.DefaultProject() ? Qualify(project, id) : id;
					if (const IndexPage* page = TrimView(next).empty() ? db.FindIndex(qualified) : nullptr)
					{
						out += IndexBody(*page, project, db);
						previous = {};
						continue;
					}
				}
				out += line;
				if (end != std::string_view::npos)
					out += '\n';
				previous = line;
			}
			return out;
		}

		// What an entry's page shows under its title and picture: a manual
		// page's body (its embedded indexes shown, when `embeds`); else the
		// kind line (when `kindLine`), the brief and body, the facts, the
		// children's tables and the see-also links.
		std::string EntryContent(const Entry& e, const Database& db, std::string_view live, bool kindLine, bool embeds)
		{
			const Vocabulary& vocab = db.VocabularyOf(e);
			const Kind* kind = vocab.FindKind(e.Kind);
			if (kind && kind->Page)
				return (embeds ? EmbedIndexes(e.Body, db, e.Project) : e.Body) + "\n";
			std::string md;
			// The kind line: the kind, the owner, the flags that change what a
			// user may do with it.
			std::string line = "*" + KindLabel(e, vocab) + "*";
			if (kind)
			{
				const std::string owner = e.Name.substr(0, e.Name.rfind('.'));
				for (const std::string& ownerKind : kind->Owners)
					if (const Entry* o = db.Resolve(ownerKind + ":" + owner, e.Project))
					{
						line += " of [[" + md::DocLinkText(o->Id) + "]]";
						break;
					}
			}
			for (const Tag& tag : vocab.Tags)
			{
				if (!HasFlag(e, tag.Flag))
					continue;
				if (!tag.Kinds.empty() && std::find(tag.Kinds.begin(), tag.Kinds.end(), e.Kind) == tag.Kinds.end())
					continue;
				line += " · " + (tag.Text.empty() ? tag.Flag : tag.Text);
			}
			if (kindLine)
				md += line + "\n\n";
			if (!e.Deprecated.empty())
				md += "> [!WARNING]\n> Deprecated: " + e.Deprecated + "\n\n";
			if (!e.Signature.empty() && kind && kind->HasSignature)
				md += md::CodeFence(e.Signature, kind->SignatureLanguage) + "\n\n";
			// A body that opens with the brief carries it (a game's description,
			// kept whole): the brief is not said twice.
			if (!e.Brief.empty() && e.Body.compare(0, e.Brief.size(), e.Brief) != 0)
				md += e.Brief + "\n\n";
			else if (e.Brief.empty() && e.Body.empty())
				md += "*No description yet.*\n\n";
			if (!e.Body.empty())
				md += e.Body + "\n\n";

			// The entry's own facts.
			std::vector<std::pair<std::string, std::string>> facts;
			const std::vector<Fact> kindFacts = kind ? kind->Facts : DefaultFacts();
			for (const Fact& f : kindFacts)
			{
				if (!f.Flag.empty() && !HasFlag(e, f.Flag))
					continue;
				// A fact shows when its field has a value (a chord and a script
				// name always), even if the value reads as nothing.
				std::string value;
				bool present = true;
				if (f.Value == "type")
				{
					present = !e.Type.empty();
					value = Code(TypeLabel(e.Type, vocab));
				}
				else if (f.Value == "default")
				{
					present = !e.Default.empty();
					value = Code(DefaultLabel(e.Default, vocab));
				}
				else if (f.Value == "range")
				{
					present = !e.Range.empty();
					value = RangeLabel(e.Range, vocab);
				}
				else if (f.Value == "chord")
					value = Code(ChordLabel(e.Default, vocab));
				else if (f.Value == "first-flag")
				{
					present = !e.Flags.empty();
					value = present ? Cell(e.Flags.front()) : std::string();
				}
				else if (f.Value == "script-name")
					value = Code(StripSuffix(e.Name.substr(0, e.Name.rfind('.')), vocab.Types.StripSuffix) + "." + ShortName(e.Name));
				else if (f.Value == "flag-suffix")
				{
					for (const std::string& flag : e.Flags)
						if (flag.size() >= f.Prefix.size() && flag.compare(0, f.Prefix.size(), f.Prefix) == 0)
							facts.push_back({ f.Label, flag.substr(f.Prefix.size()) });
					continue;
				}
				else
					present = false;
				if (value.empty() && !f.Empty.empty())
					value = f.Empty;
				if (present || f.Always)
					facts.push_back({ f.Label, value });
			}
			if (!facts.empty() || !live.empty())
			{
				md += "| | |\n|---|---|\n";
				for (const auto& [k, v] : facts)
					md += "| " + k + " | " + v + " |\n";
				if (!live.empty())
					md += std::string(live);
				md += "\n";
			}

			// The children, each in the first of the kind's tables it fits.
			if (kind && !kind->Sections.empty())
			{
				std::vector<std::vector<const Entry*>> groups(kind->Sections.size());
				for (const Entry* c : db.Children(e))
					for (size_t s = 0; s < kind->Sections.size(); s++)
						if (Selected(*c, kind->Sections[s].Selects))
						{
							groups[s].push_back(c);
							break;
						}
				for (size_t s = 0; s < kind->Sections.size(); s++)
				{
					if (groups[s].empty())
						continue;
					const ChildSection& section = kind->Sections[s];
					md += "## " + section.Title + "\n\n" + Table(section.Columns);
					for (const Entry* c : groups[s])
						md += Row(section.Columns, *c, vocab);
					md += "\n";
				}
			}
			// An entry whose type is one of the project's (an enum) lists its values.
			if (kind && !kind->TypeValuesKind.empty() && !e.Type.empty())
				if (const Entry* t = db.Resolve(kind->TypeValuesKind + ":" + TypeLabel(e.Type, vocab), e.Project))
				{
					md += "## " + kind->TypeValuesTitle + "\n\n" + Table(kind->TypeValuesColumns);
					for (const Entry* c : db.Children(*t))
						md += Row(kind->TypeValuesColumns, *c, vocab);
					md += "\n";
				}
			if (!e.SeeAlso.empty())
			{
				md += "## See also\n\n";
				for (const std::string& see : e.SeeAlso)
					md += "- [[" + md::DocLinkText(see) + "]]\n";
				md += "\n";
			}
			return md;
		}

	} // namespace

	std::string PageMarkdown(const Entry& e, const Database& db, std::string_view live)
	{
		const Vocabulary& vocab = db.VocabularyOf(e);
		return "# " + DisplayName(e, vocab) + "\n\n" + Picture(e, vocab) + EntryContent(e, db, live, true, true);
	}

	namespace {

		std::string IndexBody(const IndexPage& page, std::string_view project, const Database& db)
		{
			const Vocabulary& vocab = db.VocabularyOf(std::string(project));
			std::string md;
			if (!page.Intro.empty())
				md += page.Intro + "\n\n";
			for (const IndexBlock& block : page.Blocks)
			{
				std::vector<const Entry*> rows;
				for (const Entry& e : db.All())
					if (e.Project == project && Selected(e, block.Selects))
						rows.push_back(&e);
				std::stable_sort(rows.begin(), rows.end(), [&](const Entry* a, const Entry* b) { return DisplayName(*a, vocab) < DisplayName(*b, vocab); });
				if (block.Sort == "name")
					std::stable_sort(rows.begin(), rows.end(), [](const Entry* a, const Entry* b) { return a->Name < b->Name; });
				else if (block.Sort == "first-flag")
					std::stable_sort(rows.begin(), rows.end(), [](const Entry* a, const Entry* b) {
						return (a->Flags.empty() ? std::string() : a->Flags.front()) < (b->Flags.empty() ? std::string() : b->Flags.front());
					});
				else if (block.Sort == "order")
					std::stable_sort(rows.begin(), rows.end(), [](const Entry* a, const Entry* b) { return a->Order < b->Order; });
				if (rows.empty() && block.SkipEmpty)
					continue;
				if (block.Layout == "sections")
				{
					// Each entry a section: under the block's heading a level
					// below it. The kind line only where the block lists more
					// than one kind (its heading says what one kind is).
					if (!block.Heading.empty())
						md += "## " + block.Heading + "\n\n";
					if (!block.Intro.empty())
						md += block.Intro + "\n\n";
					const int level = block.Heading.empty() ? 2 : 3;
					bool several = false;
					for (const Select& sel : block.Selects)
						several = several || sel.Kind.empty() || sel.Kind != block.Selects.front().Kind;
					for (const Entry* e : rows)
					{
						const Vocabulary& own = db.VocabularyOf(*e);
						md += std::string(level, '#') + " [[" + md::DocLinkText(e->Id) + "|" + md::DocLinkText(DisplayName(*e, own)) + "]]\n\n";
						md += Picture(*e, own);
						md += ShiftHeadings(EntryContent(*e, db, {}, several, false), level - 1) + "\n";
					}
					continue;
				}
				if (block.Group == "prefix")
				{
					std::string group = "\x01";
					for (const Entry* e : rows)
					{
						const std::string prefix = e->Name.substr(0, e->Name.find('.'));
						if (prefix != group)
						{
							group = prefix;
							md += "\n## " + prefix + "\n\n" + Table(block.Columns);
						}
						md += Row(block.Columns, *e, vocab);
					}
					md += "\n";
					continue;
				}
				if (!block.Heading.empty())
					md += "## " + block.Heading + "\n\n";
				if (!block.Intro.empty())
					md += block.Intro + "\n\n";
				md += Table(block.Columns);
				for (const Entry* e : rows)
					md += Row(block.Columns, *e, vocab);
				md += "\n";
			}
			return md;
		}

	} // namespace

	std::string IndexMarkdown(std::string_view id, const Database& db)
	{
		const IndexPage* page = db.FindIndex(id);
		if (!page)
			return {};
		const std::string project(SplitProject(id).first.empty() ? db.DefaultProject() : std::string(SplitProject(id).first));
		return "# " + page->Title + "\n\n" + IndexBody(*page, project, db);
	}

	std::string ShiftHeadings(std::string_view md, int by)
	{
		if (by <= 0)
			return std::string(md);
		std::string out;
		out.reserve(md.size() + 64);
		std::string_view fence;
		size_t pos = 0;
		while (pos < md.size())
		{
			const size_t end = md.find('\n', pos);
			std::string_view line = md.substr(pos, end == std::string_view::npos ? std::string_view::npos : end - pos);
			pos = end == std::string_view::npos ? md.size() : end + 1;
			size_t indent = 0;
			while (indent < line.size() && indent < 3 && line[indent] == ' ')
				indent++;
			const std::string_view t = line.substr(indent);
			size_t hashes = 0;
			while (hashes < t.size() && t[hashes] == '#')
				hashes++;
			if (fence.empty() && (t.substr(0, 3) == "```" || t.substr(0, 3) == "~~~"))
				fence = t.substr(0, 3);
			else if (!fence.empty() && t.substr(0, 3) == fence)
				fence = {};
			else if (fence.empty() && hashes >= 1 && hashes <= 6 && (hashes == t.size() || t[hashes] == ' ' || t[hashes] == '\t'))
			{
				out += std::string(line.substr(0, indent)) + std::string(std::min<size_t>(hashes + by, 6), '#') + std::string(t.substr(hashes));
				if (end != std::string_view::npos)
					out += '\n';
				continue;
			}
			out += line;
			if (end != std::string_view::npos)
				out += '\n';
		}
		return out;
	}

	namespace {

		std::string HomeOf(const Database& db, std::string_view project, const std::vector<Section>& sections, std::string_view title, std::string_view intro)
		{
			std::string md = "# " + std::string(title) + "\n\n" + std::string(intro) + "\n\n";
			for (const Section& section : sections)
			{
				const std::vector<const Entry*> pages = SectionPages(db, project, section.Id);
				if (pages.empty())
					continue;
				md += "## " + section.Title + "\n\n";
				for (const Entry* page : pages)
					md += "- [[" + md::DocLinkText(page->Id) + "]]" + (page->Brief.empty() ? "" : " - " + page->Brief) + "\n";
				md += "\n";
			}
			std::vector<std::string> indexes;
			for (const auto& [id, page] : db.IndexPages())
				if (page->Listed && SplitProject(id).first == (project == db.DefaultProject() ? std::string_view() : project))
					indexes.push_back(id);
			if (!indexes.empty())
			{
				md += "## Reference\n\n";
				for (const std::string& id : indexes)
					md += "- [[" + id + "]]\n";
			}
			return md;
		}

	} // namespace

	std::string HomeMarkdown(const Database& db, const std::vector<Section>& sections, std::string_view title, std::string_view intro)
	{
		std::string md = HomeOf(db, db.DefaultProject(), sections, title, intro);
		if (db.Projects().size() > 1)
		{
			md += "\n## Projects\n\n";
			for (const Reach& p : db.Projects())
				if (p.Project != db.DefaultProject())
					md += "- [[" + Qualify(p.Project, "home") + "|" + p.Project + (p.Version.empty() ? "" : " " + p.Version) + "]]\n";
		}
		return md;
	}

	std::string ProjectHomeMarkdown(const Database& db, std::string_view project)
	{
		std::string version;
		for (const Reach& p : db.Projects())
			if (p.Project == project)
				version = p.Version;
		return HomeOf(db, project, db.SectionsOf(project), std::string(project) + (version.empty() ? "" : " " + version), "");
	}

	std::vector<const Entry*> SectionPages(const Database& db, std::string_view sectionId)
	{
		return SectionPages(db, db.DefaultProject(), sectionId);
	}

	std::vector<const Entry*> SectionPages(const Database& db, std::string_view project, std::string_view sectionId)
	{
		std::vector<const Entry*> out;
		for (const Entry& e : db.All())
			if (e.Section == sectionId && e.Project == project)
				if (const Kind* kind = db.VocabularyOf(e).FindKind(e.Kind); kind && kind->Page)
					out.push_back(&e);
		std::stable_sort(out.begin(), out.end(), [](const Entry* a, const Entry* b) {
			return a->Order != b->Order ? a->Order < b->Order : a->Name < b->Name;
		});
		return out;
	}

	namespace {

		std::string SitePathIn(std::string_view id, const Vocabulary& vocab, std::string_view projectFolder)
		{
			const std::string root = projectFolder.empty() ? std::string() : std::string(projectFolder) + "/";
			if (id.empty() || id == "home")
				return root + "index.html";
			const size_t colon = id.find(':');
			if (colon == std::string_view::npos)
				return root + "index.html";
			std::string kind(id.substr(0, colon));
			std::string_view name = id.substr(colon + 1);
			if (const Kind* k = vocab.FindKind(kind))
				kind = k->Folder;
			// A name's '/' is a folder and a leading '@' is dropped
			// (`@std/csv` -> `std/csv`); a file name keeps letters, digits,
			// '.', '-' and '_', "::" is '.' (`loom::Pool` -> `loom.Pool`), and
			// any other byte is "~XX", its hex. That gives `a::b` and `a.b`,
			// or `@a` and `a`, one path, so a project's distinct paths are
			// checked, not built in (PathCollisions). A segment that would be
			// "", "." or ".." is escaped byte by byte: no page is written
			// outside its kind's folder.
			if (name.size() > 1 && name.front() == '@')
				name.remove_prefix(1);
			static constexpr char kHex[] = "0123456789ABCDEF";
			auto escape = [](std::string& out, unsigned char c) {
				out += '~';
				out += kHex[c >> 4];
				out += kHex[c & 15];
			};
			std::string out;
			size_t segment = 0;
			for (size_t i = 0; i <= name.size(); i++)
			{
				if (i < name.size() && name[i] != '/')
					continue;
				const std::string_view part = name.substr(segment, i - segment);
				std::string mapped;
				for (size_t k = 0; k < part.size(); k++)
				{
					const unsigned char c = (unsigned char)part[k];
					if (c == ':' && k + 1 < part.size() && part[k + 1] == ':')
					{
						mapped += '.';
						k++;
					}
					else if (std::isalnum(c) || c == '.' || c == '-' || c == '_')
						mapped += (char)c;
					else
						escape(mapped, c);
				}
				if (mapped.empty() || mapped == "." || mapped == "..")
				{
					if (part.empty())
						out += "~";
					for (unsigned char c : part)
						escape(out, c);
				}
				else
					out += mapped;
				if (i < name.size())
					out += '/';
				segment = i + 1;
			}
			return root + kind + "/" + out + ".html";
		}

		// A project's folder in a combined site: its name, escaped as a file
		// name.
		std::string ProjectFolder(std::string_view project)
		{
			std::string out;
			for (unsigned char c : project)
				out += std::isalnum(c) || c == '.' || c == '-' || c == '_' ? (char)c : '_';
			return out;
		}

	} // namespace

	std::string SitePath(std::string_view id, const Database& db)
	{
		const auto [project, local] = SplitProject(id);
		if (project.empty() || project == db.DefaultProject())
			return SitePathIn(local, db.VocabularyOf(db.DefaultProject()), {});
		return SitePathIn(local, db.VocabularyOf(project), ProjectFolder(project));
	}

	PagePlace PagePath(std::string_view id, const Database& db)
	{
		const auto [project, local] = SplitProject(id);
		PagePlace place;
		place.Project = project.empty() ? db.DefaultProject() : std::string(project);
		place.Folder = ProjectFolder(place.Project);
		if (local.empty() || local == "home")
			return place;
		place.Path = SitePathIn(local, db.VocabularyOf(place.Project), {});
		if (place.Path.size() >= 5 && place.Path.compare(place.Path.size() - 5, 5, ".html") == 0)
			place.Path.resize(place.Path.size() - 5);
		return place;
	}

	bool IsRelativePageLink(std::string_view target)
	{
		const std::string_view file = md::SplitAnchor(target).first;
		if (file.empty() || file.front() == '/' || file.find("://") != std::string_view::npos || file.rfind("mailto:", 0) == 0)
			return false;
		return file.size() > 3 && file.substr(file.size() - 3) == ".md";
	}

	namespace {

		// A source path without its ":line".
		std::string_view SourceFile(std::string_view source)
		{
			const size_t colon = source.rfind(':');
			if (colon != std::string_view::npos && colon + 1 < source.size()
				&& std::all_of(source.begin() + (std::ptrdiff_t)colon + 1, source.end(), [](char c) { return std::isdigit((unsigned char)c) != 0; }))
				return source.substr(0, colon);
			return source;
		}

		// `dir/relative` with "." and ".." folded; "" when it climbs out of
		// the project.
		std::string JoinPath(std::string_view dir, std::string_view relative)
		{
			std::vector<std::string> parts;
			auto push = [&](std::string_view path) {
				size_t at = 0;
				while (at <= path.size())
				{
					const size_t slash = path.find('/', at);
					const std::string_view part = path.substr(at, slash == std::string_view::npos ? std::string_view::npos : slash - at);
					if (part == "..")
					{
						if (parts.empty())
							return false;
						parts.pop_back();
					}
					else if (!part.empty() && part != ".")
						parts.emplace_back(part);
					if (slash == std::string_view::npos)
						break;
					at = slash + 1;
				}
				return true;
			};
			if (!push(dir) || !push(relative))
				return {};
			std::string out;
			for (const std::string& part : parts)
				out += (out.empty() ? "" : "/") + part;
			return out;
		}

	} // namespace

	std::string RelativePageTarget(const Entry& from, std::string_view target, const Database& db)
	{
		if (!IsRelativePageLink(target))
			return {};
		const auto [file, anchor] = md::SplitAnchor(target);
		const std::string_view fromFile = SourceFile(from.Source);
		const size_t slash = fromFile.rfind('/');
		const std::string path = JoinPath(slash == std::string_view::npos ? std::string_view() : fromFile.substr(0, slash), file);
		if (path.empty())
			return {};
		for (const Entry& e : db.All())
		{
			if (e.Project != from.Project || SourceFile(e.Source) != path)
				continue;
			if (const Kind* kind = db.VocabularyOf(e).FindKind(e.Kind); kind && kind->Page)
				return e.Id + (anchor.empty() ? std::string() : "#" + std::string(anchor));
		}
		return {};
	}

	std::vector<std::string> PathCollisions(const Database& db)
	{
		std::vector<std::string> ids;
		for (const Entry& e : db.All())
			ids.push_back(e.Id);
		for (const auto& [id, page] : db.IndexPages())
			ids.push_back(id);
		std::sort(ids.begin(), ids.end());
		ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
		std::map<std::string, std::string> first;
		std::vector<std::string> out;
		for (const std::string& id : ids)
		{
			std::string path = SitePath(id, db);
			auto [it, added] = first.emplace(path, id);
			if (!added)
				out.push_back(it->second + " and " + id + " are both " + path);
		}
		return out;
	}

	std::string SitePath(std::string_view id)
	{
		const auto [project, local] = SplitProject(id);
		const Vocabulary general = Vocabulary::General();
		return SitePathIn(local, general, ProjectFolder(project));
	}

} // namespace lantern::doc
