"""Play a two-team match on the real server with an isolated DB and test clock."""

import argparse
import ctypes
import json
import os
from pathlib import Path
import re
import shlex
import shutil
import socket
import subprocess
import tempfile
import time
from contextlib import ExitStack

from test_radar_sync import BIN, Terminal, listener, trace


class Peer:
    def __init__(self, sock):
        self.sock = sock
        self.reader = sock.makefile("rb")
        self.token = None
        self.events = []

    def receive(self):
        frame = self.reader.readline()
        assert frame, "Game server closed the TCP connection"
        return json.loads(frame)

    def call(self, cmd, expected=200, **data):
        request = dict(cmd=cmd, data=data)
        if self.token:
            request["token"] = self.token
        self.sock.sendall(json.dumps(request).encode() + b"\r\n")
        while True:
            reply = self.receive()
            if "status" in reply:
                assert reply["status"] == expected, (cmd, reply)
                return reply.get("data") or {}
            self.events.append(reply)

    def wait_event(self, name):
        while True:
            for index, event in enumerate(self.events):
                if event["event"] == name:
                    return self.events.pop(index)["payload"]
            self.events.append(self.receive())

    def castle(self):
        return self.call("GET_CASTLE_INFO", castle_id=1)["castles"][0]


def terminal_call(terminal, cmd, **data):
    terminal.send(f"send {cmd} {json.dumps(data)}")
    return terminal.expect(r"\[REPLY 200\]")[-1]


def mine(client, resource, answer):
    data = dict(scope="mine", site_id=1, resource=resource)
    if isinstance(client, Peer):
        question = client.call("GET_QUESTION", **data)
        assert client.call("SUBMIT_ANSWER", scope="mine", question_id=question["question_id"],
                           answer=answer)["correct"]
    else:
        reply = terminal_call(client, "GET_QUESTION", **data)
        question_id = re.search(r'"question_id":"([^"]+)"', reply)[1]
        reply = terminal_call(client, "SUBMIT_ANSWER", scope="mine", question_id=question_id, answer=answer)
        assert json.loads(reply[reply.index("{"):])["correct"] == 1, reply


class Clock:
    def __init__(self, path):
        self.path = path
        self.now = int(time.time())
        self.advance(0)

    def advance(self, seconds):
        self.now += seconds
        pending = self.path.with_suffix(".new")
        pending.write_text(str(self.now))
        pending.replace(self.path)


def pending_castle(peer, condition):
    deadline = time.monotonic() + 4
    while time.monotonic() < deadline:
        snapshot = peer.castle()
        if condition(snapshot):
            return snapshot
        time.sleep(.03)
    raise AssertionError(f"Castle did not reach the expected state: {snapshot}")


def click_radar(terminal, peer, blue_id, answer):
    terminal.send("radar")
    deadline = time.monotonic() + 5
    while time.monotonic() < deadline:
        info = subprocess.run(["xwininfo", "-name", "Castle Radar"], capture_output=True, text=True)
        if info.returncode == 0:
            break
        time.sleep(.05)
    assert info.returncode == 0, info.stderr
    window = int(re.search(r"Window id: (0x[\da-f]+)", info.stdout)[1], 16)

    def bind(lib, name, *args, result=ctypes.c_int):
        function = getattr(lib, name)
        function.argtypes = args
        function.restype = result
        return function

    x11 = ctypes.CDLL("libX11.so.6")
    xtest = ctypes.CDLL("libXtst.so.6")
    ptr, ul, uint, integer = ctypes.c_void_p, ctypes.c_ulong, ctypes.c_uint, ctypes.c_int
    display = bind(x11, "XOpenDisplay", ctypes.c_char_p, result=ptr)(None)
    assert display
    bind(x11, "XSetInputFocus", ptr, ul, integer, ul)(display, window, 2, 0)
    warp = bind(x11, "XWarpPointer", ptr, ul, ul, integer, integer, uint, uint, integer, integer)
    sync = bind(x11, "XSync", ptr, integer)
    button = bind(xtest, "XTestFakeButtonEvent", ptr, uint, integer, ul)
    keycode = bind(x11, "XKeysymToKeycode", ptr, ul, result=ctypes.c_ubyte)
    key = bind(xtest, "XTestFakeKeyEvent", ptr, uint, integer, ul)

    def click(x, y):
        warp(display, 0, window, 0, 0, 0, 0, x, y)
        sync(display, 0)
        time.sleep(.08)
        button(display, 1, 1, 0)
        sync(display, 0)
        time.sleep(.08)
        button(display, 1, 0, 0)
        sync(display, 0)
        time.sleep(.18)

    try:
        time.sleep(.3)
        click(850, 574)  # Open question.
        click(230, 415 + 27 * answer)
        click(850, 574)  # Submit answer.
        pending_castle(peer, lambda castle: castle["owner_team_id"] == blue_id)
        click(850, 574)  # Equip the selected fence.
        pending_castle(peer, lambda castle: castle["def_total"] == 200)
        click(850, 488)  # Stone wall.
        click(850, 574)  # Equip the stone wall outside the fence.
        pending_castle(peer, lambda castle: castle["def_total"] == 3200)
        escape = keycode(display, 0xff1b)
        key(display, escape, 1, 0)
        sync(display, 0)
        time.sleep(.08)
        key(display, escape, 0, 0)
        sync(display, 0)
    finally:
        bind(x11, "XCloseDisplay", ptr)(display)


def play_match(port, clock, with_window):
    bank = json.loads(Path("server/member4/castle_questions.json").read_text())["castles"]
    answers = {row["prompt"]: row["answer"] for row in bank}
    with ExitStack() as stack:
        blue = Terminal(port, live=True)
        stack.callback(blue.close)
        sock = stack.enter_context(socket.create_connection(("127.0.0.1", port), timeout=4))
        red = Peer(sock)
        stack.callback(red.reader.close)

        accounts = [{"username": name, "password": "test-password"} for name in ("blue_test", "red_test")]
        terminal_call(blue, "REGISTER", **accounts[0])
        assert '"token"' not in terminal_call(blue, "LOGIN", **accounts[0])
        red.call("REGISTER", **accounts[1])
        red.token = red.call("LOGIN", **accounts[1])["token"]
        lobby = terminal_call(blue, "CREATE_LOBBY", lobby_name="Live Combat")
        lobby_id = int(re.search(r'"lobby_id":(\d+)', lobby)[1])
        red.call("JOIN_LOBBY", lobby_id=lobby_id)
        team = terminal_call(blue, "CREATE_TEAM", team_name="Blue")
        blue_id = int(re.search(r'"team_id":(\d+)', team)[1])
        red_id = red.call("CREATE_TEAM", team_name="Red")["team_id"]
        terminal_call(blue, "TOGGLE_READY", ready=True)
        red.call("TOGGLE_READY", ready=True)
        trace("CASE", "Real two-team lobby starts and creates three neutral castles")
        terminal_call(blue, "START_GAME")
        blue.expect(r"Castles and team stock are up to date")
        started = red.wait_event("GAME_STARTED")
        assert clock.now == started["start_time"] and started["duration_sec"] == 14400
        assert all(castle["owner_team_id"] == -1 for castle in started["castles"])
        trace("OUT", f"GAME_STARTED {json.dumps(started)}")
        trace("PASS", "Authenticated lobby and timed match started")

        # Fund the shop only through normal mine questions and due ticker steps.
        trace("CASE", "Real mine ticks fund wall and weapon purchases")
        for resource, answer, ticks in (("wood", 2, 64), ("stone", 1, 100), ("iron", 0, 100)):
            mine(blue, resource, answer)
            mine(red, resource, answer)
            for _ in range(ticks):
                clock.advance(started["tick_sec"])
                tick = red.wait_event("RESOURCE_TICK")
                assert all(team["delta"][resource] > 0 for team in tick["teams"]), tick
            trace("OUT", f"{resource} ticks={ticks}; last tick teams={json.dumps(tick['teams'])}")

        for item in ("fence", "stone_wall"):
            trace("OUT", terminal_call(blue, "BUY_ITEM", item=item))
            blue.expect(r"Team stock:")
        for item in ("ballista", "catapult"):
            trace("OUT", f"BUY_ITEM {item} {json.dumps(red.call('BUY_ITEM', item=item))}")
        trace("PASS", "Mine and shop completed")

        trace("CASE", "Real contest, defended question, weak shot and sequential attacks")
        target = dict(scope="castle", castle_id=1)
        old_question = red.call("GET_QUESTION", **target)
        answer = answers[old_question["prompt"]]
        if with_window:
            click_radar(blue, red, blue_id, answer)
        else:
            blue.send("question 1")
            blue.expect(r"^D\. ")
            blue.send(f"answer 1 {chr(ord('A') + answer)}")
            blue.expect(r"Castle captured\.")
            for wall in ("fence", "stone_wall"):
                blue.send(f"castle_equip 1 {wall}")
                blue.expect(r"Wall equipped:")

        snapshot = pending_castle(red, lambda castle: castle["def_total"] == 3200)
        assert snapshot["owner_team_id"] == blue_id
        late = red.call("SUBMIT_ANSWER", 461, **target, question_id=old_question["question_id"], answer=answer)
        assert late["reason"] == "CASTLE_ALREADY_CAPTURED"
        trace("OUT", f"SUBMIT_ANSWER status=461 data={json.dumps(late)}")
        defended = red.call("GET_QUESTION", 462, **target)
        assert defended["reason"] == "CASTLE_DEFENDED"
        trace("OUT", f"GET_QUESTION status=462 data={json.dumps(defended)}")
        weak = red.call("ATTACK_CASTLE", 465, castle_id=1, item="ballista", expected_revision=snapshot["revision"])
        assert weak["attack"] == 1000 and weak["outer_layer_def"] == 3000
        ballista_stock = red.call("GET_RESOURCES")["my_stock"]["ballista"]
        assert ballista_stock == 1
        trace("OUT", f"ATTACK_CASTLE status=465 data={json.dumps(weak)} ballista_stock={ballista_stock}")
        for weapon, wall in (("catapult", "stone_wall"), ("ballista", "fence")):
            attack = red.call("ATTACK_CASTLE", castle_id=1, item=weapon, expected_revision=snapshot["revision"])
            assert attack["destroyed_layer"]["item"] == wall and attack["stock_remaining"] == 0
            trace("OUT", f"ATTACK_CASTLE status=200 data={json.dumps(attack)}")
            snapshot = attack["castle"]
        assert snapshot["question_open"] and snapshot["owner_team_id"] == blue_id
        question = red.call("GET_QUESTION", **target)
        captured = red.call("SUBMIT_ANSWER", **target, question_id=question["question_id"],
                            answer=answers[question["prompt"]])
        assert captured["captured"] and captured["castle"]["owner_team_id"] == red_id
        trace("OUT", f"SUBMIT_ANSWER status=200 data={json.dumps(captured)}")
        trace("PASS", "Each layer removed and castle recaptured")

        trace("CASE", "Gold follows the current owner and match ends with rankings")
        def gold():
            return {row["team_id"]: row["gold"] for row in red.call("GET_RESOURCES")["teams"]}

        before = gold()
        clock.advance(started["tick_sec"])
        red.wait_event("RESOURCE_TICK")
        after = gold()
        assert after[red_id] == before[red_id] + 5 and after[blue_id] == before[blue_id]
        trace("OUT", f"gold before={before}; gold after={after}")
        clock.advance(started["end_time"] - clock.now)
        results = red.wait_event("MATCH_RESULT")
        assert results["rankings"][0]["team_id"] == red_id, results
        blue.expect(r"\[EVENT MATCH_RESULT\]")
        trace("OUT", f"MATCH_RESULT {json.dumps(results)}")
        trace("PASS", "Gold and final ranking verified")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--window", action="store_true", help="drive the Raylib window on the current X11 display")
    options = parser.parse_args()
    # Keep SQLite and atomic clock updates on the Linux filesystem under WSL.
    with tempfile.TemporaryDirectory(prefix="member4-live-game-") as tmp, listener() as port_reservation:
        work = Path(tmp).resolve()
        bank = work / "server" / "member4"
        bank.mkdir(parents=True)
        shutil.copyfile("server/member4/castle_questions.json", bank / "castle_questions.json")
        shutil.copyfile("questions.json", work / "questions.json")
        shim = work / "live_clock.so"
        compiler = shlex.split(os.environ.get("CC", "cc"))
        subprocess.run([*compiler, "-shared", "-fPIC", "-Wall", "-Wextra", "-Werror",
                        "-o", shim, "tests/member4/live_clock.c"], check=True)
        clock = Clock(work / "clock")
        port = port_reservation.getsockname()[1]
        port_reservation.close()
        env = dict(os.environ, LD_PRELOAD=str(shim), MEMBER4_TEST_CLOCK=str(clock.path))
        with (work / "server-output.log").open("w+") as log:
            server = subprocess.Popen([BIN.resolve() / "server_member4", str(port)], cwd=work, env=env,
                                      stdout=log, stderr=subprocess.STDOUT)
            try:
                deadline = time.monotonic() + 5
                while time.monotonic() < deadline and server.poll() is None:
                    try:
                        with socket.create_connection(("127.0.0.1", port), timeout=.2):
                            break
                    except OSError:
                        time.sleep(.05)
                play_match(port, clock, options.window)
            except Exception:
                log.seek(0)
                tail = log.read().splitlines()[-16:]
                if tail:
                    print("\n".join(tail))
                if server.poll() is not None:
                    print(f"Game server exited with status {server.returncode}")
                raise
            finally:
                server.terminate()
                server.wait(timeout=5)
    print("TV4 live game passed: login, lobby, mines, shop, combat, gold and final ranking."
          + (" Raylib captures and equips through the real server." if options.window else ""))


if __name__ == "__main__":
    main()
