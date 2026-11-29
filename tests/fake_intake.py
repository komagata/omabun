#!/usr/bin/env python3
import json, sys, pathlib, time
root = pathlib.Path(__file__).parent
if sys.argv[1:] == ["ls", "--all", "--json"]:
    with (root / "calls").open("a") as f: f.write('"ls"\n')
    print("[]")
    sys.exit()
for line in sys.stdin:
    req = json.loads(line)
    if "id" not in req: continue
    mode = (root / "mode").read_text()
    if mode == "timeout": time.sleep(30)
    if mode == "crash": sys.exit(3)
    if mode == "malformed": print("junk", flush=True); continue
    result = {}
    if req["method"] == "initialize":
        result = {"protocolVersion":"2025-11-25", "capabilities":{"tools":{}}, "serverInfo":{"name":"fake","version":"1"}}
    else:
        name, args = req["params"]["name"], req["params"]["arguments"]
        with (root / "calls").open("a") as f: f.write(json.dumps({"name":name,"arguments":args},ensure_ascii=False)+"\n")
        if mode == "rpc":
            print(json.dumps({"jsonrpc":"2.0","id":req["id"],"error":{"code":-1,"message":"RPC failure"}}),flush=True); continue
        if name == "show_task":
            text = (root / "task").read_text()
        else: text = "recorded"
        result = {"content":[{"type":"text","text":text}]}
        if mode == "error" or (mode == "stale" and name == "record_answer"):
            result = {"isError":True,"content":[{"type":"text","text":"question_token is stale; reload and review"}]}
    if mode == "bad-result": result = {}
    if mode == "bad-flag": result["isError"] = "true"
    if mode == "bad-choices" and req["method"] == "tools/call" and name == "show_task":
        task = json.loads(result["content"][0]["text"])
        task["choices"] = [42]
        result["content"][0]["text"] = json.dumps(task)
    print(json.dumps({"jsonrpc":"2.0","id":req["id"],"result":result}),flush=True)
