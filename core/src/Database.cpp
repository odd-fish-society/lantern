// The merged database: its projects, its lookups (an id, a link from inside a
// project, an owner's children, the entries linking an id) and its search.

#include "Internal.h"

#include <algorithm>
#include <cctype>

namespace lantern::doc {

	std::pair<std::string_view, std::string_view> SplitProject(std::string_view id)
	{
		const size_t colon = id.find(':');
		const size_t slash = id.find('/');
		if (slash == std::string_view::npos || (colon != std::string_view::npos && slash > colon))
			return { {}, id };
		return { id.substr(0, slash), id.substr(slash + 1) };
	}

	std::string Qualify(std::string_view project, std::string_view id)
	{
		return project.empty() ? std::string(id) : std::string(project) + "/" + std::string(id);
	}

	void Database::AddFile(DatabaseFile file)
	{
		if (!m_HasDefault)
		{
			m_HasDefault = true;
			m_DefaultProject = file.Project;
		}
		// A database that names no project is the default project's.
		if (file.Project.empty())
			file.Project = m_DefaultProject;
		if (std::none_of(m_Projects.begin(), m_Projects.end(), [&](const Reach& r) { return r.Project == file.Project; }))
			m_Projects.push_back({ file.Project, file.Version });
		if (!file.Vocab.Empty() && !m_Vocabularies.count(file.Project))
			m_Vocabularies.emplace(file.Project, std::move(file.Vocab));
		if (!file.Sections.empty() && !m_Sections.count(file.Project))
			m_Sections.emplace(file.Project, std::move(file.Sections));
		AddEntries(std::move(file.Entries), file.Project);
		UpdateIndexPages();
	}

	void Database::Add(std::vector<Entry> entries)
	{
		if (!m_HasDefault)
			m_HasDefault = true;
		AddEntries(std::move(entries), m_DefaultProject);
		UpdateIndexPages();
	}

	void Database::AddEntries(std::vector<Entry> entries, const std::string& project)
	{
		// The default project's ids stay as written; another's are qualified.
		const std::string prefix = project == m_DefaultProject ? std::string() : project;
		const Vocabulary& vocab = VocabularyOf(project);
		for (Entry& e : entries)
		{
			e.Project = project;
			if (!prefix.empty() && SplitProject(e.Id).first.empty())
				e.Id = Qualify(prefix, e.Id);
			if (m_Index.count(e.Id))
			{
				m_Duplicates.push_back(e.Id);
				continue;
			}
			const size_t at = m_Entries.size();
			m_Index.emplace(e.Id, at);
			const Kind* kind = vocab.FindKind(e.Kind);
			if (kind && kind->Child)
			{
				const std::string_view local = SplitProject(e.Id).second;
				const size_t colon = local.find(':');
				const size_t dot = local.rfind('.');
				if (colon != std::string_view::npos && dot != std::string_view::npos && dot > colon)
					m_Children[Qualify(prefix, local.substr(colon + 1, dot - colon - 1))].push_back(at);
			}
			// Each id the entry links, once (its text, then its see-also),
			// resolved as the renderer resolves it.
			std::vector<std::string> links = LinkIds(e.Brief + "\n" + e.Body);
			links.insert(links.end(), e.SeeAlso.begin(), e.SeeAlso.end());
			// A target not added yet is kept under the id the renderer will
			// resolve it to: this project's, and as written.
			std::vector<std::string> keys;
			for (const std::string& link : links)
			{
				if (const Entry* target = Resolve(link, project))
					keys.push_back(target->Id);
				else
				{
					if (!prefix.empty() && SplitProject(link).first.empty())
						keys.push_back(Qualify(prefix, link));
					keys.push_back(link);
				}
			}
			links = std::move(keys);
			std::sort(links.begin(), links.end());
			links.erase(std::unique(links.begin(), links.end()), links.end());
			for (const std::string& link : links)
				if (link != e.Id)
					m_Backlinks[link].push_back(at);
			m_Entries.push_back(std::move(e));
		}
	}

	void Database::Clear()
	{
		m_Entries.clear();
		m_Index.clear();
		m_Children.clear();
		m_Backlinks.clear();
		m_Duplicates.clear();
		m_DefaultProject.clear();
		m_HasDefault = false;
		m_Projects.clear();
		m_Vocabularies.clear();
		m_Sections.clear();
		m_IndexPages.clear();
	}

	bool Database::HasProject(std::string_view project) const
	{
		return project == m_DefaultProject || std::any_of(m_Projects.begin(), m_Projects.end(), [&](const Reach& r) { return r.Project == project; });
	}

	const std::vector<Section>& Database::SectionsOf(std::string_view project) const
	{
		const auto it = m_Sections.find(project);
		return it == m_Sections.end() ? m_NoSections : it->second;
	}

	const Entry* Database::Find(std::string_view id) const
	{
		const auto it = m_Index.find(id);
		return it == m_Index.end() ? nullptr : &m_Entries[it->second];
	}

	const Entry* Database::Resolve(std::string_view id, std::string_view project) const
	{
		if (!project.empty() && project != m_DefaultProject && SplitProject(id).first.empty())
			if (const Entry* e = Find(Qualify(project, id)))
				return e;
		if (const auto [p, local] = SplitProject(id); !p.empty() && p == m_DefaultProject)
			return Find(local);
		return Find(id);
	}

	const Vocabulary& Database::VocabularyOf(std::string_view project) const
	{
		const auto it = m_Vocabularies.find(project);
		return it == m_Vocabularies.end() ? m_General : it->second;
	}

	namespace {

		bool HasFlag(const Entry& e, std::string_view flag)
		{
			return std::find(e.Flags.begin(), e.Flags.end(), flag) != e.Flags.end();
		}

	} // namespace

	// Whether an entry is one an index or a child table selects.
	bool Selected(const Entry& e, const std::vector<Select>& selects)
	{
		for (const Select& s : selects)
		{
			if (!s.Kind.empty() && e.Kind != s.Kind)
				continue;
			if (!s.Flag.empty() && !HasFlag(e, s.Flag))
				continue;
			if (!s.NoFlag.empty() && HasFlag(e, s.NoFlag))
				continue;
			if (s.Documented && e.Brief.empty())
				continue;
			if (s.TopLevel && e.Name.find('.') != std::string::npos)
				continue;
			return true;
		}
		return false;
	}

	void Database::UpdateIndexPages()
	{
		m_IndexPages.clear();
		std::vector<std::string> projects;
		for (const Reach& r : m_Projects)
			projects.push_back(r.Project);
		if (projects.empty())
			projects.push_back(m_DefaultProject);
		for (const std::string& project : projects)
			for (size_t at = 0; at < VocabularyOf(project).Indexes.size(); at++)
			{
				const IndexPage& page = VocabularyOf(project).Indexes[at];
				// A page that would list nothing is left out.
				bool any = false;
				for (const Entry& e : m_Entries)
				{
					if (e.Project != project)
						continue;
					for (const IndexBlock& b : page.Blocks)
						any = any || Selected(e, b.Selects);
					if (any)
						break;
				}
				if (any)
					m_IndexPages.push_back({ project == m_DefaultProject ? page.Id : Qualify(project, page.Id), project, at });
			}
	}

	std::vector<std::pair<std::string, const IndexPage*>> Database::IndexPages() const
	{
		std::vector<std::pair<std::string, const IndexPage*>> out;
		for (const IndexRef& ref : m_IndexPages)
			out.push_back({ ref.Id, &VocabularyOf(ref.Project).Indexes[ref.At] });
		return out;
	}

	const IndexPage* Database::FindIndex(std::string_view id) const
	{
		for (const IndexRef& ref : m_IndexPages)
			if (ref.Id == id)
				return &VocabularyOf(ref.Project).Indexes[ref.At];
		return nullptr;
	}

	std::vector<const Entry*> Database::Children(const Entry& owner) const
	{
		return ChildrenIn(owner.Project == m_DefaultProject ? std::string_view() : std::string_view(owner.Project), owner.Name);
	}

	std::vector<const Entry*> Database::ChildrenIn(std::string_view project, std::string_view ownerName) const
	{
		std::vector<const Entry*> out;
		if (const auto it = m_Children.find(Qualify(project, ownerName)); it != m_Children.end())
			for (size_t at : it->second)
				out.push_back(&m_Entries[at]);
		return out;
	}

	std::vector<const Entry*> Database::Backlinks(std::string_view id) const
	{
		std::vector<const Entry*> out;
		if (const auto it = m_Backlinks.find(id); it != m_Backlinks.end())
			for (size_t at : it->second)
				out.push_back(&m_Entries[at]);
		return out;
	}

	int MatchScore(std::string_view query, std::string_view text)
	{
		if (query.empty())
			return 1;
		auto lower = [](char c) { return (char)std::tolower((unsigned char)c); };
		// A contiguous match ranks above a scattered one; a match at the
		// start or after a separator ranks above one mid-word.
		std::string q, t;
		for (char c : query)
			q += lower(c);
		for (char c : text)
			t += lower(c);
		if (const size_t at = t.find(q); at != std::string::npos)
		{
			int score = 1000 - (int)std::min<size_t>(at, 200) - (int)std::min<size_t>(t.size(), 200) / 4;
			if (at == 0 || !std::isalnum((unsigned char)t[at - 1]))
				score += 300;
			if (t.size() == q.size())
				score += 500;
			return score;
		}
		int score = 0;
		size_t ti = 0;
		for (size_t qi = 0; qi < q.size(); qi++)
		{
			const size_t at = t.find(q[qi], ti);
			if (at == std::string::npos)
				return 0;
			score += at == ti ? 8 : 2;
			if (at == 0 || !std::isalnum((unsigned char)t[at - 1]))
				score += 6;
			ti = at + 1;
		}
		return std::max(1, score);
	}

	std::vector<const Entry*> Database::Search(std::string_view query, size_t limit, std::string_view kindPrefix) const
	{
		std::vector<std::pair<int, const Entry*>> scored;
		for (const Entry& e : m_Entries)
		{
			const std::string_view local = SplitProject(e.Id).second;
			if (!kindPrefix.empty() && local.compare(0, kindPrefix.size(), kindPrefix) != 0)
				continue;
			const Vocabulary& vocab = VocabularyOf(e);
			const std::string name = DisplayName(e, vocab);
			int score = std::max(MatchScore(query, name) * 4, MatchScore(query, e.Name) * 4);
			if (score == 0 && query.size() >= 3)
				score = MatchScore(query, e.Brief) > 900 ? 300 : 0;
			if (score == 0)
				continue;
			if (const Kind* kind = vocab.FindKind(e.Kind))
				score += kind->Search;
			if (e.Brief.empty() && e.Body.empty())
				score -= 100;
			scored.push_back({ score, &e });
		}
		std::stable_sort(scored.begin(), scored.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
		std::vector<const Entry*> out;
		for (size_t i = 0; i < scored.size() && i < limit; i++)
			out.push_back(scored[i].second);
		return out;
	}

} // namespace lantern::doc
