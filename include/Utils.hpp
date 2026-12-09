#pragma once

#include <string> 

namespace Utils
{
	std::string	toUpper(const std::string& str);
	std::string	toLower(const std::string& str);
	std::string	trim(const std::string& str);
	bool		setNonBlocking(int fd);
	bool		setCloseExec(int fd);
}
