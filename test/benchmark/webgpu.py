"""Run an offscreen fungl benchmark in headless Chrome and write raw CSV to stdout."""

import argparse
import os
import re
import secrets
import shutil
import subprocess
import sys
import tempfile
import time
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
from urllib.parse import urlencode, urlsplit


def find_browser():
    for name in ("google-chrome", "chromium", "chromium-browser", "chrome", "msedge"):
        if path := shutil.which(name):
            return path
    if sys.platform == "darwin":
        return "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
    if sys.platform == "win32":
        for folder in ("PROGRAMFILES", "PROGRAMFILES(X86)", "LOCALAPPDATA"):
            if root := os.environ.get(folder):
                for name in ("Google/Chrome/Application/chrome.exe", "Microsoft/Edge/Application/msedge.exe"):
                    if (Path(root) / name).is_file():
                        return str(Path(root) / name)


def check_output(program, args, data, saved):
    # Asyncify can return zero after an error. Each resolution ends with
    # quality rows, so check the whole run before publishing its CSV.
    if program.stem == "fungl-path-benchmark":
        timings, quality, images = (0 if "--check" in args else 1536), 18, 39
    elif "--lines" in args:
        timings, quality, images = 162, 36, 21
    else:
        timings, quality, images = 384, 96, 51
    if (not data.startswith(b"width,height,")
            or data.count(b"\n") != 1 + timings + quality
            or data.count(b",quality,") != quality):
        sys.exit(f"Incomplete CSV. Expected {timings} timing rows and {quality} quality rows")
    if "--images" in args and len(saved) != images:
        sys.exit(f"Expected {images} PNGs, received {len(saved)}")


def run(program, browser, args, images):
    prefix = "/" + secrets.token_urlsafe(24) + "/"
    wasm = program.with_suffix(".wasm")
    files = {
        "webgpu.html": (Path(__file__).with_name("webgpu.html"), "text/html"),
        "benchmark.js": (program, "text/javascript"),
        wasm.name: (wasm, "application/wasm"),
    }
    result = None
    saved = set()

    class Handler(BaseHTTPRequestHandler):
        # Chrome can open a speculative second connection that sends no request.
        timeout = 10

        def log_message(self, *args):
            pass

        def do_GET(self):
            path = urlsplit(self.path).path
            if not path.startswith(prefix) or path[len(prefix):] not in files:
                return self.send_error(404)
            file, mime = files[path[len(prefix):]]
            data = file.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", mime)
            self.send_header("Content-Length", str(len(data)))
            self.send_header("Cross-Origin-Opener-Policy", "same-origin")
            self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
            self.end_headers()
            self.wfile.write(data)

        def do_POST(self):
            nonlocal result
            if self.headers.get("Origin") != origin or not self.path.startswith(prefix):
                return self.send_error(403)
            length = int(self.headers.get("Content-Length", 0))
            if not 0 < length <= 64 * 1024 * 1024:
                return self.send_error(400)
            name = self.path[len(prefix):]
            data = self.rfile.read(length)
            if len(data) != length:
                return self.send_error(400)
            if name == "log" or name == "failure":
                print(data.decode(), file=sys.stderr, flush=True)
                if name == "failure":
                    result = b""
            elif images and re.fullmatch(r"[0-9]+-[a-z0-9-]+\.png", name) and data.startswith(b"\x89PNG"):
                try:
                    (images / name).write_bytes(data)
                    saved.add(name)
                except OSError as error:
                    print(error, file=sys.stderr)
                    result = b""
                    return self.send_error(500)
            elif name == "csv":
                result = data
            else:
                return self.send_error(400)
            self.send_response(204)
            self.end_headers()

    with HTTPServer(("127.0.0.1", 0), Handler) as server, tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as profile:
        server.timeout = 1
        origin = f"http://127.0.0.1:{server.server_port}"
        query = urlencode({"arg": args}, doseq=True)
        command = [
            browser, "--headless", "--enable-gpu", "--user-data-dir=" + profile,
            "--no-first-run", "--no-default-browser-check", "--disable-background-networking",
            "--disable-extensions", "--disable-background-timer-throttling", "--disable-renderer-backgrounding",
            origin + prefix + "webgpu.html?" + query,
        ]
        deadline = time.monotonic() + 3600
        with subprocess.Popen(command, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) as process:
            try:
                while result is None:
                    if process.poll() is not None:
                        sys.exit("Browser exited before the benchmark finished")
                    if time.monotonic() >= deadline:
                        sys.exit("WebGPU benchmark timed out after one hour")
                    server.handle_request()
            finally:
                process.terminate()
                try:
                    process.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    process.kill()
    if not result:
        return 1
    check_output(program, args, result, saved)
    sys.stdout.buffer.write(result)
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("program", type=Path, help="built fungl-aa-benchmark.js or fungl-path-benchmark.js")
    parser.add_argument("--browser", default=find_browser(), help="Chrome or Chromium executable")
    parser.add_argument("--lines", action="store_true", help="measure just lines in the AA benchmark")
    parser.add_argument("--check", action="store_true", help="skip timing in the path benchmark")
    parser.add_argument("--images", type=Path, help="save PNGs to this directory")
    options = parser.parse_args()
    if not options.browser or not shutil.which(options.browser):
        parser.error("Cannot find Chrome or Chromium. Specify --browser PATH")
    program = options.program
    if program.name not in ("fungl-aa-benchmark.js", "fungl-path-benchmark.js"):
        parser.error("Expected fungl-aa-benchmark.js or fungl-path-benchmark.js")
    if not program.is_file() or not program.with_suffix(".wasm").is_file():
        parser.error(f"Build {program.stem} first. Both .js and .wasm files are required")
    if options.lines and program.stem != "fungl-aa-benchmark":
        parser.error("--lines requires fungl-aa-benchmark.js")
    if options.check and program.stem != "fungl-path-benchmark":
        parser.error("--check requires fungl-path-benchmark.js")

    args = []
    if options.lines:
        args.append("--lines")
    if options.check:
        args.append("--check")
    if options.images:
        options.images.mkdir(parents=True, exist_ok=True)
        args.extend(["--images", "/frames"])
    print(program.name, *args, file=sys.stderr)
    return run(program, options.browser, args, options.images)


if __name__ == "__main__":
    sys.exit(main())
