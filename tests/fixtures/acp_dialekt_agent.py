#!/usr/bin/env python3
import json
import sys


def send(message):
    sys.stdout.write(json.dumps(message, separators=(",", ":"), ensure_ascii=False) + "\n")
    sys.stdout.flush()


def response(identifier, result):
    send({"jsonrpc": "2.0", "id": identifier, "result": result})


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "--version":
        print("vibe-acp lokal-prøve")
        return 0
    session_id = "syntetisk-session"
    for line in sys.stdin:
        message = json.loads(line)
        method = message.get("method")
        identifier = message.get("id")
        params = message.get("params", {})
        if method == "initialize":
            response(identifier, {"protocolVersion": 1, "agentCapabilities": {}, "agentInfo": {"name": "lokal-prøve", "version": "lokal-prøve"}})
        elif method in ("session/new", "session/load"):
            response(identifier, {"sessionId": session_id, "configOptions": []})
        elif method == "session/set_config_option":
            response(identifier, {"configOptions": [{"id": params.get("configId"), "currentValue": params.get("value"), "type": "select", "options": []}]})
        elif method == "session/prompt":
            send({"jsonrpc": "2.0", "method": "session/update", "params": {"sessionId": session_id, "update": {"sessionUpdate": "agent_message_chunk", "content": {"type": "text", "text": "[SYNTETISK]"}}}})
            send({"jsonrpc": "2.0", "method": "session/update", "params": {"sessionId": session_id, "update": {"sessionUpdate": "turn_end"}}})
            response(identifier, {"stopReason": "end_turn"})
        elif "id" in message:
            send({"jsonrpc": "2.0", "id": identifier, "error": {"code": -32601, "message": "ukendt metode"}})
    return 0


if __name__ == "__main__":
    sys.exit(main())
