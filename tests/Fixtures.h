#pragma once

// The suite's fixtures, compiled in (tests/fixtures/).

#include "lantern/DocModel.h"
#include "lantern_fixtures.embed.h"

#include <string>
#include <string_view>

namespace lantern_test_fixtures {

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
