#pragma once

// The C++ producer: a scanner for public headers written in the house style
// (not a compiler front end). It reads the comment block right above a
// declaration (`///` lines; with PlainComments a `//` block too, and a
// trailing `//` comment on a member's or a value's own line) and the
// declaration it sits on: namespaces, classes and structs with their
// bases, member functions and fields, free functions, enums and their
// values, type aliases, constants and macros.
//
// It understands templates, `inline`/`constexpr`/`static`, attributes,
// default arguments, `= delete` (left out), nested types, access specifiers
// (private and protected members are left out), and `#if` blocks (both
// branches read, the condition recorded as a flag `#if <condition>`).
// Overloads share one entry: its signatures one per line, its doc the
// first documented overload's. A declaration it cannot read is a warning
// naming the line, never a silent skip.
//
// Ids follow the doc model: `type:ns::Class`, `method:ns::Class.Name`,
// `member:ns::Class.Field`, `function:ns::Name`, `enum:ns::Enum`,
// `enumerator:ns::Enum.Value`, `constant:ns::kName`, `macro:NAME`,
// `namespace:ns`.

#include "lantern/DocModel.h"

#include <string>
#include <string_view>
#include <vector>

namespace lantern::cpp {

	struct Options
	{
		// The entries' Source (`<Source>:<line>`) and Plugin.
		std::string Source;
		std::string Plugin;
		// A `//` comment block documents the declaration below it (for
		// headers that keep `///` for nothing): the libraries' style.
		bool PlainComments = false;
		// Namespaces whose contents are internals, left out wherever they
		// nest ("detail"); an anonymous namespace always is.
		std::vector<std::string> SkipNamespaces = { "detail" };
		// Macros are read only with a doc comment (an include guard or a
		// configuration switch is not API); with DocumentedOnly every
		// declaration is.
		bool DocumentedOnly = false;
	};

	struct Warning
	{
		int Line = 0;
		std::string Message;
	};

	struct Result
	{
		std::vector<doc::Entry> Entries;
		std::vector<Warning> Warnings;
	};

	Result Scan(std::string_view header, const Options& options);

} // namespace lantern::cpp
