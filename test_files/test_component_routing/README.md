# Request handling component tests

Run from the repository root:

```sh
make test-component-routing
```

The suite uses TestRunner.hpp, the real Client, parser, routing utilities and
response builder. It does not start a listening server or a poll loop.
executeRequest() drives a complete, valid request through production code;
parseResponse() independently inspects its serialized HTTP response.
Intermediate execution failures fail the current case and do not stop later cases.
CGI execution is excluded.

## Coverage

- Static files: text, HTML, nested paths, percent-encoded spaces, custom 404 page.
- Directories: GET trailing-slash redirect, index, index before autoindex,
  missing index, disabled listing, direct files with listing disabled,
  normal and empty listings, nested links, hidden and dot entries, HTML escaping
  and filename URL encoding.
- Methods and redirects: rejected POST/DELETE preserve files and prevent uploads;
  configured redirects, including the current redirect-before-method policy.
- DELETE: success, missing file and directory rejection; check filesystem effects
  and preservation of unrelated files.
- Uploads: POST trailing-slash redirect, successful text and binary uploads,
  missing request target, disabled upload and missing upload store.
- Upload/download round trips: text, binary bytes (including NUL), and a missing
  POST target; follow the returned Location using the same configuration.

Read-only cases use repository fixtures. Each mutating case owns a fresh mkdtemp
folder and prepares copies of the needed fixtures. Its destructor removes created
files and directories even if the case throws. Repository fixtures are never
uploaded into or deleted. Empty directories are created at runtime.
Upload filenames are discovered from the output directory rather than predicted
from the clock or counter. Location checks require an absolute path ending with
the created filename. Dedicated round-trip cases configure /upload with root
and upload_store pointing to the same temporary directory, then GET the returned
Location and compare the downloaded bytes with the uploaded bytes.

## Upload filenames

The browser posts raw file bytes with `X-Filename: encodeURIComponent(file.name)`.
The server preserves that name and tries `_1`, `_2`, etc. before the last extension
when a name already exists. Requests without X-Filename use `upload.bin` with the
same collision handling. Filenames must be single components, not paths.
Exclusive file creation prevents overwriting files, directories, or symlinks.

Named-upload cases check repeated names, occupied suffixes, extensionless names,
dotfiles, directory and symlink collisions, binary bytes, invalid names, encoded
Location URLs, and listing links. Listing assertions verify HTML escaping and
uppercase percent encoding.

Error cases configure real custom error pages so fallback-to-500 behavior does
not obscure routing status checks. General parser errors, socket I/O, connection
cleanup, CGI and error-page fallback behavior are outside this suite's coverage.

## CI

The workflow runs unit tests and component tests as separate steps for g++ and
clang++. Matrix fail-fast is disabled so a failure does not cancel the other
compiler. Listing and upload filename checks run as ordinary assertions.
