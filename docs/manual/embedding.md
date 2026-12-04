---
title: The C++ core
section: reference
order: 3
---

An application shows the same pages as the site through Lantern's C++
libraries (Kiln: include Lantern's workspace; RapidJSON is the only
dependency):

- `lantern/core` - `lantern/Markdown.h` (the parser: a document tree with
  source lines, diagnostics, the outline and its anchors),
  `lantern/DocModel.h` (entries, databases and their JSON forms, the
  vocabulary, the comment reader, the merged `Database` with its lookups and
  search, and the Markdown of every generated page), `lantern/Html.h` (a
  page as HTML, its links resolved), `lantern/Scripts.h` (the cluau and Luau
  producers).
- `lantern/code` - `lantern/Code.h`: the Luau and cluau tokenizers, for a
  code editor or a document view's colouring.
- `lantern/cpp` - `lantern/Cpp.h`: the C++ header scanner.

```cpp
lantern::doc::Database db;
for (const std::string& json : databases)
{
    lantern::doc::DatabaseFile file;
    std::string error;
    if (lantern::doc::ReadDatabaseJson(json, file, error))
        db.AddFile(std::move(file));
}
const lantern::doc::Entry* e = db.Find("type:mylib::Pool");
const std::string markdown = lantern::doc::PageMarkdown(*e, db, liveFacts);
const lantern::md::Document page = lantern::md::Parse(markdown);   // paint it
```

`PageMarkdown`'s third argument adds facts table rows only the application
knows (a setting's current value).
