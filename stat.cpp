#include <sys/stat.h>
#include <string>
#include <iostream>
#include <cctype>
#include <limits>
#include <fcntl.h>
#include <unistd.h>

//std::string	toLower(const std::string& str)
//{
//	std::string	ret = str;
//	for (size_t i = 0; i < ret.size(); ++i)
//		ret[i] = std::tolower(static_cast<unsigned char>(ret[i]));
//	return ret;
//}

//std::string	trim(const std::string& str)
//{
//	size_t	start = 0;
//	size_t	end = str.size();

//	while (start < end && (str[start] == ' ' || str[start] == '\t'))
//		++start;
//	while (end >start && (str[end - 1] == ' ' || str[end - 1] == '\t'))
//		--end;
//	return str.substr(start, end - start);
//}
//bool needToClose(std::string& value)
//{
//	size_t comma = 0;
//	size_t start = 0;
//	std::string token;
//	while (start < value.size())
//	{
//		comma = value.find(',', start);
//		if (comma == std::string::npos)
//			comma = value.size();

//		token = toLower(trim(value.substr(start, comma - start)));
//		if (token == "close")
//			return true;
//		start = comma + 1;
//	}
//	return false;
//}

bool hasSymlink(std::string path)
{
	std::string currPath;
	std::vector<std::string> segs;
	std::string seg;
	size_t i = 0;
	size_t start;
	//TODO:? is it possible that config root is / or ./
	if (path[0] == '/')
		i++;
	while (i < path.size())
	{
		start = i;
		while (i < path.size() && path[i] != '/')
			i++;
		seg = path.substr(start, i - start);
		segs.push_back(seg);
		std::cout << seg << std::endl;
		i++;
	}
	if (segs.empty())
	{
		// what should I do?
		return false;
	}
	for (size_t j = 0; j < segs.size(); j++)
	{
		currPath += "/" + segs[j];
		int flags = O_RDONLY | O_NOFOLLOW | O_NONBLOCK;
		if (j != segs.size() - 1)
			flags |= O_DIRECTORY;
		int fd = open(currPath.c_str(), flags);
		if (fd == -1)
		{
			int err = errno;
			if (err == EACCES || err == ELOOP)
				return true; // 403 forbidden
			if (err == ENOENT || err == ENOTDIR)
				return true; // 404 not found
			return true; // 500 internal server error 
		}
		close(fd);
	}
	return false;
}

int main(void)
{

	//std::string value = "";
	//if (needToClose(value))
	//{
	//	std::cout << "contain close" << std::endl;
	//}
	//else
	//{
	//	std::cout << "didn't indentify close" << std::endl;
	//}

	std::string path = "/";
	if (hasSymlink(path))
		std::cout << "has symlink" << std::endl;
	else
		std::cout << "no symlink" << std::endl;
}