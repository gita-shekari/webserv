#include "CGI.hpp"
#include "Utils.hpp"
#include <cerrno>
#include <cstdlib>
#include <sys/stat.h>
#include <csignal>
#include <vector>


/**
 * @brief Initializes the child process and pipe values.
 */
CGI::CGI()
	: _pid(-1),
	  _inputFd(-1),
	  _outputFd(-1),
	  _bodyOffset(0)
{
}

/**
 * @brief Returns the CGI child process id.
 */
pid_t CGI::getPid() const
{
	return _pid;
}

/**
 * @brief Returns the pipe used to send the request body to CGI.
 */
int CGI::getInputFd() const
{
	return _inputFd;
}

/**
 * @brief Returns the pipe used to read the CGI output.
 */
int CGI::getOutputFd() const
{
	return _outputFd;
}

/**
 * @brief Returns how many request body bytes have been sent.
 */
size_t CGI::getBodyOffset() const
{
	return _bodyOffset;
}

/**
 * @brief Returns the collected CGI output.
 */
const std::string& CGI::getOutput() const
{
	return _output;
}

/**
 * @brief Stores the CGI child process id.
 */
void CGI::setPid(pid_t pid)
{
	_pid = pid;
}

/**
 * @brief Stores the CGI input pipe descriptor.
 */
void CGI::setInputFd(int fd)
{
	_inputFd = fd;
}

/**
 * @brief Stores the CGI output pipe descriptor.
 */
void CGI::setOutputFd(int fd)
{
	_outputFd = fd;
}

/**
 * @brief Updates how many request body bytes have been sent.
 */
void CGI::setBodyOffset(size_t offset)
{
	_bodyOffset = offset;
}

/**
 * @brief Adds the received bytes to the CGI output.
 */
void CGI::appendOutput(const char* data, size_t size)
{
	_output.append(data, size);
}

/**
 * @brief Clears the collected CGI output.
 */
void CGI::clearOutput()
{
	_output.clear();
}

/**
 * @brief Returns when the CGI process was started.
 */
std::chrono::steady_clock::time_point CGI::getStartedAt() const
{
	return _startedAt;
}

/**
 * @brief Returns the child status collected by waitpid.
 */
int CGI::getExitStatus() const
{
	return _exitStatus;
}

/**
 * @brief Stores the child status collected by waitpid.
 */
void CGI::setExitStatus(int status)
{
	_exitStatus = status;
}

/**
 * @brief Clears CGI state after the server cleans up its resources.
 */
void CGI::reset()
{
	// The server closes pipes and reaps the child before resetting this state.
	_exitStatus = -1;
	_pid = -1;
	_inputFd = -1;
	_outputFd = -1;
	_bodyOffset = 0;
	_output.clear();
}

/**
 * @brief Restores default signal handling in the child process.
 */
void	CGI::resetSignals()
{
	if (std::signal(SIGPIPE, SIG_DFL) == SIG_ERR
		|| std::signal(SIGINT, SIG_DFL) == SIG_ERR
		|| std::signal(SIGTERM, SIG_DFL) == SIG_ERR)
	std::exit(126);
}

/**
 * @brief Builds the environment variables for the CGI script.
 */
static void buildCgiEnvironment(const Request& request, const std::string& script,
	std::vector<std::string>& environment)
{
	std::string scriptName = request.path;
	if (!scriptName.empty() && scriptName[scriptName.size() - 1] == '/')
		scriptName += script;

	environment.push_back("GATEWAY_INTERFACE=CGI/1.1");
	environment.push_back("SERVER_SOFTWARE=webserv");
	environment.push_back("SERVER_PROTOCOL=" + request.version);
	environment.push_back("REQUEST_METHOD=" + request.method);
	environment.push_back("QUERY_STRING=" + request.query);
	environment.push_back("SCRIPT_NAME=" + scriptName);
	environment.push_back("SCRIPT_FILENAME=" + script);
	environment.push_back("PATH_INFO=");
	environment.push_back("REQUEST_URI=" + request.rawTarget);
	// The parser already decoded chunked input; use the actual body size.
	environment.push_back("CONTENT_LENGTH=" + std::to_string(request.body.size()));

	for (std::map<std::string, std::string>::const_iterator it = request.headers.begin();
		it != request.headers.end(); ++it)
	{
		if (it->first == "content-type")
		{
			environment.push_back("CONTENT_TYPE=" + it->second);
			continue;
		}
		if (it->first == "content-length" || it->first == "transfer-encoding"
			|| it->first == "connection" || it->first == "proxy")
			continue;
		std::string name = it->first;
		for (size_t i = 0; i < name.size(); ++i)
		{
			if (name[i] == '-')
				name[i] = '_';
			else if (name[i] >= 'a' && name[i] <= 'z')
				name[i] = name[i] - 'a' + 'A';
		}
		environment.push_back("HTTP_" + name + "=" + it->second);
	}
}

/**
 * @brief Connects the CGI pipes to stdin and stdout, then closes the original ends.
 */
static bool setupChildPipes(const int inputPipe[2], const int outputPipe[2])
{
	if (dup2(inputPipe[0], STDIN_FILENO) == -1 || dup2(outputPipe[1], STDOUT_FILENO) == -1)
		return false;
	for (size_t i = 0; i < 2; ++i)
	{
		if (inputPipe[i] > STDERR_FILENO)
			close(inputPipe[i]);
		if (outputPipe[i] > STDERR_FILENO)
			close(outputPipe[i]);
	}
	return true;
}

/**
 * @brief Prepares the child and runs the CGI script.
 */
bool CGI::startChild(const Request& request, const LocationConfig& lc, const std::string& scriptPath, int inputPipe[2], int outputPipe[2])
{
	// Check paths before chdir, while scriptPath still refers to the server directory.
	struct stat info;
	if (stat(scriptPath.c_str(), &info) == -1 || !S_ISREG(info.st_mode)
		|| access(scriptPath.c_str(), R_OK) == -1)
	{
		Logger::error("CGI script is not a readable file: " + scriptPath);
		std::exit(127);
	}
	std::string interpreter = lc.cgi_path;
	std::string directory = ".";
	std::string script = scriptPath;
	size_t slash = scriptPath.find_last_of('/');
	if (slash != std::string::npos)
	{
		directory = scriptPath.substr(0, slash + 1);
		script = scriptPath.substr(slash + 1);
	}

	std::vector<std::string> environment;
	buildCgiEnvironment(request, script, environment);

	std::vector<char*> env;
	for (size_t i = 0; i < environment.size(); ++i)
		env.push_back(&environment[i][0]);
	env.push_back(NULL);
	// script contains only the filename after splitting the directory.
	char* args[] = {&interpreter[0], &script[0], NULL};

	if (!setupChildPipes(inputPipe, outputPipe))
	{
		// TODO: not close input and output pipes? 
		Logger::systemError(Logger::ERROR, "CGI dup2 failed", errno);
		std::exit(126);
	}
	if (chdir(directory.c_str()) == -1)
	{
		Logger::systemError(Logger::ERROR, "CGI chdir failed", errno);
		std::exit(126);
	}
	execve(interpreter.c_str(), args, &env[0]);
	Logger::systemError(Logger::ERROR, "CGI execve failed", errno);
	std::exit(127);
}
/**
 * @brief Creates the pipes, forks the child, and stores the parent pipe ends.
 */
bool CGI::start(const Request& request, const LocationConfig& lc, const std::string& scriptPath)
{
	if (_pid != -1 || _inputFd != -1 || _outputFd != -1)
	{
		Logger::error("CGI already started: clean up before starting again");
		return false;
	}
	if (lc.cgi_path.empty() || lc.cgi_path[0] != '/' || scriptPath.empty())
	{
		Logger::error("CGI requires an absolute interpreter path and a script path");
		return false;
	}
	if (scriptPath.size() < 3 || scriptPath.compare(scriptPath.size() - 3, 3, ".py") != 0)
	{
		Logger::error("CGI only supports .py scripts");
		return false;
	}
	int inputPipe[2];
	int outputPipe[2];

	if (pipe(inputPipe) == -1)
	{
		Logger::error("CGI input pipe creation failed");
		return false;
	}

	if (pipe(outputPipe) == -1)
	{
		Logger::error("CGI output pipe creation failed");
		close(inputPipe[0]);
		close(inputPipe[1]);
		return false;
	}

	// Later CGI children must not keep the parent's ends of these pipes open.
	// TODO: why only set there as non blocking and closeexec? I know it would be closed after fork, but in the child process, when are they being closed?
	if (!Utils::setNonBlocking(inputPipe[1])
		|| !Utils::setNonBlocking(outputPipe[0])
		|| !Utils::setCloseExec(inputPipe[1])
		|| !Utils::setCloseExec(outputPipe[0]))
	{
		close(inputPipe[0]);
		close(inputPipe[1]);
		close(outputPipe[0]);
		close(outputPipe[1]);
		return false;
	}

	_pid = fork();

	if (_pid == -1)
	{
		Logger::error("CGI fork failed");
		close(inputPipe[0]);
		close(inputPipe[1]);
		close(outputPipe[0]);
		close(outputPipe[1]);
		return false;
	}

	if (_pid == 0)
	{
		resetSignals();
		startChild(request, lc, scriptPath, inputPipe, outputPipe);
		std::exit(127);
	}

	close(inputPipe[0]);
	close(outputPipe[1]);

	_startedAt = std::chrono::steady_clock::now();
	_exitStatus = -1;
	_inputFd = inputPipe[1];
	_outputFd = outputPipe[0];
	_bodyOffset = 0;
	_output.clear();
	Logger::debug("CGI parent started: pid=" + std::to_string(_pid));
	Logger::debug("CGI input fd=" + std::to_string(_inputFd));
	Logger::debug("CGI output fd=" + std::to_string(_outputFd));
	return true;
}
