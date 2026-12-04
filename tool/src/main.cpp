// lantern: the documentation tool. cluau's runtime with the core's functions
// (`@lantern/native`) and the standard library (`@lantern/<module>`, std/)
// compiled in; every command is std/cli.cluau's.
//
//   lantern <command> [arguments]     (`lantern help` lists the commands)

#include "Native.h"

#include "cluau/runtime.h"
#include "lantern_site.embed.h"
#include "lantern_std.embed.h"

#include <cstring>
#include <string>
#include <vector>

namespace lantern::tool {

	const char* SiteFile(const char* name, size_t& size)
	{
		for (size_t i = 0; i < lantern_site_count; i++)
			if (std::strcmp(lantern_site_files[i].name, name) == 0)
			{
				size = lantern_site_files[i].size;
				return reinterpret_cast<const char*>(lantern_site_files[i].data);
			}
		return nullptr;
	}

} // namespace lantern::tool

int main(int argc, char** argv)
{
	cluau::runtime::Options options;
	options.Args.assign(argv + 1, argv + argc);
	options.CatchInterrupt = true;
	cluau::runtime::Runtime runtime(options);
	lantern::tool::SetRuntime(runtime.State(), &runtime);
	runtime.AddModule("@lantern/native", lantern::tool::OpenNative);
	for (size_t i = 0; i < lantern_std_count; i++)
	{
		std::string name = lantern_std_files[i].name;
		name = name.substr(0, name.find('.'));
		runtime.AddModuleSource("@lantern/" + name,
			std::string(reinterpret_cast<const char*>(lantern_std_files[i].data), lantern_std_files[i].size));
	}
	return runtime.RunSource("require(\"@lantern/cli\").main()", "lantern");
}
