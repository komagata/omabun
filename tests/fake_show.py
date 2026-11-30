#!/usr/bin/env python3
import json, pathlib, sys, time
root = pathlib.Path(__file__).parent
with (root / "calls").open("a") as log:
    log.write(json.dumps(sys.argv[1:]) + "\n")
if sys.argv[1:] == ["ls", "--all", "--json"]:
    board = root / "board"
    print(board.read_text() if board.exists() else "[]")
    sys.exit()
if len(sys.argv) != 4 or sys.argv[1] != "show" or sys.argv[3] != "--json":
    sys.exit(9)
mode = (root / "mode").read_text()
if mode == "slow":
    time.sleep(2)
if mode == "timeout":
    time.sleep(30)
if mode == "error":
    print("not found", file=sys.stderr)
    sys.exit(1)
if mode == "crash":
    import os, signal
    os.kill(os.getpid(), signal.SIGKILL)
if mode == "oversize":
    print("x" * (4 * 1024 * 1024 + 1))
else:
    print((root / "task").read_text())
