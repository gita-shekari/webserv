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
		client.routing(_config[client.getServerIndex()]);
	}
	if (client.getState() == CGI_RUNNING && !client.getCgiPipesRegistered())
	{
		// TODO: Shouldn't deregister the pfd.events: because we need to keep listening client's on POLLIN and POLLOUT is not registered yet.  	
		//pfd.events = 0;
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
	if (revents & (POLLNVAL | POLLERR))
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
	if (revents & (POLLNVAL | POLLERR | POLLHUP))
	{
		if (revents & POLLNVAL)
			Logger::error("poll returned POLLNVAL: invalid registered fd="
			+ std::to_string(client.getFd()) + " action=close_client");
		else if (revents & POLLERR)
			Logger::warning("client socket reported POLLERR: fd="
			+ std::to_string(client.getFd()) + " action=close_client");
		else
			Logger::info("client socket hangup: fd="
			+ std::to_string(client.getFd()) + " action=close_client");	
		markForClose(client.getFd());
		return ;
	}

	if (revents & POLLIN)
		receiveClientData(client); // receiving data and deal with EOF
	if (client.getIsMarkedForClose())
		return ; 
	if (client.getPeerReadClosed())
		pfd.events &= ~POLLIN;
	// means during waiting for processing finished request and client close its sending to Server. Then we deregister POLLIN and no longer listening to this return event. 

	if (revents & POLLOUT)
	{
		if (client.getState() != SENDING_RESPONSE)
		{
			pfd.events &= ~POLLOUT;
			Logger::error("POLLOUT received without a response to send");
        	return ;
		}

		if (!sendClientData(client))
			return ; // continue the loop

		pfd.events &= ~POLLOUT;
		/////// TODO: gita add this
		// CGI responses use Connection: close; close only after the full buffer is sent.
		if (client.getCgiPipesRegistered())
			markForClose(client.getFd());

		///////
		if (client.getIsMarkedForClose())
			return ;
		if (client.getPeerReadClosed())
		{
			markForClose(client.getFd());
			return ;
		}
		if (!client.resetClient())
		{
			markForClose(client.getFd());
			return ; 
		}
	}
	// process Client request: 1. parse, 2. routing, 3. prepare response.
	processClientRequest(pfd, client);
}
