"""Exercise the real TV4 terminal, demo server and private stock over TCP."""

import json
import os
from pathlib import Path
import queue
import re
import select
import socket
import subprocess
import threading


BIN = Path("bin/member4")
TOKEN = "member4-radar-demo"

def trace(kind, text):
    if os.environ.get("TV4_TRACE"):
        print(f"[{kind}] {text}", flush=True)


def listener():
    sock = socket.socket()
    sock.bind(("127.0.0.1", 0))
    return sock


class Terminal:
    def __init__(self, port, *args, live=False):
        target = ["--live", "127.0.0.1", str(port)] if live else [str(port), "--terminal"]
        self.process = subprocess.Popen(
            [BIN / "castle_radar", *target, *args],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True,
        )
        self.lines = queue.Queue()
        threading.Thread(target=self.read_output, daemon=True).start()

    def read_output(self):
        for line in self.process.stdout:
            self.lines.put(line.rstrip())

    def send(self, command):
        self.process.stdin.write(command + "\n")
        self.process.stdin.flush()

    def expect(self, pattern):
        seen = []
        while True:
            try:
                line = self.lines.get(timeout=8)
            except queue.Empty:
                raise AssertionError(f"Missing {pattern!r}, got {seen!r}") from None
            seen.append(line)
            if re.search(pattern, line):
                return seen

    def close(self):
        if self.process.poll() is None:
            self.send("quit")
            try:
                assert self.process.wait(timeout=4) == 0
            finally:
                if self.process.poll() is None:
                    self.process.kill()
                    self.process.wait()


def relay(downstream, upstream, old_reply_ready, commands, disturb):
    """Hold one real reply behind a newer event and drop an equip reply."""
    buffers = {downstream: b"", upstream: b""}
    pending = None
    old_reply = None
    snapshots = 0
    while readable := select.select(list(buffers), [], [], 10)[0]:
        for source in readable:
            chunk = source.recv(8192)
            if not chunk:
                return
            buffers[source] += chunk
            while b"\r\n" in buffers[source]:
                frame, buffers[source] = buffers[source].split(b"\r\n", 1)
                message = json.loads(frame)
                wire = frame + b"\r\n"
                if source is downstream:
                    pending = message["cmd"]
                    commands.put(pending)
                    upstream.sendall(wire)
                    continue
                if disturb and "status" in message:
                    if pending == "GET_CASTLE_INFO":
                        snapshots += 1
                        if snapshots == 2:
                            old_reply = wire
                            old_reply_ready.set()
                            continue
                    if pending == "EQUIP_DEFENSE":
                        assert message["status"] == 200
                        continue
                if disturb and pending == "EQUIP_DEFENSE" and message.get("event") == "CASTLE_UPDATED":
                    continue
                downstream.sendall(wire)
                if old_reply and message.get("event") == "CASTLE_UPDATED":
                    downstream.sendall(old_reply)
                    old_reply = None


def proxy(listener_socket, demo_port, old_reply_ready, commands, errors):
    try:
        for disturb in (True, False):
            downstream, _ = listener_socket.accept()
            with downstream, socket.create_connection(("127.0.0.1", demo_port), timeout=4) as upstream:
                relay(downstream, upstream, old_reply_ready, commands, disturb)
    except (OSError, AssertionError) as error:
        errors.put(error)


def teammate_equip(port):
    with socket.create_connection(("127.0.0.1", port), timeout=4) as sock, sock.makefile("rb") as lines:
        data = {"castle_id": 1}
        for command in ("GET_CASTLE_INFO", "EQUIP_DEFENSE"):
            request = dict(cmd=command, token=TOKEN, data=data)
            sock.sendall(json.dumps(request).encode() + b"\r\n")
            reply = json.loads(lines.readline())
            assert reply["status"] == 200, reply
            if command == "GET_CASTLE_INFO":
                data.update(item="fence", expected_revision=reply["data"]["castles"][0]["revision"])


def main():
    with listener() as reserved:
        demo_port = reserved.getsockname()[1]
    with listener() as proxy_socket:
        proxy_socket.listen()
        proxy_socket.settimeout(10)
        demo = subprocess.Popen([BIN / "radar_demo", str(demo_port), "--defended"],
                                stdout=subprocess.PIPE, text=True)
        terminals = []
        try:
            assert select.select([demo.stdout], [], [], 4)[0], "Demo did not start"
            assert demo.stdout.readline().strip().endswith(f":{demo_port}")
            old_reply_ready = threading.Event()
            commands, errors = queue.Queue(), queue.Queue()
            worker = threading.Thread(target=proxy, daemon=True,
                                      args=(proxy_socket, demo_port, old_reply_ready, commands, errors))
            worker.start()
            blue = Terminal(proxy_socket.getsockname()[1])
            terminals.append(blue)
            red = Terminal(demo_port, "--red")
            terminals.append(red)
            for terminal in terminals:
                terminal.expect(r"Team stock: fence=1 wood_wall=2")
            trace("CASE", "Stale TCP snapshot and closed question on both clients")
            red.send("question 1")
            red.expect(r"^D\. ")
            blue.send("refresh")
            assert old_reply_ready.wait(4), "Refresh response was not held"
            teammate_equip(demo_port)
            red.expect(r"Castle 1 \| Blue Team \| DEF 200 .*fence")
            red.send("answer 1 A")
            trace("OUT", red.expect("Open the current question before answering.")[-1])
            blue.expect(r"Castle 1 \| Blue Team \| DEF 200 .*fence")
            lines = blue.expect(r"Team stock: fence=0 wood_wall=2")
            assert not any(line.startswith("Castle 1 | Blue Team | DEF 0 |") for line in lines), lines
            trace("OUT", lines[-1])
            trace("PASS", "Stale snapshot ignored and stale question closed")
            trace("CASE", "Applied equip with lost response, timeout and reconnect")
            blue.send("castle_equip 1 wood_wall")
            red.expect(r"Castle 1 \| Blue Team \| DEF 1200 .*wood_wall.*fence")
            trace("OUT", blue.expect("Request timed out")[-1])
            red.send("castle_attack 1 ballista")
            red.expect(r"Castle 1 \| Blue Team \| DEF 200 .*fence")
            red.expect(r"Team stock: fence=1 wood_wall=2 .*ballista=0")
            blue.send("reconnect")
            blue.expect(r"Castle 1 \| Blue Team \| DEF 200 .*fence")
            trace("OUT", blue.expect(r"Team stock: fence=0 wood_wall=1 .*ballista=1")[-1])
            sent = list(commands.queue)
            assert sent.count("EQUIP_DEFENSE") == 1, sent
            assert sent[-2:] == ["GET_CASTLE_INFO", "GET_RESOURCES"], sent
            trace("OUT", f"EQUIP_DEFENSE requests={sent.count('EQUIP_DEFENSE')}; after reconnect={sent[-2:]}")
            trace("PASS", "Applied equip reconciled without replay")
            trace("CASE", "Weak weapon feedback in the radar")
            blue.send("castle_attack 3 ballista")
            trace("OUT", blue.expect(r"Server 465: Your weapon is too weak to destroy the outer wall\. \(ATK 1000, outer wall DEF 3000\)")[-1])
            assert errors.empty(), list(errors.queue)
            trace("PASS", "Weak weapon reported with actual ATK and DEF")
            print("TV4 TCP sync: stale reply ignored, peer updates received, lost equip reconciled, weak weapon reported as 465.")
        finally:
            for terminal in terminals:
                terminal.close()
            demo.terminate()
            demo.wait(timeout=4)


if __name__ == "__main__":
    main()
