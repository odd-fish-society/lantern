#pragma once

// The script producers: doc entries from cluau and Luau sources.
//
// - ClassEntries: a cluau script's class (`class Name { ... }`, one per
//   file): `class:<Name>`, its fields (`field:<Name>.<field>`, with their
//   type, default and the flags their attributes map to - `@export` to
//   "Export"), its signals and its methods (the host's hook methods are not
//   entries), each with the `///` lines right above it.
// - ModuleEntries: a module's exports - a cluau or Luau module returning a
//   table (`const M = {}` / `local M = {}`): `module:<name>`, every
//   `function M.fn(...)` as `export:<name>.fn`, every `export type T` as
//   `type:<name>.T`, each with the doc comment above it.
// - DeclarationEntries: a Luau declaration file (`.d.luau`): `declare
//   function` (`function:<name>`), `declare name: { ... }` (a module, its
//   fields its exports), `declare class` (its fields and methods), `export
//   type` and `type`.
//
// A doc comment is `///` lines in cluau and `---` lines in Luau; with
// PlainComments a `//` (cluau) or `--` (Luau) block right above a
// declaration documents it too.

#include "lantern/DocModel.h"

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace lantern::scripts {

	struct Options
	{
		std::string Source;          // the entries' Source (`<Source>:<line>`)
		std::string Plugin;
		bool PlainComments = false;
		// ModuleEntries: the module's name (`@hamr/util`); empty: the file's stem.
		std::string Module;
		// ClassEntries: the methods the host calls (not entries), and what
		// each attribute adds to a field's flags.
		std::vector<std::string> Hooks;
		std::map<std::string, std::string> Attributes = { { "export", "Export" }, { "replicated", "Replicated" } };
	};

	std::vector<doc::Entry> ClassEntries(std::string_view source, const Options& options);
	std::vector<doc::Entry> ModuleEntries(std::string_view source, const Options& options);
	std::vector<doc::Entry> DeclarationEntries(std::string_view source, const Options& options);

} // namespace lantern::scripts
