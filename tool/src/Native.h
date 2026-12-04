#pragma once

// `@lantern/native`: the core's functions for the tool's cluau layer (the
// Markdown parser's analysis, the doc model, the HTML renderer) plus what a
// docs tool needs that cluau's standard library has not (the site's shell
// compiled in, a static file server). Lantern's own std modules are its
// only callers; a project's docs.cluau uses `@lantern/project`.

#include <cstddef>

struct lua_State;

namespace cluau::runtime {
	class Runtime;
}

namespace lantern::tool {

	// The runtime `runFile` runs a project's docs.cluau in (kept in the
	// state's registry).
	void SetRuntime(lua_State* L, cluau::runtime::Runtime* runtime);

	int OpenNative(lua_State* L);

	// The site's shell files compiled in (site/: template.html, style.css,
	// search.js), by name; nullptr for another name.
	const char* SiteFile(const char* name, size_t& size);

	// Serves `dir` on 127.0.0.1:`port` until the process ends; 1 when it
	// cannot listen.
	int Serve(const char* dir, int port);

} // namespace lantern::tool
