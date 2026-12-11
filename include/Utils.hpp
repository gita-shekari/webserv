#pragma once

#include <string>
#include <netinet/in.h>

namespace Utils
{
	std::string	toUpper(const std::string& str);
	std::string	toLower(const std::string& str);
	std::string	trim(const std::string& str);
	bool		setNonBlocking(int fd);
	bool		setCloseExec(int fd);
	bool		parseIPv4(const std::string& text, struct in_addr& address);
}
