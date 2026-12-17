*This project has been created as part of the 42 curriculum by gshekari, hogu, jdong.*

## Description

Webserv is a C++ HTTP server developed for the 42 curriculum. It uses a single `poll()` event loop to handle client sockets and CGI pipes. The project helps us understand HTTP requests and responses, non-blocking sockets, configuration parsing, and process management.

The server supports GET, POST, DELETE, static files, directory listing, redirects, custom error pages, file uploads, request-body limits, and Python CGI.

## Instructions

Requirements: a Unix-like system, Make, a C++ compiler, and Python 3 for CGI and its tests. The current Makefile uses C++11; the supplied subject requires C++98, so this still needs to be resolved before submission.

Build and run from the repository root:

```sh
make
./webserv config/default.conf
```

Without a configuration argument, the server uses `config/default.conf`. Open http://127.0.0.1:8080/ to use the browser test page. Stop the server with Ctrl+C.

To print the parsed configuration and enable debug logs, run `./webserv --debug config/default.conf`.

The default configuration defines routes, allowed methods, roots, upload storage, body limits, and CGI settings. Set `cgi_path` to an existing absolute Python 3 interpreter path. The upload directory must exist and be writable. Relative paths are resolved from the directory where the server starts.

Run `./webserv config/new.conf` to compare two listeners: port 8081 serves the demo with directory listing disabled at `/files/` and a 2 KiB upload limit (10 KiB in the default config); port 8082 serves a different index page. Files in [config/invalid](config/invalid) are intentionally rejected. For example, `./webserv config/invalid/missing-cgi-path.conf` reports that `cgi_extension` requires `cgi_path`.

```sh
make test            # Unit and component tests, including CGI
make test-cgi-http   # HTTP CGI integration tests using a temporary local server
make test-config     # Invalid configs and HTTP behavior of the two valid examples
make clean           # Remove object files and test binaries
make fclean          # Also remove the server executable
make re              # Clean and rebuild
```

GitHub Actions builds and tests with GCC and Clang on Ubuntu. The CI workflow includes HTTP CGI and configuration integration tests. Workflow changes take effect after they are committed and pushed.

The separately supplied Linux x86-64 testers require a compatible Linux environment and have not been run on this Mac. Two older standalone tests, `test_match_location.cpp` and `server_nonblocking.cpp`, use outdated interfaces and are excluded from `make test`. Passing the available suites does not confirm full subject compliance.

## Resources

- The supplied 42 Webserv subject: project requirements and allowed functions.
- [RFC 9110 — HTTP Semantics](https://www.rfc-editor.org/rfc/rfc9110): methods, headers, and status codes.
- [RFC 9112 — HTTP/1.1](https://www.rfc-editor.org/rfc/rfc9112): message syntax and framing.
- [RFC 3875 — CGI/1.1](https://www.rfc-editor.org/rfc/rfc3875): CGI environment variables and script responses.
- System manuals: `man poll`, `man socket`, `man pipe`, `man fork`, `man dup2`, `man execve`, and `man waitpid`.
- [GitHub Actions documentation](https://docs.github.com/en/actions/get-started/understand-github-actions): automated build and test workflows.

AI was used to explain code, compare branches, investigate CGI failures, and assist with integration and targeted implementation changes. These included CGI path and descriptor handling, upload filenames, Makefile organization, and function comments.

AI also helped write and extend parser, routing, and CGI tests; run automated and browser checks; and inspect failures involving binary bodies, chunked requests, duplicate filenames, persistent connections, timeouts, concurrent requests, and cleanup. It assisted with the GitHub Actions pipeline, compiler selection, HTTP integration step, and this README.

The contributors remain responsible for understanding and reviewing AI-assisted code and tests, validating behavior, obtaining peer review, and explaining the implementation during evaluation.
