"""Check example configs against the actual server on temporary local ports."""

from contextlib import contextmanager, ExitStack
import http.client
from pathlib import Path
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
SERVER = ROOT / "webserv"


def expect_rejected(config, message):
    result = subprocess.run(
        [SERVER, config], cwd=ROOT, capture_output=True, text=True, timeout=5
    )
    assert result.returncode == 1, (config.name, result.returncode, result.stderr)
    assert message in result.stderr, (config.name, result.stderr)


def check_invalid_configs():
    cases = {
        "invalid-host": "Invalid host",
        "invalid-port": "Invalid port",
        "missing-semicolon": "Expected ';'",
        "duplicate-listen": "Duplicate server directive: listen",
        "body-size-overflow": "client_max_body_size too large",
        "upload-without-store": "Upload enabled but upload_store is missing",
        "relative-cgi-path": "cgi_path must be an absolute path",
        "missing-cgi-path": "cgi_extension requires cgi_path",
        "conflicting-listeners": "address conflicts",
    }
    for name, message in cases.items():
        expect_rejected(ROOT / "config" / "invalid" / (name + ".conf"), message)
        print(f"PASS: rejected {name}")


def reserve_port(stack):
    reservation = stack.enter_context(socket.socket())
    reservation.bind(("127.0.0.1", 0))
    return reservation


@contextmanager
def run_example(name, work):
    source = (ROOT / "config" / name).read_text()
    with ExitStack() as stack:
        ports = []

        def replace_port(match):
            port = reserve_port(stack).getsockname()[1]
            ports.append(port)
            return f"listen {port};"

        config = work / name
        config.write_text(
            re.sub(r"listen \d+;", replace_port, source)
            .replace("cgi_path /usr/bin/python3;", f"cgi_path {sys.executable};")
        )

    with tempfile.TemporaryFile(mode="w+") as log:
        process = subprocess.Popen([SERVER, config], cwd=work, stdout=log, stderr=log)
        try:
            for port in ports:
                for _ in range(100):
                    assert process.poll() is None, "Server exited at startup"
                    try:
                        with socket.create_connection(("127.0.0.1", port), timeout=0.1):
                            break
                    except OSError:
                        time.sleep(0.05)
                else:
                    raise AssertionError(f"Server did not listen on {port}")
            yield ports
        except Exception:
            log.seek(0)
            print(log.read(), file=sys.stderr)
            raise
        finally:
            process.terminate()
            try:
                process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()


def request(port, path, method="GET", body=None, headers=None):
    connection = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
    try:
        connection.request(method, path, body=body, headers=headers or {})
        response = connection.getresponse()
        return response.status, dict((k.lower(), v) for k, v in response.getheaders()), response.read()
    finally:
        connection.close()


def check_examples(work):
    with run_example("default.conf", work) as (port,):
        status, _, body = request(port, "/")
        assert status == 200 and body == (work / "www/index.html").read_bytes()
        status, _, body = request(port, "/not-found-config-test")
        assert status == 404 and body == (work / "www/errors/404.html").read_bytes()
        status, _, body = request(port, "/files/")
        assert status == 200 and b"sayHello.html" in body
        status, headers, _ = request(port, "/old")
        assert status == 301 and headers["location"] == "/"

        form = b"message=config-test"
        status, _, body = request(port, "/cgi-bin/test.py", "POST", form)
        assert status == 200 and b"Method: POST" in body and b"Body: " + form in body
        assert request(port, "/cgi-bin/test.py", "POST", b"x" * 1025)[0] == 413
        status, headers, _ = request(
            port, "/upload/", "POST", b"x" * 3072, {"X-Filename": "config-test.txt"}
        )
        assert status == 201 and headers["location"] == "/upload/config-test.txt"
        assert (work / "www/uploads/config-test.txt").read_bytes() == b"x" * 3072
        assert request(port, headers["location"], "DELETE")[0] == 204

    with run_example("new.conf", work) as (port, second_port):
        assert request(port, "/files/")[0] == 403
        status, headers, _ = request(port, "/old")
        assert status == 302 and headers["location"] == "/files/sayHello.html"
        assert request(port, "/upload/", "POST", b"x" * 3072)[0] == 413
        status, headers, _ = request(
            port, "/upload/", "POST", b"x" * 2048, {"X-Filename": "config-test.txt"}
        )
        assert status == 201
        status, _, body = request(port, headers["location"])
        assert status == 200 and body == b"x" * 2048
        status, headers, _ = request(port, "/upload/config-test.txt", "DELETE")
        assert status == 405 and headers["allow"] == "GET, POST"
        status, headers, body = request(port, "/upload/config-test.txt", "PUT")
        assert status == 501 and "allow" not in headers and b"Not Implemented" in body
        status, _, body = request(second_port, "/")
        assert status == 200 and body == (work / "www/files/sayHello.html").read_bytes()

    print("PASS: config controls listeners, roots, index, autoindex, methods, redirects, errors, body limits, uploads, and CGI")


def check_occupied_port(work):
    with ExitStack() as stack:
        reservation = reserve_port(stack)
        reservation.listen()
        port = reservation.getsockname()[1]
        config = work / "occupied.conf"
        config.write_text(f"server {{ host 127.0.0.1; listen {port}; root www; }}\n")
        expect_rejected(config, "bind: address already in use")
    print("PASS: a valid config with an occupied port exits with an error")


if __name__ == "__main__":
    check_invalid_configs()
    with tempfile.TemporaryDirectory(prefix="webserv-config-") as directory:
        work = Path(directory)
        shutil.copytree(ROOT / "www", work / "www", ignore=shutil.ignore_patterns("uploads"))
        (work / "www" / "uploads").mkdir()
        check_examples(work)
        check_occupied_port(work)
