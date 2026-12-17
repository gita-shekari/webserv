#include "Server.hpp"
#include <map>

bool	Server::isCgiPipeFd(int fd)
{
	std::map<int, int>::const_iterator it = _pipeFds.find(fd);
	if (it == _pipeFds.end())
		return false;
	return true;
}

Client& Server::getBelongedClient(int fd)
{
	std::map<int, int>::const_iterator it = _pipeFds.find(fd);
	if (it == _pipeFds.end())
	{
		Logger::fatal("event registry invariant violated: pollfd as pipefd has no valid owner");
		throw ServerException();
	}
	int clientFd = it->second;
	return (getClient(clientFd));
}

void	Server::processClientRequest(pollfd& pfd, Client& client)
{
	if (client.getState() == READ_REQ)
	{
		ParseStatus status = parseClientRequest(client);
		if (status == INCOMPLETE)
		{
			if (client.getPeerReadClosed())
				markForClose(client.getFd());
			return ;
		}
		else if (status == ERROR)
			client.setCloseAfterResponse();
		client.setState(REQ_READY);
	}
	if (client.getState() == REQ_READY)
	{
		std::vector<int> inheritedFds;
		for (std::map<int, size_t>::const_iterator it = _listeners.begin(); it != _listeners.end(); ++it)
			inheritedFds.push_back(it->first);
		for (std::map<int, Client>::const_iterator it = _clients.begin(); it != _clients.end(); ++it)
			inheritedFds.push_back(it->first);
		for (std::map<int, int>::const_iterator it = _pipeFds.begin(); it != _pipeFds.end(); ++it)
			inheritedFds.push_back(it->first);
		client.getCGI().setInheritedFds(inheritedFds);
		client.routing(_config[client.getServerIndex()]);
	}
	if (client.getState() == CGI_RUNNING)
	{
		// remove checking poll events on the client socket which is peerreadclosed during CGI runnning. Otherwise it might constantly checking for a POLLHUP or recv and consum cpu
		if (client.getPeerReadClosed())
			pfd.fd = -pfd.fd - 1;
		if (!client.getCgiPipesRegistered())
			registerCgiPipes(client);
		return;
	}
	if (client.getState() == RESPONSE_READY)
	{
		client.prepareResponseForSending();
		pfd.events |= POLLOUT;
	}
}

void Server::handleListeningEvent(short revents, int fd)
{
	if (revents & (POLLNVAL | POLLERR | POLLHUP))
	{
		std::string event;
		if (revents & POLLNVAL)
			event = "POLLNVAL";
		else if (revents & POLLERR)
			event = "POLLERR";
		else
			event = "POLLHUP"; 
		Logger::fatal("listening socket reported at poll() as " + event + ".\n");
		throw ServerException();
	}
	if (revents & POLLIN)
		acceptNewClient(fd);
}

void Server::handleClientEvent(pollfd& pfd, short& revents, Client& client)
{
	if (revents & (POLLNVAL | POLLERR))
	{
		if (revents & POLLNVAL)
			Logger::error("poll returned POLLNVAL: invalid registered fd="
			+ std::to_string(client.getFd()) + " action=close_client");
		else
			Logger::warning("client socket reported POLLERR: fd="
			+ std::to_string(client.getFd()) + " action=close_client");
		markForClose(client.getFd());
		return ;
	}

	if ((revents & POLLHUP) && !(revents & (POLLIN | POLLOUT)))
	{
		Logger::warning("client socket reported POLLHUP: fd="
			+ std::to_string(client.getFd()) + " action=close_client");
		markForClose(client.getFd());
		return;	
	}
	
	if (!client.getPeerReadClosed() 
		&& revents & POLLIN)
	{
		receiveClientData(client); // receiving data and deal with EOF
		if (client.getIsMarkedForClose())
			return ; 
		if (client.getPeerReadClosed())
			pfd.events &= ~POLLIN;
	}

	// means during waiting for processing finished request and client close its sending to Server. Then we deregister POLLIN and no longer listening to this return event. 

	if (client.getState() == SENDING_RESPONSE 
		&& (revents & POLLOUT))
	{
		if (!sendClientData(client))
			return ; // continue the loop

		pfd.events &= ~POLLOUT;

		if (client.getIsMarkedForClose())
			return ;

		if (!client.resetClient())
		{
			markForClose(client.getFd());
			return ; 
		}
	}
	// process Client request: 1. parse, 2. routing, 3. prepare response.
	processClientRequest(pfd, client);
}
