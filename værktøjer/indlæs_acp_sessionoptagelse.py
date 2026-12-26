#!/usr/bin/env python3
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import re
import sys

KLIENT_METODER = {
    "initialize",
    "session/new",
    "session/load",
    "session/set_config_option",
    "session/prompt",
}
SIGNALER = [
    "initializeResponded",
    "sessionEstablished",
    "configOptionResponded",
    "permissionRequestReceived",
    "agentMessageChunk",
    "promptResponded",
    "roundEnded",
]
TEKSTNØGLER = {
    "text", "title", "description", "cwd", "uri", "url", "data", "diff",
    "output", "command", "args", "prompt", "sessionid", "name", "path",
    "file", "filename", "filepath", "source", "message", "reason", "hint",
    "details", "stdout", "stderr", "updatedat", "content", "previouscontent",
    "newtext", "oldtext", "filetext", "newstring", "oldstring", "rawinput", "rawoutput",
}
ID_NØGLER = {"messageId", "toolCallId"}
HEMMELIG_NØGLE = re.compile(
    r"api[_-]?key|token|authorization|cookie|secret|password|passwd|credential", re.I
)
HEMMELIG_VÆRDI = [
    re.compile(r"ghp_[A-Za-z0-9]{20,}"),
    re.compile(r"gho_[A-Za-z0-9]{20,}"),
    re.compile(r"sk-[A-Za-z0-9]{20,}"),
    re.compile(r"Bearer\s+[A-Za-z0-9._-]+", re.I),
    re.compile(r"eyJ[A-Za-z0-9_-]{8,}\.[A-Za-z0-9_-]{8,}\.[A-Za-z0-9_-]{8,}"),
]


def er_acp_besked(værdi):
    if not isinstance(værdi, dict) or værdi.get("jsonrpc") != "2.0":
        return False
    if isinstance(værdi.get("method"), str):
        return True
    return "id" in værdi and ("result" in værdi or "error" in værdi)


def find_beskeder(værdi):
    if er_acp_besked(værdi):
        return [værdi]
    fundet = []
    if isinstance(værdi, list):
        for item in værdi:
            fundet.extend(find_beskeder(item))
    elif isinstance(værdi, dict):
        for nøgle, item in værdi.items():
            if nøgle != "_meta":
                fundet.extend(find_beskeder(item))
    elif isinstance(værdi, str) and "jsonrpc" in værdi:
        for linje in værdi.splitlines():
            try:
                fundet.extend(find_beskeder(json.loads(linje)))
            except (ValueError, TypeError):
                continue
    return fundet


def id_nøgle(værdi):
    return json.dumps(værdi, ensure_ascii=False, sort_keys=True)


def infer_metode(besked):
    result = besked.get("result")
    if not isinstance(result, dict):
        return None
    if "stopReason" in result:
        return "session/prompt"
    if "protocolVersion" in result or "agentCapabilities" in result:
        return "initialize"
    if "configOptions" in result and "sessionId" not in result:
        return "session/set_config_option"
    if "sessionId" in result:
        return "session/new"
    return None


def saner_streng(værdi):
    for mønster in HEMMELIG_VÆRDI:
        værdi = mønster.sub("[FILTRERET]", værdi)
    return værdi


def normaliser_nøgle(nøgle):
    return (nøgle or "").lower().replace("_", "").replace("-", "")


def saner_id(nøgle, værdi, ider, tællere):
    relation = (nøgle, værdi)
    if relation not in ider:
        tællere[nøgle] += 1
        præfiks = "saneret-besked-" if nøgle == "messageId" else "saneret-toolskald-"
        ider[relation] = præfiks + str(tællere[nøgle])
    return ider[relation]


def saner(værdi, nøgle=None, ider=None, tællere=None):
    if ider is None:
        ider = {}
    if tællere is None:
        tællere = {nøgle: 0 for nøgle in ID_NØGLER}
    if isinstance(værdi, dict):
        resultat = {}
        for undernøgle, item in værdi.items():
            if undernøgle == "_meta":
                continue
            if HEMMELIG_NØGLE.search(undernøgle):
                resultat[undernøgle] = "[FILTRERET]"
            else:
                resultat[undernøgle] = saner(item, undernøgle, ider, tællere)
        return resultat
    if isinstance(værdi, list):
        return [saner(item, nøgle, ider, tællere) for item in værdi]
    if isinstance(værdi, str):
        if nøgle == "sessionId":
            return "saneret-session"
        if nøgle in ID_NØGLER:
            return saner_id(nøgle, værdi, ider, tællere)
        if normaliser_nøgle(nøgle) in TEKSTNØGLER:
            return "[SANERET]"
        return saner_streng(værdi)
    return værdi


def saner_besked(besked, ider=None, tællere=None):
    renset = saner(besked, ider=ider, tællere=tællere)
    return {nøgle: renset[nøgle] for nøgle in ("jsonrpc", "id", "method", "params", "result", "error")
            if nøgle in renset}


def normaliser(chunks):
    anmodningsmetoder = {}
    for chunk in chunks:
        for besked in chunk:
            metode = besked.get("method")
            if metode and "id" in besked:
                anmodningsmetoder[id_nøgle(besked["id"])] = metode

    klient_ider = {}
    klient_metoder = {}
    agent_ider = {}
    forespørgsler = []

    def klient_id(original, metode):
        nøgle = id_nøgle(original)
        if nøgle not in klient_ider:
            klient_ider[nøgle] = len(klient_ider) + 1
            klient_metoder[nøgle] = metode
            forespørgsler.append({"id": klient_ider[nøgle], "metode": metode})
        return klient_ider[nøgle]

    normalized = []
    for chunk in chunks:
        ny_chunk = []
        for besked in chunk:
            kopi = dict(besked)
            metode = kopi.get("method")
            if "id" not in kopi:
                ny_chunk.append(kopi)
                continue
            nøgle = id_nøgle(kopi["id"])
            if metode in KLIENT_METODER:
                kopi["id"] = klient_id(kopi["id"], metode)
            elif metode:
                if nøgle not in agent_ider:
                    agent_ider[nøgle] = 10001 + len(agent_ider)
                kopi["id"] = agent_ider[nøgle]
            else:
                metode = anmodningsmetoder.get(nøgle) or infer_metode(kopi)
                if metode not in KLIENT_METODER:
                    raise ValueError("svar-id kan ikke knyttes til en kendt klientmetode")
                kopi["id"] = klient_id(kopi["id"], metode)
            ny_chunk.append(kopi)
        normalized.append(ny_chunk)
    return normalized, forespørgsler


def forventede_signaler(chunks, forespørgsler):
    metoder = {str(item["id"]): item["metode"] for item in forespørgsler}
    tæller = {signal: 0 for signal in SIGNALER}
    for chunk in chunks:
        for besked in chunk:
            metode = besked.get("method")
            if not metode and "id" in besked:
                metode = metoder.get(str(besked["id"]))
            if "error" in besked:
                continue
            if metode == "initialize" and "result" in besked:
                tæller["initializeResponded"] += 1
            elif metode in ("session/new", "session/load") and "result" in besked:
                tæller["sessionEstablished"] += 1
            elif metode == "session/set_config_option" and "result" in besked:
                tæller["configOptionResponded"] += 1
            elif metode == "session/prompt" and "result" in besked:
                tæller["promptResponded"] += 1
                if besked["result"].get("stopReason") == "end_turn":
                    tæller["roundEnded"] += 1
            elif metode == "session/request_permission":
                tæller["permissionRequestReceived"] += 1
            elif metode == "end_turn":
                tæller["roundEnded"] += 1
            elif metode == "session/update":
                update = besked.get("params", {}).get("update", {})
                art = update.get("sessionUpdate")
                if art == "agent_message_chunk":
                    tæller["agentMessageChunk"] += 1
                elif art == "turn_end":
                    tæller["roundEnded"] += 1
    return tæller


def læs_chunk(sti):
    raw = sti.read_bytes()
    if sti.suffix == ".gz":
        raw = gzip.decompress(raw)
    return json.loads(raw.decode("utf-8")), hashlib.sha256(sti.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description="Saner og normaliser ACP-beskeder fra sessions-chunks.")
    parser.add_argument("--chunks-mappe", required=True)
    parser.add_argument("--udfil", required=True)
    parser.add_argument("--oprindelse", required=True, choices=("enhed", "sandkasse", "syntetisk"))
    parser.add_argument("--agent-version", default="ukendt")
    parser.add_argument("--maskinel")
    parser.add_argument("--overskriv", action="store_true")
    args = parser.parse_args()
    chunks_mappe = Path(args.chunks_mappe)
    udfil = Path(args.udfil)
    if not chunks_mappe.is_dir():
        print("Import fejlede: chunks-mappen findes ikke", file=sys.stderr)
        return 2
    if udfil.exists() and not args.overskriv:
        print("Import fejlede: udfilen findes allerede; brug --overskriv udtrykkeligt", file=sys.stderr)
        return 2
    stier = sorted(sti for sti in chunks_mappe.iterdir()
                   if sti.is_file() and not sti.is_symlink()
                   and (sti.name.endswith(".json") or sti.name.endswith(".json.gz")))
    chunks = []
    hashes = []
    try:
        for sti in stier:
            indhold, digest = læs_chunk(sti)
            beskeder = find_beskeder(indhold)
            if beskeder:
                chunks.append(beskeder)
                hashes.append(digest)
        if not chunks:
            raise ValueError("ingen ACP-beskeder blev fundet")
        normalized, forespørgsler = normaliser(chunks)
        saneringsider = {}
        saneringsteller = {nøgle: 0 for nøgle in ID_NØGLER}
        normalized = [[saner_besked(besked, saneringsider, saneringsteller) for besked in chunk]
                      for chunk in normalized]
        fixture = {
            "oprindelse": args.oprindelse,
            "maskinel": args.maskinel or ("Jolla Phone 2026" if args.oprindelse == "enhed" else "ikke en enhedsoptagelse"),
            "agent_version": args.agent_version,
            "beskrivelse": "Sanerede ACP-beskeder importeret fra chunks; samtaletekster og stier er fjernet.",
            "kilde_chunk_antal": len(chunks),
            "kilde_chunk_sha256": hashes,
            "sanering": ["samtaletekster", "stier", "sessionsidentifikatorer", "hemmelighedslignende værdier", "_meta"],
            "klientforespørgsler": forespørgsler,
            "forventede_signaler": forventede_signaler(normalized, forespørgsler),
            "chunks": normalized,
        }
        udfil.parent.mkdir(parents=True, exist_ok=True)
        udfil.write_text(json.dumps(fixture, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    except (OSError, ValueError, TypeError, gzip.BadGzipFile) as error:
        print("Import fejlede: " + str(error), file=sys.stderr)
        return 1
    print("ACP_IMPORT_OK chunks=%d beskeder=%d" % (len(chunks), sum(len(chunk) for chunk in chunks)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
