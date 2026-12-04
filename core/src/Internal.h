#pragma once

// What the core's files share and no public header shows: the vocabulary's
// JSON value form (RapidJSON stays private to the core).

#include "lantern/DocModel.h"

#include "rapidjson/document.h"
#include "rapidjson/prettywriter.h"
#include "rapidjson/stringbuffer.h"

namespace lantern::doc {

	bool ReadVocabularyValue(const rapidjson::Value& value, Vocabulary& out, std::string& error);
	void WriteVocabularyValue(rapidjson::PrettyWriter<rapidjson::StringBuffer>& w, const Vocabulary& v);

	// Whether one of `selects` matches the entry (an index block's, a child
	// table's).
	bool Selected(const Entry& e, const std::vector<Select>& selects);

} // namespace lantern::doc
