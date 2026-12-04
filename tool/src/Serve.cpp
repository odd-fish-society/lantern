// The static file server behind `lantern serve` and `lantern render
// --serve`: localhost only, GET only, one request at a time - enough to read
// a site whose search fetches search.json (a browser refuses that from
// file://).

#include "Native.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

namespace fs = std::filesystem;

namespace lantern::tool {

	int Serve(const char* dirText, int port)
	{
		const fs::path dir = fs::absolute(dirText);
		if (!fs::is_regular_file(dir / "index.html"))
		{
			std::fprintf(stderr, "lantern serve: %s has no index.html (lantern render first)\n", dir.string().c_str());
			return 2;
		}
		const int server = socket(AF_INET, SOCK_STREAM, 0);
		int yes = 1;
		setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
		sockaddr_in addr{};
		addr.sin_family = AF_INET;
		addr.sin_port = htons((uint16_t)port);
		addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
		if (server < 0 || bind(server, (sockaddr*)&addr, sizeof(addr)) != 0 || listen(server, 16) != 0)
		{
			std::fprintf(stderr, "lantern serve: cannot listen on 127.0.0.1:%d (%s)\n", port, std::strerror(errno));
			return 1;
		}
		std::printf("lantern serve: http://127.0.0.1:%d/ (Ctrl+C stops)\n", port);
		std::fflush(stdout);
		const std::map<std::string, std::string> types = { { ".html", "text/html; charset=utf-8" }, { ".css", "text/css" },
			{ ".js", "text/javascript" }, { ".json", "application/json" }, { ".ttf", "font/ttf" }, { ".woff2", "font/woff2" },
			{ ".png", "image/png" }, { ".jpg", "image/jpeg" }, { ".svg", "image/svg+xml" }, { ".txt", "text/plain; charset=utf-8" } };
		for (;;)
		{
			const int client = accept(server, nullptr, nullptr);
			if (client < 0)
				continue;
			char buffer[4096];
			const ssize_t n = recv(client, buffer, sizeof(buffer) - 1, 0);
			std::string request(buffer, n > 0 ? (size_t)n : 0);
			std::string path = "/";
			if (request.rfind("GET ", 0) == 0)
				path = request.substr(4, request.find(' ', 4) - 4);
			if (const size_t q = path.find_first_of("?#"); q != std::string::npos)
				path.resize(q);
			// Decode %XX; a path that climbs out of the site is not found.
			std::string decoded;
			for (size_t i = 0; i < path.size(); i++)
				if (path[i] == '%' && i + 2 < path.size())
				{
					decoded += (char)std::strtol(path.substr(i + 1, 2).c_str(), nullptr, 16);
					i += 2;
				}
				else
					decoded += path[i];
			if (decoded.empty() || decoded.back() == '/')
				decoded += "index.html";
			const fs::path file = (dir / decoded.substr(1)).lexically_normal();
			std::string status = "200 OK", body, type = "text/plain";
			const std::string rel = file.lexically_relative(dir).generic_string();
			if (rel.empty() || rel.rfind("..", 0) == 0 || !fs::is_regular_file(file))
			{
				status = "404 Not Found";
				body = "not found\n";
			}
			else
			{
				std::ifstream in(file, std::ios::binary);
				std::stringstream ss;
				ss << in.rdbuf();
				body = ss.str();
				if (auto it = types.find(file.extension().string()); it != types.end())
					type = it->second;
			}
			const std::string head = "HTTP/1.1 " + status + "\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string(body.size()) +
				"\r\nConnection: close\r\n\r\n";
			send(client, head.data(), head.size(), MSG_NOSIGNAL);
			send(client, body.data(), body.size(), MSG_NOSIGNAL);
			close(client);
		}
	}

} // namespace lantern::tool
