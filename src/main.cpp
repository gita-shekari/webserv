#include <iostream>
#include <string>
#include "ConfigParser.hpp"
#include "Logger.hpp"
#include "Server.hpp"

void printConfig(const std::vector<ServerConfig>& configs);

int main(int argc, char **argv)
{
	int configArg = 1;
	if (argc > 1 && std::string(argv[1]) == "--debug")
	{
		Logger::setLevel(Logger::DEBUG);
		++configArg;
	}
	if (argc > configArg + 1)
	{
		std::cerr << "Usage: ./webserv [--debug] [config_file]" << std::endl;
		return 1;
	}
	std::string file = "config/default.conf";
	if (argc > configArg)
		file = argv[configArg];
	try
	{
		Server::installSignals();

		ConfigParser parser;
		// parseConfig need to adapt error_page
		std::vector<ServerConfig> configs = parser.parseConfig(file);
		printConfig(configs);
		Logger::info("configuration parsed successfully: " + file);
		if (configs.empty())
		{
			Logger::fatal("configuration invariant violated: no server configuration");
			return 1;
		}

		Server server(configs);
		return server.start();
	}
	catch (const Server::ServerException&)
	{
		// reason is being logged at error functions. no logging here.
		return 1;
	}
	catch (const std::exception& e)
	{
		// catch config parsing errors.
		Logger::fatal(e.what());
		return 1;
	}
}
