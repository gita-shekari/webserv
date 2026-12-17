#include "Config.hpp"
#include "Logger.hpp"
#include <sstream>

/**
 * @brief Adds the location settings to the config dump.
 */
static void printLocation(std::ostringstream& out, const LocationConfig& lc)
{
	out << "\n  LOCATION " << lc.path << '\n';
	out << "    root: " << lc.root << '\n';
	out << "    index: " << lc.index << '\n';
	if (lc.autoindex)
		out << "    autoindex: on\n";
	else
		out << "    autoindex: off\n";

	out << "    methods: ";
	for (size_t i = 0; i < lc.methods.size(); ++i)
	{
		if (i > 0)
			out << ", ";
		out << lc.methods[i];
	}
	out << '\n';

	if (lc.has_client_max_body_size)
		out << "    max body: " << lc.client_max_body_size << " bytes\n";
	if (lc.upload_enabled)
		out << "    upload: on\n";
	else
		out << "    upload: off\n";
	if (!lc.upload_store.empty())
		out << "    upload_store: " << lc.upload_store << '\n';
	if (lc.has_redirect)
		out << "    redirect: " << lc.redirect_code << " -> " << lc.redirect_target << '\n';
	if (!lc.cgi_extension.empty())
	{
		out << "    CGI extension: " << lc.cgi_extension << '\n';
		out << "    CGI path: " << lc.cgi_path << '\n';
	}
}

/**
 * @brief Logs the parsed server and location settings at DEBUG level.
 */
void printConfig(const std::vector<ServerConfig>& configs)
{
	if (!Logger::isEnabled(Logger::DEBUG))
		return;

	for (size_t i = 0; i < configs.size(); ++i)
	{
		const ServerConfig& sc = configs[i];
		std::ostringstream out;
		out << "SERVER " << i << '\n';
		out << "host: " << sc.host << '\n';
		out << "port: " << sc.port << '\n';
		out << "root: " << sc.root << '\n';
		out << "max body: " << sc.client_max_body_size << " bytes\n";

		out << "\nError pages:\n";
		for (std::map<int, std::string>::const_iterator it = sc.error_pages.begin();
			it != sc.error_pages.end(); ++it)
			out << "  " << it->first << " -> " << it->second << '\n';

		out << "\nLocations:\n";
		for (size_t j = 0; j < sc.locations.size(); ++j)
			printLocation(out, sc.locations[j]);

		Logger::debug(out.str());
	}
}
