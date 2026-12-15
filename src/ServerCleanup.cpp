#include "Server.hpp"

#include <algorithm>
#include <unistd.h>
#include <sys/wait.h>
#include <cerrno>

void	Server::markForClose(int fd)
{
	Logger::debug("marking client for close: fd=" + std::to_string(fd));
	// shouldn't do this because it might create a client if it doent exist;
	//_clients[fd].Client::setIsMarkedForClose();
	Client& client = getClient(fd);
	client.setIsMarkedForClose();
}

void	Server::removeMarkedClients(void)
{
	std::map<int, Client>::iterator it = _clients.begin();
	while (it != _clients.end())
	{
		if (it->second.getIsMarkedForClose())
		{
			int fd = it->first;
			++it;
			closeClient(fd);
		}
		else
			++it;
	}
}

void	Server::shutdown()
{
	// 1. stop the running loop
	_isRunning = false;

	// 2. close all clients and their associated CGI resources
	while (!_clients.empty())
	{
		int clientFd = _clients.begin()->first;
		closeClient(clientFd);
	}

	// 3. reap CGI processes killed during clean up
	for (size_t i = 0; i < _cgiToReap.size(); i++)
	{
		while (waitpid(_cgiToReap[i], NULL, 0) == -1
				&& errno == EINTR)
		{}
	}
	_cgiToReap.clear();

	// 4. close any remaining registered CGI pipes
	while (!_pipeFds.empty())
	{
		int pipeFd = _pipeFds.begin()->first;

		removePollFd(pipeFd);
		close(pipeFd);

		_pipeFds.erase(_pipeFds.begin());
	}

	// 4. close all listening sockets
	while (!_listeners.empty())
	{
		int listenerFd = _listeners.begin()->first;
		
		removePollFd(listenerFd);
		close(listenerFd);

		_listeners.erase(_listeners.begin());
	}

	//clean poll registration
	_pollfds.clear();
}


// remove an fd from poll registration. =stop monitoring; Does NOT close the fd.
void	Server::removePollFd(int fd)
{
	for (std::vector<pollfd>::iterator it = _pollfds.begin();
		it != _pollfds.end(); )
	{
		if (it->fd == fd || it->fd == -fd - 1)
			it = _pollfds.erase(it);
		else
			++it;
	}
}

void	Server::closeClient(int clientFd)
{
	std::map<int, Client>::iterator it = _clients.find(clientFd);

	if (it == _clients.end())
		return ;

	std::cout << "closeClient() called: fd=" << clientFd << std::endl;

	//cleanupCgi(clientFd);
	cleanupCGI(it->second);
	removePollFd(clientFd);
	close(clientFd);
	_clients.erase(it);
}

void	Server::removeClosedPollfds()
{
	// Dispatch is finished, so removing retired pipe slots can no longer skip an event.
	_pollfds.erase(
        std::remove_if(_pollfds.begin(), _pollfds.end(),
            [](const pollfd& pfd) { return pfd.fd == -1; }),
        _pollfds.end());
}