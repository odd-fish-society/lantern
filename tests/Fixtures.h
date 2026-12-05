#pragma once

// The suite's fixtures, compiled in (tests/fixtures/).

#include "lantern/DocModel.h"
#include "lantern/Markdown.h"
#include "lantern_fixtures.embed.h"

#include <string>
#include <string_view>

namespace lantern_test_fixtures {

	// A parsed document's structure as text (no lines, no diagnostics): two
	// documents with the same dump read the same.
	inline void DumpInlines(const std::vector<lantern::md::Inline>& inlines, std::string& out)
	{
		for (const lantern::md::Inline& in : inlines)
		{
			out += "(" + std::to_string((int)in.Kind) + " '" + in.Text + "' '" + in.Target + "' ";
			DumpInlines(in.Children, out);
			out += ")";
		}
	}

	inline void DumpBlocks(const std::vector<lantern::md::Block>& blocks, std::string& out)
	{
		for (const lantern::md::Block& b : blocks)
		{
			out += "[" + std::to_string((int)b.Kind) + " L" + std::to_string(b.Level) + (b.Ordered ? " o" + std::to_string(b.Start) : "")
				+ (b.Tight ? " t" : "") + " '" + b.Info + "' '" + (b.Kind == lantern::md::BlockKind::Code ? b.Text : std::string()) + "' #" + b.Anchor + " ";
			DumpInlines(b.Inlines, out);
			for (const auto& row : b.Rows)
			{
				out += " |";
				for (const auto& cell : row)
				{
					DumpInlines(cell, out);
					out += "|";
				}
			}
			for (lantern::md::Align a : b.Aligns)
				out += std::to_string((int)a);
			DumpBlocks(b.Children, out);
			out += "]\n";
		}
	}

	inline std::string Dump(const lantern::md::Document& doc)
	{
		std::string out;
		DumpBlocks(doc.Blocks, out);
		return out;
	}

	// TinyEngine's vocabulary (what its docs.cluau declares), the richest a
	// project has: the page cases read through it.
	inline lantern::doc::Vocabulary TinyEngineVocabulary()
	{
		for (size_t i = 0; i < lantern_fixtures_count; i++)
			if (std::string(lantern_fixtures_files[i].name) == "tinyengine.vocabulary.json")
			{
				lantern::doc::Vocabulary v;
				std::string error;
				lantern::doc::ReadVocabularyJson(
					std::string_view(reinterpret_cast<const char*>(lantern_fixtures_files[i].data), lantern_fixtures_files[i].size), v, error);
				return v;
			}
		return {};
	}

	// An empty database whose default project is TinyEngine.
	inline lantern::doc::Database TinyEngine()
	{
		lantern::doc::DatabaseFile file;
		file.Project = "tinyengine";
		file.Vocab = TinyEngineVocabulary();
		lantern::doc::Database db;
		db.AddFile(std::move(file));
		return db;
	}

} // namespace lantern_test_fixtures
