#!/usr/bin/env python3
# A kanabun for the reply tests: ls, show ID --json, and answer/note ID -- TEXT.
import json, os, pathlib, signal, sys, time
root = pathlib.Path(__file__).parent
args = sys.argv[1:]
def log(entry):
    with (root / "calls").open("a") as f:
        f.write(json.dumps(entry, ensure_ascii=False, separators=(",", ":")) + "\n")
if args == ["ls", "--all", "--json"]:
    log("ls")
    print("[]")
    sys.exit()
mode = (root / "mode").read_text()
log({"name": args[0], "arguments": args[1:]})
if mode == "timeout": time.sleep(30)
if mode == "crash": os.kill(os.getpid(), signal.SIGKILL)
if mode == "error":
    print("kanabun: no such task", file=sys.stderr)
    sys.exit(1)
if args[0] == "show" and len(args) == 3 and args[2] == "--json":
    if mode == "malformed":
        print("junk")
        sys.exit()
    task = json.loads((root / "task").read_text())
    if mode == "bad-choices": task["choices"] = [42]
    print(json.dumps(task))
elif args[0] in ("answer", "note") and len(args) == 4 and args[2] == "--":
    if mode == "stale":
        print("kanabun: task is not waiting for a human: there is nothing to answer", file=sys.stderr)
        sys.exit(1)
    print("recorded")
else:
    sys.exit(9)
