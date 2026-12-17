import os
import sys

for fd in os.environ["QUERY_STRING"].split(","):
    try:
        os.fstat(int(fd))
    except OSError:
        pass
    else:
        raise AssertionError("server descriptor leaked into CGI")

# Both argv and SCRIPT_FILENAME must identify the script from its working directory.
assert os.path.isfile(sys.argv[0])
assert os.path.isfile(os.environ["SCRIPT_FILENAME"])
with open("echo.py", "rb") as sibling:
    assert sibling.read()
sys.stdout.buffer.write(b"Content-Type: text/plain\r\n\r\nisolated")
