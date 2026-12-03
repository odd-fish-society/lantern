#pragma once

// tinydoc's site: `render` writes the static site from a config's cooked
// doc databases, `serve` serves it on localhost.

#include <string>
#include <vector>

namespace tinydoc {

	int Render(const std::vector<std::string>& args);
	int Serve(const std::vector<std::string>& args);

} // namespace tinydoc
