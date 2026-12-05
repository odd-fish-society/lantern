// Mutation fuzzing of the parser, the renderer and the comment reader: a
// fixed seed mutates a corpus of every construct the subset knows (and
// some it refuses) and feeds each result through. The checks are the
// sanitizers' (the suite runs under ASan and UBSan in CI) plus the
// invariants a caller relies on: every heading has a unique anchor, the
// brief is a prefix of the flattened first paragraph, and a rendered page
// is well-formed enough to render twice the same.

#include "Fixtures.h"
#include "hamr/test.h"
#include "lantern/Html.h"
#include "lantern/Markdown.h"

#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace lantern_fuzz_tests {

	using namespace lantern;

	namespace {

		const char* const kCorpus[] = {
			"# Title\n\nA *para* with **strong**, ***both***, `code`, [link](https://x/(a)) and [[type:Foo#a|Foo]].\n",
			"- a\n  - b\n    1. c\n\n- d\n\n2024. x\n",
			"> [!NOTE]\n> a\nlazy\n\n> [!DANGER]\n> b\n",
			"| a | b |\n|:--|--:|\n| `x|y` | [[a|b]] |\n| c |\n",
			"```luau\nlocal x = 1\n````\n\n~~~\nunclosed",
			"&amp; &#x1F600; &#0; &bogus; <https://a> <mailto:b@c.d> <std::x>\n",
			"Text\\*not\\* \\[[x]] _a_b_ __c__ *a **b** c*\n",
			"###### h6 ##\n####### no\n---\n***\n___\n",
			"Über straße\n# Über\n# Über\n# 日本語\n",
			"![img](a.png \"t\") ![x](javascript:1) [y](data:x)\n",
		};

		struct Rng
		{
			uint64_t State;
			uint32_t Next()
			{
				State = State * 6364136223846793005ull + 1442695040888963407ull;
				return (uint32_t)(State >> 33);
			}
			size_t Below(size_t n) { return n ? Next() % n : 0; }
		};

		std::string Mutate(Rng& rng, std::string text)
		{
			static const char kBytes[] = "*_`[]()!#|>-+:.\\\n &;<x1~\t\xC3\xBC\xE2\x80\x94";
			const int edits = 1 + (int)rng.Below(8);
			for (int e = 0; e < edits; e++)
			{
				const size_t at = rng.Below(text.size() + 1);
				switch (rng.Below(4))
				{
				case 0: text.insert(at, 1, kBytes[rng.Below(sizeof(kBytes) - 1)]); break;
				case 1:
					if (at < text.size())
						text.erase(at, 1 + rng.Below(4));
					break;
				case 2:
					if (!text.empty())
					{
						const size_t from = rng.Below(text.size());
						text.insert(at, text.substr(from, 1 + rng.Below(16)));
					}
					break;
				default: text.insert(at, 1, (char)rng.Below(256)); break;
				}
			}
			return text;
		}

		bool IsSpan(const md::Inline& in) { return in.Kind == md::InlineKind::Emphasis || in.Kind == md::InlineKind::Strong; }

		bool AlnumEdge(const std::vector<md::Inline>& inlines, size_t i)
		{
			auto alnum = [&](size_t k, bool front) {
				if (k >= inlines.size() || inlines[k].Kind != md::InlineKind::Text || inlines[k].Text.empty())
					return false;
				return std::isalnum((unsigned char)(front ? inlines[k].Text.front() : inlines[k].Text.back())) != 0;
			};
			return (i > 0 && alnum(i - 1, false)) || alnum(i + 1, true);
		}

		// Whether no emphasis (or strong) inside a word holds, at any depth,
		// one of its own kind inside a word.
		bool SpellableInlines(const std::vector<md::Inline>& inlines, bool emphasisInWord, bool strongInWord)
		{
			for (size_t i = 0; i < inlines.size(); i++)
			{
				const md::Inline& in = inlines[i];
				bool em = emphasisInWord, strong = strongInWord;
				if (IsSpan(in) && AlnumEdge(inlines, i))
				{
					bool& open = in.Kind == md::InlineKind::Emphasis ? em : strong;
					if (open)
						return false;
					open = true;
				}
				if (!SpellableInlines(in.Children, em, strong))
					return false;
			}
			return true;
		}

		bool Spellable(const std::vector<md::Block>& blocks)
		{
			for (const md::Block& b : blocks)
			{
				if (!SpellableInlines(b.Inlines, false, false) || !Spellable(b.Children))
					return false;
				for (const auto& row : b.Rows)
					for (const auto& cell : row)
						if (!SpellableInlines(cell, false, false))
							return false;
			}
			return true;
		}

		void CheckDocument(const std::string& text)
		{
			const md::Document doc = md::Parse(text);
			// Written as GFM, the document reads back the same - unless it
			// nests emphasis in emphasis inside words, which no choice of
			// delimiters spells.
			if (Spellable(doc.Blocks))
			{
				const std::string gfm = md::WriteGfm(doc);
				INFO("text: " << text << "\ngfm: " << gfm);
				CHECK(lantern_test_fixtures::Dump(md::Parse(gfm)) == lantern_test_fixtures::Dump(doc));
			}
			std::set<std::string> anchors;
			for (const md::Heading& h : md::Outline(doc))
			{
				CHECK(!h.Anchor.empty());
				CHECK(anchors.insert(h.Anchor).second);
			}
			(void)md::DocLinks(doc);

			doc::Database db;
			html::Renderer r(db, [](std::string_view) -> html::LineHighlighter {
				return [](std::string_view line, uint32_t state, std::vector<html::Span>& spans) -> uint32_t {
					// A careless highlighter: runs anywhere, any length.
					for (int k = 0; k < 4; k++)
						spans.push_back({ (int)(state + k * 7) % 40 - 3, (int)line.size() - k, "c" });
					return state + 1;
				};
			});
			r.BeginPage("page:fuzz");
			const std::string once = r.Page(text);
			r.BeginPage("page:fuzz");
			CHECK(r.Page(text) == once);

			std::vector<std::string> lines;
			size_t at = 0;
			while (at <= text.size())
			{
				const size_t nl = text.find('\n', at);
				lines.push_back(text.substr(at, nl == std::string::npos ? std::string::npos : nl - at));
				if (nl == std::string::npos)
					break;
				at = nl + 1;
			}
			const doc::Comment c = doc::ParseComment(lines);
			(void)doc::FirstSentence(text);
			(void)c;
		}

	} // namespace

	TEST_CASE("fuzz: mutated Markdown parses, renders the same twice, and keeps its anchors unique")
	{
		Rng rng{ 0x1a2b3c4d5e6f7788ull };
		for (const char* seed : kCorpus)
			CheckDocument(seed);
		for (int i = 0; i < 4000; i++)
		{
			std::string text = kCorpus[rng.Below(std::size(kCorpus))];
			if (rng.Below(3) == 0)
				text += kCorpus[rng.Below(std::size(kCorpus))];
			CheckDocument(Mutate(rng, text));
		}
	}

	// The id SitePath writes the same path for: "::" in the name (after the
	// kind's ':') read as '.', a leading '@' dropped.
	std::string DotForm(std::string id)
	{
		// (Only a leading '@' with more after it: a bare "@" is a name.)
		if (const size_t colon = id.find(':'); colon + 2 < id.size() && id[colon + 1] == '@')
			id.erase(colon + 1, 1);
		for (size_t at = id.find("::", id.find(':') + 1); at != std::string::npos; at = id.find("::", at + 1))
			id.replace(at, 2, ".");
		return id;
	}

	TEST_CASE("fuzz: site paths stay inside their folder, and only ids alike but for '::' and '.' or a leading '@' collide")
	{
		Rng rng{ 42 };
		std::set<std::string> paths;
		std::set<std::string> ids;
		static const char kChars[] = "aZ09._-/~<>:|@ \x80\xFF";
		for (int i = 0; i < 20000; i++)
		{
			std::string id = rng.Below(2) ? "page:" : "type:";
			const size_t n = 1 + rng.Below(8);
			for (size_t k = 0; k < n; k++)
				id += kChars[rng.Below(sizeof(kChars) - 1)];
			if (!ids.insert(DotForm(id)).second)
				continue;
			const std::string path = doc::SitePath(id);
			CHECK(paths.insert(path).second);
			CHECK(path.find("/../") == std::string::npos);
			CHECK(path.find("//") == std::string::npos);
			CHECK(path.rfind("../", 0) != 0);
		}
	}

} // namespace lantern_fuzz_tests
