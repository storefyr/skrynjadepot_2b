#!/usr/bin/env python3
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "værktøjer" / "resaner_acp_enhedsoptagelse.py"


def request(id_, method, params):
    return {"jsonrpc": "2.0", "id": id_, "method": method, "params": params}


def response(id_, result):
    return {"jsonrpc": "2.0", "id": id_, "result": result}


def update(session_update, **values):
    body = {"sessionUpdate": session_update}
    body.update(values)
    return {"jsonrpc": "2.0", "method": "session/update",
            "params": {"sessionId": "rå-session", "update": body}}


def make_fixture():
    tool_id = "effect-hemmelig"
    chunks = [
        [request(1, "initialize", {"clientInfo": {"name": "privat-klient"}})],
        [response(1, {"protocolVersion": 1, "agentInfo": {"name": "privat-agent", "version": "3.0.2"}})],
        [request(2, "session/new", {"cwd": "/privat", "sessionId": "rå-session"})],
        [response(2, {"sessionId": "rå-session"})],
        [request(3, "session/set_config_option", {"configId": "mode", "value": "ask"})],
        [response(3, {"configOptions": []})],
        [request(4, "session/prompt", {"prompt": [{"type": "text", "text": "privat prompt"}]})],
        [
            request(10001, "session/request_permission", {"toolCall": {"toolCallId": tool_id}, "options": []}),
            response(10001, {"outcome": {"outcome": "selected", "optionId": "allow_once"}}),
        ],
        [request(10002, "fs/write_text_file", {
            "sessionId": "rå-session",
            "path": "/privat/fil",
            "filePath": "/privat/fil",
            "file_path": "/privat/fil",
            "content": "privat filindhold",
            "previousContent": "privat tidligere indhold",
            "rawInput": "privat råinput",
        })],
        [
            update("available_commands_update", availableCommands=[{"input": {"hint": "privat hint"}}]),
            update("tool_call_update", toolCallId=tool_id,
                   rawOutput={"stdout": "selvtest\n", "stderr": "privat fejl"}),
            update("agent_message_chunk", messageId="assistant-hemmelig-1",
                   content={"type": "text", "text": "hemmelig tekst"}),
            update("agent_message_chunk", messageId="assistant-hemmelig-1",
                   content={"type": "text", "text": "hemmelig tekst"}),
            update("agent_message_chunk", messageId="assistant-hemmelig-2",
                   content={"type": "text", "text": "hemmelig tekst"}),
            update("session_info_update", updatedAt="2026-12-20T15:08:03+00:00"),
            {"jsonrpc": "2.0", "id": 99,
             "error": {"code": -32603, "message": "privat fejl", "data": {"details": "privat detalje"}}},
        ],
        [response(4, {"stopReason": "end_turn"})],
    ]
    return {
        "oprindelse": "enhed",
        "maskinel": "Jolla Phone 2026",
        "cpu_arkitektur": "arm64",
        "agent_version": "3.0.2",
        "beskrivelse": "Syntetisk resaneringsprøve",
        "klientforespørgsler": [
            {"id": 1, "metode": "initialize"},
            {"id": 2, "metode": "session/new"},
            {"id": 3, "metode": "session/set_config_option"},
            {"id": 4, "metode": "session/prompt"},
        ],
        "forventede_signaler": {
            "initializeResponded": 1,
            "sessionEstablished": 1,
            "configOptionResponded": 1,
            "permissionRequestReceived": 1,
            "agentMessageChunk": 3,
            "promptResponded": 1,
            "roundEnded": 1,
        },
        "chunks": chunks,
    }


def make_edit_fixture():
    tool_id = "effect-hemmelig-edit"
    session_id = "rå-session"
    chunks = [
        [request(1, "initialize", {"clientInfo": {"name": "privat-klient"}})],
        [response(1, {"protocolVersion": 1, "agentInfo": {"name": "privat-agent", "version": "3.2.9"}})],
        [request(2, "session/new", {"cwd": "/privat"})],
        [response(2, {"sessionId": session_id})],
        [request(3, "session/set_config_option", {"configId": "mode", "value": "ask"})],
        [response(3, {"configOptions": []})],
        [request(4, "session/set_config_option", {"configId": "model", "value": "mistral-5-0-flash"})],
        [response(4, {"configOptions": []})],
        [request(5, "session/prompt", {"sessionId": session_id, "prompt": [
            {"type": "text", "text": "privat prompt"},
            {"type": "image", "mimeType": "image/png", "data": "aGVsbG8="},
        ]})],
        [update("tool_call", toolCallId=tool_id, kind="edit", status="in_progress",
                name="[SANERET]", rawInput={
                    "filePath": "/privat/fil",
                    "oldString": "UDGANGSPUNKT",
                    "newString": "funktion 24 OK",
                    "replaceAll": False,
                }, _meta={"tool_name": "edit"})],
        [
            request(10001, "session/request_permission", {
                "sessionId": session_id,
                "toolCall": {"toolCallId": tool_id},
                "options": [{"optionId": "allow_once", "kind": "allow_once"}],
            }),
            response(10001, {"outcome": {"outcome": "selected", "optionId": "allow_once"}}),
        ],
        [update("tool_call_update", toolCallId=tool_id, kind="edit", status="completed")],
        [update("agent_message_chunk", messageId="assistant-hemmelig-edit",
                content={"type": "text", "text": "hemmelig respons"})],
        [response(5, {"stopReason": "end_turn"})],
    ]
    return {
        "oprindelse": "enhed",
        "maskinel": "Jolla Phone 2026",
        "cpu_arkitektur": "arm64",
        "agent_version": "3.2.9",
        "beskrivelse": "Syntetisk edit-resaneringsprøve",
        "klientforespørgsler": [
            {"id": 1, "metode": "initialize"},
            {"id": 2, "metode": "session/new"},
            {"id": 3, "metode": "session/set_config_option"},
            {"id": 4, "metode": "session/set_config_option"},
            {"id": 5, "metode": "session/prompt"},
        ],
        "forventede_signaler": {
            "initializeResponded": 1,
            "sessionEstablished": 1,
            "configOptionResponded": 2,
            "permissionRequestReceived": 1,
            "agentMessageChunk": 1,
            "promptResponded": 1,
            "roundEnded": 1,
        },
        "chunks": chunks,
    }


def write_json(path, value):
    path.write_text(json.dumps(value, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")


def run(script, *args, cwd):
    return subprocess.run(["python3", str(script), *map(str, args)], cwd=cwd, text=True,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE)


def collect(values, key):
    found = []
    if isinstance(values, dict):
        for current_key, item in values.items():
            if current_key == key:
                found.append(item)
            found.extend(collect(item, key))
    elif isinstance(values, list):
        for item in values:
            found.extend(collect(item, key))
    return found


def afprøv_kompakt_status(script, parent, isolated):
    source = parent / "edit-input.json"
    fixture = make_edit_fixture()
    write_json(source, fixture)
    output = parent / "edit-output.json"
    result = run(script, "--indfil", source, "--udfil", output, "--kompakt-status", cwd=isolated)
    if result.returncode != 0:
        raise AssertionError("kompakt status fejlede\n" + result.stdout + "\n" + result.stderr)
    summary = json.loads(result.stdout.splitlines()[-1])
    for key in ("oprindelse", "maskinel", "cpu_arkitektur", "agent_version"):
        if summary.get(key) != fixture.get(key):
            raise AssertionError("kompakt metadata afviger: " + key)
    if summary.get("signaler") != fixture["forventede_signaler"]:
        raise AssertionError("kompakte signaler afviger")
    if summary.get("beskeder") != sum(len(chunk) for chunk in fixture["chunks"]):
        raise AssertionError("kompakt beskedantal afviger")
    if summary.get("kilde_sha256") != hashlib.sha256(source.read_bytes()).hexdigest():
        raise AssertionError("kompakt kildehash afviger")
    if summary.get("resaneret_sha256") != hashlib.sha256(output.read_bytes()).hexdigest():
        raise AssertionError("kompakt outputhash afviger")
    if summary.get("kildehash_match") is not True:
        raise AssertionError("kompakt kildehashrelation mangler")
    if summary.get("automatisk_restdata_kontrol") != "bestået":
        raise AssertionError("kompakt restdata_status mangler")
    if summary.get("manuel_kontrol_krævet") is not True:
        raise AssertionError("manuel grænse mangler i kompakt status")
    protocol = summary.get("protokol", {})
    expected = {
        "permission_requests": 1,
        "allow_once_svar": 1,
        "initial_edit": 1,
        "completed_edit": 1,
        "end_turn": 1,
        "sanerede_billedblokke": 1,
        "fs_read_text_file": 0,
        "fs_write_text_file": 0,
    }
    for key, value in expected.items():
        if protocol.get(key) != value:
            raise AssertionError("kompakt protokolværdi afviger: " + key)
    for key in ("edit_permission_korreleret", "session_korreleret", "edit_input_saneret"):
        if protocol.get(key) is not True:
            raise AssertionError("kompakt relation mangler: " + key)
    if protocol.get("edit_raw_input_noegler") != ["filePath", "newString", "oldString", "replaceAll"]:
        raise AssertionError("kompakte edit-nøgler afviger")
    if protocol.get("edit_raw_input_noegler_forventet") is not True:
        raise AssertionError("kompakt edit-nøglekontrol mangler")
    for value in ("rå-session", "effect-hemmelig-edit", "/privat", "funktion 24 OK",
                  "UDGANGSPUNKT", "hemmelig respons", "aGVsbG8="):
        if value in result.stdout:
            raise AssertionError("kompakt status lækker restdata")

    fixture["agent_version"] = "3.2.9-privat"
    collect(fixture, "rawInput")[0]["privat-ekstra-noegle"] = "privat værdi"
    source = parent / "edit-input-afvigende.json"
    output = parent / "edit-output-afvigende.json"
    write_json(source, fixture)
    result = run(script, "--indfil", source, "--udfil", output, "--kompakt-status", cwd=isolated)
    if result.returncode != 0:
        raise AssertionError("afvigende kompakt status fejlede\n" + result.stdout + "\n" + result.stderr)
    summary = json.loads(result.stdout.splitlines()[-1])
    protocol = summary.get("protokol", {})
    if summary.get("agent_version") != "[SANERET]":
        raise AssertionError("kompakt agentversion er ikke allowlistet")
    if protocol.get("edit_raw_input_noegler") != ["[AFVIGENDE]"]:
        raise AssertionError("afvigende edit-nøgler er ikke skjult")
    if protocol.get("edit_raw_input_noegler_forventet") is not False:
        raise AssertionError("afvigende edit-nøgler er ikke markeret")
    for value in ("3.2.9-privat", "privat-ekstra-noegle", "privat værdi"):
        if value in result.stdout:
            raise AssertionError("kompakt status lækker afvigende metadata eller nøgler")


def afprøv_hemmelighedsfilter(script, parent, isolated):
    fixture = make_fixture()
    hemmeligheder = [
        "ghp_" + "A" * 32,
        "gho_" + "B" * 32,
        "github_pat_" + "11ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789abcdefghij",
        "xox" + "b-123456789012-abcdefghijklmnop",
        "sk-" + "proj-abcdefghijklmnopqrstuvwxyz012345",
        "Bearer abcdefghijklmnopqrstuvwxyz123456",
        "eyJhbGciOiJIUzI1NiJ9.eyJzdWIiOiIxMjM0In0.dummysignature",
        "MISTRAL_API_KEY=hemmelig-testvaerdi",
        "GH_TOKEN: hemmelig-gh-token",
    ]
    privat_nøgle = ("-----BEGIN " + "PRIVATE KEY-----\n"
                    "secret-key-material\n"
                    "-----END " + "PRIVATE KEY-----")
    fixture["chunks"].append([{
        "jsonrpc": "2.0",
        "method": "session/update",
        "params": {"note": " ".join(hemmeligheder) + "\n" + privat_nøgle},
    }])
    source = parent / "alle-hemmeligheder-input.json"
    output = parent / "alle-hemmeligheder-output.json"
    write_json(source, fixture)
    result = run(script, "--indfil", source, "--udfil", output, cwd=isolated)
    if result.returncode != 0:
        raise AssertionError("fælles hemmelighedsfilter fejlede\n" + result.stdout + "\n" + result.stderr)
    raw = output.read_text(encoding="utf-8")
    for value in hemmeligheder + [privat_nøgle, "secret-key-material", "hemmelig-testvaerdi", "hemmelig-gh-token"]:
        if value in raw:
            raise AssertionError("offline-filteret efterlader hemmelighed: " + value)
    if "[FILTRERET" not in raw:
        raise AssertionError("offline-filteret markerer ikke filtrerede værdier")


def main():
    if not SCRIPT.is_file():
        raise AssertionError("offline resaneringsscript mangler")
    with tempfile.TemporaryDirectory(prefix="skrynja-resanering-") as temporary:
        parent = Path(temporary)
        isolated = parent / "isoleret"
        isolated.mkdir()
        script = isolated / SCRIPT.name
        shutil.copyfile(SCRIPT, script)
        source = parent / "input.json"
        fixture = make_fixture()
        write_json(source, fixture)
        source_bytes = source.read_bytes()
        output = parent / "output.json"
        result = run(script, "--indfil", source, "--udfil", output, cwd=isolated)
        if result.returncode != 0:
            raise AssertionError("resanering fejlede\n" + result.stdout + "\n" + result.stderr)
        if len(result.stdout.splitlines()) != 2:
            raise AssertionError("standardoutput ændres uden kompakt flag")
        if not output.is_file() or output.stat().st_mode & 0o777 != 0o600:
            raise AssertionError("udfil mangler eller har forkert tilstand")
        raw = output.read_text(encoding="utf-8")
        sensitive = [
            "privat-klient", "privat-agent", "rå-session", "/privat", "privat prompt",
            "assistant-hemmelig-1", "assistant-hemmelig-2", "effect-hemmelig",
            "privat hint", "selvtest\n", "privat fejl", "privat detalje", "hemmelig tekst",
            "2026-12-20T15:08:03+00:00", "/privat/fil", "privat filindhold",
            "privat tidligere indhold", "privat råinput",
        ]
        for value in sensitive:
            if value and value in raw:
                raise AssertionError("usanerede restdata findes i output")
        sanitized = json.loads(raw)
        for key in ("oprindelse", "maskinel", "cpu_arkitektur", "agent_version", "forventede_signaler", "klientforespørgsler"):
            if sanitized.get(key) != fixture.get(key):
                raise AssertionError("protokolmetadata ændret: " + key)
        message_ids = collect(sanitized["chunks"], "messageId")
        if len(message_ids) != 3 or message_ids[0] != message_ids[1] or message_ids[0] == message_ids[2]:
            raise AssertionError("beskeds-ID'er er ikke deterministisk sanerede")
        if any(not value.startswith("saneret-besked-") for value in message_ids):
            raise AssertionError("ukendt format for besked-ID")
        tool_ids = collect(sanitized["chunks"], "toolCallId")
        if not tool_ids or any(value != "saneret-toolskald-1" for value in tool_ids):
            raise AssertionError("toolkalds-ID'er bevarer ikke relationen")
        for key in ("stdout", "stderr", "hint", "details", "updatedAt", "path", "filePath",
                    "file_path", "content", "previousContent", "rawInput"):
            values = [value for value in collect(sanitized["chunks"], key) if isinstance(value, str)]
            if not values or any(value != "[SANERET]" for value in values):
                raise AssertionError("resttekst er ikke saneret: " + key)
        metadata = sanitized.get("offline_resanering", {})
        if metadata.get("kilde_fixture_sha256") != hashlib.sha256(source_bytes).hexdigest():
            raise AssertionError("kildehash mangler eller er forkert")
        first_output = output.read_bytes()
        collision = run(script, "--indfil", source, "--udfil", output, cwd=isolated)
        if collision.returncode == 0 or output.read_bytes() != first_output:
            raise AssertionError("eksisterende udfil blev overskrevet uden godkendelse")
        overwritten = run(script, "--indfil", source, "--udfil", output, "--overskriv", cwd=isolated)
        if overwritten.returncode != 0 or output.read_bytes() != first_output:
            raise AssertionError("overskrivning er ikke deterministisk\n" + overwritten.stderr)
        same = run(script, "--indfil", source, "--udfil", source, "--overskriv", cwd=isolated)
        if same.returncode == 0 or source.read_bytes() != source_bytes:
            raise AssertionError("indfil og udfil må ikke være samme fil")
        bad_origin = make_fixture()
        bad_origin["oprindelse"] = "sandkasse"
        bad_origin["maskinel"] = "ikke en enhedsoptagelse"
        bad_origin_path = parent / "sandkasse.json"
        write_json(bad_origin_path, bad_origin)
        rejected_output = parent / "afvist-sandkasse.json"
        rejected = run(script, "--indfil", bad_origin_path, "--udfil", rejected_output, cwd=isolated)
        if rejected.returncode == 0 or rejected_output.exists():
            raise AssertionError("sandkassedata blev omdøbt til enhedsdata")
        bad_signals = make_fixture()
        bad_signals["forventede_signaler"]["roundEnded"] = 99
        bad_signals_path = parent / "signaler.json"
        write_json(bad_signals_path, bad_signals)
        rejected_signals_output = parent / "afvist-signaler.json"
        rejected_signals = run(script, "--indfil", bad_signals_path, "--udfil", rejected_signals_output, cwd=isolated)
        if rejected_signals.returncode == 0 or rejected_signals_output.exists():
            raise AssertionError("signalmanipulation blev ikke afvist")
        secret = make_fixture()
        secret["beskrivelse"] = "ghp_" + "A" * 32
        secret_path = parent / "hemmelighed.json"
        write_json(secret_path, secret)
        secret_output = parent / "afvist-hemmelighed.json"
        rejected_secret = run(script, "--indfil", secret_path, "--udfil", secret_output, cwd=isolated)
        if rejected_secret.returncode == 0 or secret_output.exists():
            raise AssertionError("hemmelighedslignende indhold blev ikke afvist")
        afprøv_hemmelighedsfilter(script, parent, isolated)
        afprøv_kompakt_status(script, parent, isolated)
    print("ACP_RESANERINGSPRØVE_OK")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
