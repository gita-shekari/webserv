#include "Utils.hpp"
#include <fcntl.h>
#include "Logger.hpp"

std::string	Utils::toUpper(const std::string& str)
{
	std::string	ret = str;
	for (size_t i = 0; i < ret.size(); ++i)
		ret[i] = std::toupper(static_cast<unsigned char>(ret[i]));
	return ret;
}

std::string	Utils::toLower(const std::string& str)
{
	std::string	ret = str;
	for (size_t i = 0; i < ret.size(); ++i)
		ret[i] = std::tolower(static_cast<unsigned char>(ret[i]));
	return ret;
}

std::string	Utils::trim(const std::string& str)
{
	size_t	start = 0;
	size_t	end = str.size();

	while (start < end && (str[start] == ' ' || str[start] == '\t'))
		++start;
	while (end >start && (str[end - 1] == ' ' || str[end - 1] == '\t'))
		--end;
	return str.substr(start, end - start);
}

bool	Utils::setNonBlocking(int fd)
{
	int flags = fcntl(fd, F_GETFL, 0);

	if (flags == -1)
	{
		const int	saveErr = errno;
		Logger::systemError(
			Logger::FATAL,
			"fcntl F_GETFL failed",
			saveErr
		);
		return false;
	}

	if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1)
	{
		const int	saveErr = errno;
		Logger::systemError(
			Logger::FATAL,
			"fcntl F_SETFL O_NONBLOCK failed",
			saveErr
		);
		return false;
	}
	return true;
}

bool	Utils::setCloseExec(int fd)
{
	int flags = fcntl(fd, F_GETFD);
	if (flags == -1 || fcntl(fd, F_SETFD, flags | FD_CLOEXEC) == -1)
	{
		const int	saveErr = errno;
		Logger::systemError(
			Logger::FATAL,
			"fcntl F_SETFD FD_CLOEXEC failed",
			saveErr
		);
		return false;
	}
	return true;
}

// TODO: make sure to check on 127.00.000
bool	Utils::parseIPv4(const std::string& text, struct in_addr& address)
{
	size_t i = 0;
	in_addr_t	result = 0;

	for (size_t section = 0; section < 4; ++section)
	{
		if (i > text.size())
			return false;
		if (text[i] == '0'
			&& i + 1 < text.size()
			&& text[i + 1] != '.')
			return false;
		
		unsigned int value = 0;
		size_t	digits = 0;

		while (i < text.size() && text[i] != '.')
		{
			if (text[i] < '0' || text[i] > '9')
				return false;
			value = value * 10 + (text[i] - '0');
			++digits;

			if (digits > 3 || value > 255)
				return false;
			
			++i;
		}
		if (digits == 0)
			return false;
		
		result = (result << 8) | value;

		if (section < 3)
		{
			if (i >= text.size() || text[i] != '.')
				return false;
			++i;
		}
		else if (i != text.size())
			return false;
	}
	address.s_addr = htonl(result);
	return true;
}