#include "Server.hpp"
#include <map>
#include <csignal>
#include <sys/wait.h>


/**
 * @brief Removes a CGI pipe from monitoring and closes it.
 */
void Server::removeCgiPipe(int fd)
{
	if (fd == -1)
		return;
	_pipeFds.erase(fd);
	for (size_t i = 0; i < _pollfds.size(); ++i)
	{
		if (_pollfds[i].fd == fd)
		{
			_pollfds[i].fd = -1;
			_pollfds[i].events = 0;
			_pollfds[i].revents = 0;
			break;
		}
	}
	close(fd);
}

/**
 * @brief Closes CGI pipes, stops a running child, and resets its state.
 */
void Server::cleanupCGI(Client& client)
{
	CGI& cgi = client.getCGI();
	removeCgiPipe(cgi.getInputFd());
	removeCgiPipe(cgi.getOutputFd());
	if (cgi.getPid() > 0 && cgi.getExitStatus() == -1)
	{
		// Never wait for a running script inside the event loop, even during disconnect cleanup.
		kill(cgi.getPid(), SIGKILL);
		_cgiToReap.push_back(cgi.getPid());
	}
	cgi.reset();
}
/**
 * @brief Prepares the response and enables writing to the client socket.
 */
void Server::prepareClientResponse(Client& client)
{
	if (client.getState() == RESPONSE_READY)
		client.prepareResponseForSending();
	// Pipe events, unlike client events, must explicitly enable the client's writable event.
	for (size_t i = 0; i < _pollfds.size(); ++i)
	{
		if (_pollfds[i].fd == client.getFd())
		{
			_pollfds[i].events |= POLLOUT;
			break;
		}
		if (_pollfds[i].fd == -client.getFd() - 1)
		{
			_pollfds[i].fd = client.getFd();
			_pollfds[i].events |= POLLOUT;
		}
	}
}

/**
 * @brief Cleans up CGI and prepares an error response.
 */
void Server::failCGI(Client& client, HttpStatus status)
{
	cleanupCGI(client);
	client.handleErrorResponse(_config[client.getServerIndex()], status);
	prepareClientResponse(client);
}

/**
 * @brief Sends request body bytes or collects CGI output when a pipe is ready.
 */
void Server::handleCgiPipeEvent(pollfd& pfd, short& revents)
{
	Client& client = getBelongedClient(pfd.fd);
	if (client.getIsMarkedForClose() || client.getState() != CGI_RUNNING)
		return;
	CGI& cgi = client.getCGI();
	// server side pipefd is closed. but still in pollfds. 
	// log and cleanCGI, remove from pollfds.
	/**
	 * cgistdout -> piperead cannot read from cgi anymore. fd is closed.
	 * cgistdin -> pipewrite cannot write to cgi anymore. fd is closed.
	 */ 
	if (revents & POLLNVAL)
		return failCGI(client, BAD_GATEWAY);
	if (pfd.fd == cgi.getInputFd())
	{
		// A script is allowed to finish without consuming all stdin; stop writing on EPIPE/HUP.
		if (revents & (POLLERR | POLLHUP))
		{
			removeCgiPipe(cgi.getInputFd());
			cgi.setInputFd(-1);
			return;
		}
		if (!(revents & POLLOUT))
			return;
		const std::string& body = client.getRequestBody();
		size_t remaining = body.size() - cgi.getBodyOffset();
		// A bounded write keeps one large POST from monopolizing the loop.
		ssize_t size = write(cgi.getInputFd(), body.data() + cgi.getBodyOffset(), std::min(remaining, size_t(16384)));
		if (size > 0)
			cgi.setBodyOffset(cgi.getBodyOffset() + size);
		else if (size == 0)
		{
			Logger::error("CGI write returned zero unexpectedly");
			return failCGI(client, BAD_GATEWAY);
		}
		else if (size == -1)
		{
			// Stop feeding a script that no longer accepts input; still collect its response.
			removeCgiPipe(cgi.getInputFd());
			cgi.setInputFd(-1);
			return;
		}

		if (cgi.getBodyOffset() == body.size())
		{
			// Python's stdin.read() needs EOF after the last body byte.
			removeCgiPipe(cgi.getInputFd());
			cgi.setInputFd(-1);
		}
		return;
	}

	if (revents & POLLERR)
		return failCGI(client, BAD_GATEWAY);

	if (revents & POLLIN)
	{
		// HUP can arrive together with unread bytes. Drain output before treating it as EOF.
		char buffer[16384];
		ssize_t size = read(cgi.getOutputFd(), buffer, sizeof(buffer));

		if (size == -1)
			return failCGI(client, BAD_GATEWAY);
		
		if (size > 0)
		{
			// Bound buffered output so a runaway script cannot consume unlimited server memory.
			if (cgi.getOutput().size() + size > 10 * 1024 * 1024)
				return failCGI(client, BAD_GATEWAY);
			cgi.appendOutput(buffer, size);
			return;
		}
		else if (size == 0)
		{
			removeCgiPipe(cgi.getOutputFd());
			cgi.setOutputFd(-1);
			return;
		}
	}
	else if (revents & POLLHUP)
	{
		removeCgiPipe(cgi.getOutputFd());
		cgi.setOutputFd(-1);
		return;
	}
}

/**
 * @brief Adds CGI pipes to poll and closes the input pipe for an empty body.
 */
void Server::registerCgiPipes(Client& client)
{
	CGI& cgi = client.getCGI();
	// Register the pipes only once for this CGI request.
	client.setCgiPipesRegistered(true);
	if (cgi.getInputFd() == -1 || cgi.getOutputFd() == -1)
		return failCGI(client, INTERNAL_SERVER_ERR);
	// CGI::start already made the parent's pipe ends non-blocking.
	if (client.getRequestBody().empty())
	{
		// GET and empty POST requests must immediately give the script stdin EOF.
		removeCgiPipe(cgi.getInputFd());
		cgi.setInputFd(-1);
	}
	else
	{
		_pipeFds[cgi.getInputFd()] = client.getFd();
		addPollFds(cgi.getInputFd(), POLLOUT);
	}
	_pipeFds[cgi.getOutputFd()] = client.getFd();
	addPollFds(cgi.getOutputFd(), POLLIN);
}

/**
 * @brief Checks child exit status, finishes responses, and stops timed-out scripts.
 */
void Server::checkCgiProcesses()
{
	// Retry reaping killed processes on subsequent iterations, without blocking other requests.
	for (std::vector<pid_t>::iterator it = _cgiToReap.begin(); it != _cgiToReap.end();)
	{
		int status;
		pid_t result = waitpid(*it, &status, WNOHANG);
		if (result > 0 || (result == -1 && errno == ECHILD))
			it = _cgiToReap.erase(it);
		else
			++it;
	}
	for (std::map<int, Client>::iterator it = _clients.begin(); it != _clients.end(); ++it)
	{
		Client& client = it->second;
		if (client.getIsMarkedForClose() || client.getState() != CGI_RUNNING)
			continue;
		CGI& cgi = client.getCGI();
		if (cgi.getExitStatus() == -1)
		{
			int status;
			pid_t result = waitpid(cgi.getPid(), &status, WNOHANG);
			if (result > 0)
				cgi.setExitStatus(status);
			else if (result == -1 && errno != EINTR)
			{
				cgi.setPid(-1);
				failCGI(client, BAD_GATEWAY);
				continue;
			}
		}
		int exitStatus = cgi.getExitStatus();
		if (exitStatus != -1 && (!WIFEXITED(exitStatus) || WEXITSTATUS(exitStatus) != 0))
		{
			failCGI(client, BAD_GATEWAY);
			continue;
		}
		// Both EOF and successful process exit are needed: either can happen first.
		if (cgi.getOutputFd() == -1 && cgi.getExitStatus() != -1)
		{
			client.finishCGI(_config[client.getServerIndex()]);
			cleanupCGI(client);
			prepareClientResponse(client);
			continue;
		}
		std::chrono::seconds elapsed = std::chrono::duration_cast<std::chrono::seconds>(
			std::chrono::steady_clock::now() - cgi.getStartedAt());
		if (elapsed.count() >= CGI_TIMEOUT_SEC)
			failCGI(client, GATEWAY_TIMEOUT);
	}
}
