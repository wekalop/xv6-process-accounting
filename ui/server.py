#!/usr/bin/env python3
"""Dashboard server: boots Xv6 in QEMU and shows its accounting data live.

    python ui/server.py            then open http://127.0.0.1:8765

Only the Python standard library is used. Xv6 runs `uifeed`, which prints one
checksummed frame per interval on the serial console (format: user/uifeed.c).
This server separates those frames from normal console text and sends both to
the browser. It does not calculate any statistic itself.
"""

import argparse
import json
import os
import queue
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
from collections import deque
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
WORKLOADS = ("hog", "sleepy", "grower", "spawner", "pingpong", "caller")
PROC_FIELDS = ("pid", "ppid", "state", "pct10", "utime", "stime", "mem", "peak",
               "nsched", "nvcsw", "nivcsw", "nsyscall", "start")
EXIT_FIELDS = ("seq", "pid", "ppid", "start", "end", "utime", "stime", "peak",
               "nvcsw", "nivcsw", "xstate")
SYS_FIELDS = ("ticks", "ncpu", "nproc", "freemem", "idleticks", "busy10", "dropped")
FEED_LINE = re.compile(r"~([SPXE],[^~*\r\n]*)\*([0-9A-F]{2})\r?\n")


# Finds qemu-system-riscv64: the QEMU variable, PATH, then usual install folders.
def find_qemu():
    name = "qemu-system-riscv64"
    for c in (os.environ.get("QEMU"), shutil.which(name), r"L:\qemu\%s.exe" % name,
              r"C:\Program Files\qemu\%s.exe" % name):
        if c and Path(c).is_file():
            return str(c)
    return None


class FeedParser:
    """Splits the console stream into accounting frames and plain text."""

    # on_frame gets each complete sample; on_text gets everything else.
    def __init__(self, on_frame, on_text):
        self.on_frame, self.on_text = on_frame, on_text
        self.buf = ""
        self.sys = None
        self.procs, self.exits = [], []
        self.bad = 0

    # Takes new console output; sends out complete samples and plain text.
    def feed(self, text):
        self.buf += text
        while True:
            m = FEED_LINE.search(self.buf)
            if not m:
                break
            self._text(self.buf[:m.start()])
            self.buf = self.buf[m.end():]
            body, want = m.group(1), int(m.group(2), 16)
            if sum(body.encode("latin-1")) & 255 == want:
                self._line(body)
            else:
                self.bad += 1
        # Hold back only what could still become a feed line.
        i = self.buf.rfind("~")
        if i < 0 or len(self.buf) - i > 300:
            i = len(self.buf)
        self._text(self.buf[:i])
        self.buf = self.buf[i:]

    # Passes plain console text on, if there is any.
    def _text(self, s):
        if s:
            self.on_text(s)

    # Reads one checked feed line (S, P, X or E) into the sample being built.
    def _line(self, body):
        kind, *v = body.split(",")
        try:
            if kind == "S":
                self.sys = dict(zip(SYS_FIELDS, map(int, v), strict=True))
                self.procs, self.exits = [], []
            elif kind == "P":
                p = dict(zip(PROC_FIELDS, map(int, v[:-1]), strict=True))
                p["name"] = v[-1]
                self.procs.append(p)
            elif kind == "X":
                x = dict(zip(EXIT_FIELDS, map(int, v[:-1]), strict=True))
                x["name"] = v[-1]
                self.exits.append(x)
            elif kind == "E":
                ticks, n = map(int, v)
                # A damaged line makes the process list incomplete. Skip the
                # list then, but keep exit records: each is complete by itself.
                whole = bool(self.sys) and self.sys["ticks"] == ticks and len(self.procs) == n
                self.on_frame(self.sys if whole else None, self.procs, self.exits)
                self.sys = None
        except ValueError:
            self.bad += 1


class Machine:
    """One Xv6 virtual machine and everything learned from it."""

    # qemu is the path to QEMU, or None if it was not found.
    def __init__(self, qemu):
        self.qemu = qemu
        self.lock = threading.RLock()
        self.clients = set()
        self.proc = self.sock = self.tmp = None
        self.generation = 0
        self.reset("off")

    # Forgets everything from the last run and sets a new status.
    def reset(self, status, cpus=0):
        self.status, self.cpus, self.error = status, cpus, ""
        self.frames = deque(maxlen=240)
        self.exits = {}
        self.text = ""
        self.boot_text = ""
        self.last_frame = 0.0

    # ---- browser side ----
    def snapshot(self):
        return {"type": "hello", "status": self.status, "cpus": self.cpus, "error": self.error,
                "frames": list(self.frames), "exits": list(self.exits.values()),
                "text": self.text, "workloads": WORKLOADS}

    # Gives a new page its own message queue, starting with a snapshot.
    def subscribe(self):
        q = queue.Queue(maxsize=500)
        with self.lock:
            q.put(self.snapshot())
            self.clients.add(q)
        return q

    # Sends a message to every open page; drops pages that stopped reading.
    def publish(self, msg):
        for q in list(self.clients):
            try:
                q.put_nowait(msg)
            except queue.Full:
                self.clients.discard(q)

    # Changes the status (off, booting, running or panic) and tells every page.
    def set_status(self, status, error=""):
        self.status, self.error = status, error
        self.publish({"type": "status", "status": status, "cpus": self.cpus, "error": error})

    # ---- Xv6 side ----
    def start(self, cpus, interval):
        with self.lock:
            self.stop()
            kernel, disk = ROOT / "kernel" / "kernel", ROOT / "fs.img"
            if not self.qemu:
                raise RuntimeError("QEMU not found. Set the QEMU environment variable to its full path.")
            if not kernel.is_file() or not disk.is_file():
                raise RuntimeError("Xv6 is not built yet. See ui/README.md, step 1.")
            # Run on a copy, so the dashboard never changes the real disk image.
            self.tmp = tempfile.mkdtemp(prefix="xv6ui-")
            shutil.copyfile(kernel, Path(self.tmp) / "kernel")
            shutil.copyfile(disk, Path(self.tmp) / "fs.img")
            listener = socket.create_server(("127.0.0.1", 0))
            listener.settimeout(15)
            port = listener.getsockname()[1]
            args = [self.qemu, "-machine", "virt", "-bios", "none", "-kernel", "kernel",
                    "-m", "128M", "-smp", str(cpus), "-display", "none", "-monitor", "none",
                    "-serial", "tcp:127.0.0.1:%d" % port,
                    "-global", "virtio-mmio.force-legacy=false",
                    "-drive", "file=fs.img,if=none,format=raw,id=x0",
                    "-device", "virtio-blk-device,drive=x0,bus=virtio-mmio-bus.0"]
            self.generation += 1
            self.reset("booting", cpus)
            self.publish(self.snapshot())
            log = open(Path(self.tmp) / "qemu.log", "wb")
            flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
            self.proc = subprocess.Popen(args, cwd=self.tmp, stdin=subprocess.DEVNULL,
                                         stdout=log, stderr=log, creationflags=flags)
            log.close()
            try:
                self.sock, _ = listener.accept()
            except OSError:
                detail = (Path(self.tmp) / "qemu.log").read_text(errors="replace").strip()
                self.stop()
                raise RuntimeError("QEMU did not start. " + detail[-300:])
            finally:
                listener.close()
            self.sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            threading.Thread(target=self._reader, daemon=True,
                             args=(self.sock, self.generation, interval)).start()

    # Stops QEMU and deletes the temporary disk copy.
    def stop(self):
        with self.lock:
            self.generation += 1
            if self.proc:
                self.proc.kill()
                self.proc.wait()
            if self.sock:
                self.sock.close()
            if self.tmp:
                shutil.rmtree(self.tmp, ignore_errors=True)
            self.proc = self.sock = self.tmp = None
            if self.status != "off":
                self.set_status("off")

    # Runs in the background: reads the Xv6 console until QEMU stops.
    def _reader(self, sock, gen, interval):
        parser = FeedParser(self._on_frame, self._on_text)
        while True:
            try:
                data = sock.recv(65536)
            except OSError:
                data = b""
            with self.lock:
                if gen != self.generation:
                    return
                if not data:
                    self.stop()
                    return
                parser.feed(data.decode("latin-1"))
                if self.status == "booting" and "init: starting sh" in self.boot_text \
                        and self.boot_text.rstrip(" ").endswith("$"):
                    self.set_status("running")
                    self._send("uifeed %d &\n" % interval)

    # Keeps the console text and watches it for boot and crash messages.
    def _on_text(self, s):
        s = s.replace("\r", "")
        if self.status == "booting":
            self.boot_text += s
        self.text = (self.text + s)[-20000:]
        self.publish({"type": "text", "text": s})
        if "panic:" in self.text[-400:] and self.status != "panic":
            self.set_status("panic", "The Xv6 kernel panicked. See the console.")

    # Stores a new sample and its new exit records, and sends them to the pages.
    def _on_frame(self, system, procs, exits):
        self.last_frame = time.monotonic()
        fresh = [x for x in exits if x["seq"] not in self.exits]
        for x in fresh:
            self.exits[x["seq"]] = x
        while len(self.exits) > 2000:
            self.exits.pop(next(iter(self.exits)))
        frame = {"sys": system, "procs": procs} if system else None
        if frame:
            self.frames.append(frame)
        self.publish({"type": "frame", "frame": frame, "exits": fresh})

    # Sends raw characters to the Xv6 console.
    def _send(self, s):
        self.sock.sendall(s.encode("ascii"))

    def command(self, text):
        """Type one line at the Xv6 shell."""
        if not re.fullmatch(r"[\x20-\x7d]{1,100}", text):
            raise ValueError("Commands are 1 to 100 plain characters.")
        self._type(text + "\n")

    # Types text at the Xv6 shell, waiting first for the feed to be quiet.
    def _type(self, s):
        with self.lock:
            if self.status != "running":
                raise RuntimeError("Xv6 is not running.")
            seen = self.last_frame
        # Type just after a frame ends, so the echo does not land inside one.
        deadline = time.monotonic() + 1.5
        while self.last_frame == seen and time.monotonic() < deadline:
            time.sleep(0.005)
        with self.lock:
            if self.status != "running":
                raise RuntimeError("Xv6 is not running.")
            self._send(s)

    # Starts `count` copies of a demo workload in the background.
    def launch(self, name, count):
        if name not in WORKLOADS:
            raise ValueError("Unknown workload.")
        # xv6's shell reads one command per line; type them as separate lines.
        self._type("".join("%s &\n" % name for _ in range(count)))


class Handler(BaseHTTPRequestHandler):
    machine = None
    port = 0
    protocol_version = "HTTP/1.1"

    # Keeps the terminal quiet: no line per request.
    def log_message(self, *a):
        pass

    def _local(self):
        # Refuse other websites: they cannot set this Host and header.
        host = self.headers.get("Host", "")
        return host in ("127.0.0.1:%d" % self.port, "localhost:%d" % self.port)

    # Sends an HTTP response; dicts and lists are sent as JSON.
    def _reply(self, code, body, ctype="application/json"):
        if not isinstance(body, bytes):
            body = json.dumps(body).encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    # Serves the page, and the live event stream at /events.
    def do_GET(self):
        if not self._local():
            return self._reply(403, {"error": "forbidden"})
        if self.path == "/":
            return self._reply(200, (HERE / "index.html").read_bytes(), "text/html; charset=utf-8")
        if self.path == "/events":
            return self._events()
        self._reply(404, {"error": "not found"})

    # Streams machine updates to one page until it closes.
    def _events(self):
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Connection", "close")
        self.end_headers()
        self.close_connection = True
        q = self.machine.subscribe()
        try:
            while q in self.machine.clients:
                try:
                    data = "data: %s\n\n" % json.dumps(q.get(timeout=10))
                except queue.Empty:
                    data = ": alive\n\n"
                self.wfile.write(data.encode())
                self.wfile.flush()
        except OSError:
            pass
        finally:
            self.machine.clients.discard(q)

    # Handles the page's buttons: start, stop, launch, kill, command, procdump.
    def do_POST(self):
        size = int(self.headers.get("Content-Length") or 0)
        if not self._local() or self.headers.get("X-Xv6-UI") != "1" or size > 4096:
            self.close_connection = True
            return self._reply(403, {"error": "forbidden"})
        try:
            req = json.loads(self.rfile.read(size) or b"{}")
            m = self.machine
            if self.path == "/api/start":
                cpus, interval = int(req.get("cpus", 3)), int(req.get("interval", 5))
                if not (1 <= cpus <= 8 and 2 <= interval <= 50):
                    raise ValueError("CPUs must be 1 to 8 and the interval 2 to 50 ticks.")
                m.start(cpus, interval)
            elif self.path == "/api/stop":
                m.stop()
            elif self.path == "/api/launch":
                m.launch(req.get("name"), max(1, min(4, int(req.get("count", 1)))))
            elif self.path == "/api/kill":
                pids = [int(p) for p in req["pids"]][:12]
                if not pids or min(pids) < 3:
                    raise ValueError("init and the shell cannot be killed from here.")
                m.command("kill " + " ".join(map(str, pids)))
            elif self.path == "/api/command":
                m.command(str(req.get("text", "")))
            elif self.path == "/api/procdump":
                m._type("\x10")
            else:
                return self._reply(404, {"error": "not found"})
            self._reply(200, {"ok": True})
        except (ValueError, KeyError, TypeError, RuntimeError, OSError) as e:
            self._reply(400, {"error": str(e)})


class Server(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = os.name != "nt"


# Starts the web server on 127.0.0.1 and serves until Ctrl-C.
def main():
    ap = argparse.ArgumentParser(description="Live dashboard for Xv6 process accounting")
    ap.add_argument("--port", type=int, default=8765)
    args = ap.parse_args()
    Handler.machine = Machine(find_qemu())
    Handler.port = args.port
    server = Server(("127.0.0.1", args.port), Handler)
    print("Xv6 dashboard: http://127.0.0.1:%d   (Ctrl-C to stop)" % args.port, flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        Handler.machine.stop()


if __name__ == "__main__":
    sys.exit(main())
