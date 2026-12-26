#!/usr/bin/env python3
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import sys
import tempfile

SIGNALER = (
    "initializeResponded",
    "sessionEstablished",
    "configOptionResponded",
    "permissionRequestReceived",
    "agentMessageChunk",
    "promptResponded",
    "roundEnded",
)
KRÆVEDE_SIGNALER = (
    "sessionEstablished",
    "permissionRequestReceived",
    "promptResponded",
    "roundEnded",
)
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
HEMMELIGE_MØNSTRE = (
    re.compile(r"gh[pouhr]_[A-Za-z0-9]{20,}"),
    re.compile(r"github_pat_[A-Za-z0-9_]{20,}"),
    re.compile(r"sk-[A-Za-z0-9_-]{20,}"),
    re.compile(r"xox[baprs]-[A-Za-z0-9-]{10,}"),
    re.compile(r"Bearer\s+[A-Za-z0-9._~-]+", re.I),
    re.compile(r"-----BEGIN [A-Z ]*PRIVATE KEY-----[\s\S]*?-----END [A-Z ]*PRIVATE KEY-----"),
    re.compile(r"-----BEGIN [A-Z ]*PRIVATE KEY-----"),
    re.compile(r"eyJ[A-Za-z0-9_-]{8,}\.[A-Za-z0-9_-]{8,}\.[A-Za-z0-9_-]{8,}"),
    re.compile(
        r"(MISTRAL_API_KEY|GH_TOKEN|GITHUB_TOKEN|API_KEY|ACCESS_TOKEN|SECRET_KEY|TOKEN)"
        r"\s*[:=]\s*(?!\[FILTRERET\])[^\s]+",
        re.I,
    ),
)


class Resaneringsfejl(Exception):
    pass


def kræv(betingelse, tekst):
    if not betingelse:
        raise Resaneringsfejl(tekst)


def saner_streng(værdi):
    for mønster in HEMMELIGE_MØNSTRE:
        værdi = mønster.sub("[FILTRERET]", værdi)
    return værdi


def normaliser_nøgle(nøgle):
    return (nøgle or "").lower().replace("_", "").replace("-", "")


class Sanering:
    def __init__(self):
        self.ider = {}
        self.tællere = {nøgle: 0 for nøgle in ID_NØGLER}
        self.oprindelige = {}

    def registrer(self, nøgle, værdi):
        if normaliser_nøgle(nøgle) not in TEKSTNØGLER and nøgle not in ID_NØGLER:
            return
        if len(værdi) < 4 or værdi in ("[SANERET]", "[FILTRERET]", "saneret-session"):
            return
        if værdi.startswith("saneret-besked-") or værdi.startswith("saneret-toolskald-"):
            return
        self.oprindelige.setdefault(nøgle, set()).add(værdi)

    def saner_id(self, nøgle, værdi):
        relationsnøgle = (nøgle, værdi)
        if relationsnøgle not in self.ider:
            self.tællere[nøgle] += 1
            præfiks = "saneret-besked-" if nøgle == "messageId" else "saneret-toolskald-"
            self.ider[relationsnøgle] = præfiks + str(self.tællere[nøgle])
        return self.ider[relationsnøgle]

    def saner(self, værdi, nøgle=None):
        if isinstance(værdi, dict):
            resultat = {}
            for undernøgle, item in værdi.items():
                if undernøgle == "_meta":
                    continue
                if HEMMELIG_NØGLE.search(undernøgle):
                    resultat[undernøgle] = "[FILTRERET]"
                else:
                    resultat[undernøgle] = self.saner(item, undernøgle)
            return resultat
        if isinstance(værdi, list):
            return [self.saner(item, nøgle) for item in værdi]
        if isinstance(værdi, str):
            self.registrer(nøgle, værdi)
            if nøgle == "sessionId":
                return "saneret-session"
            if nøgle in ID_NØGLER:
                return self.saner_id(nøgle, værdi)
            if normaliser_nøgle(nøgle) in TEKSTNØGLER:
                return "[SANERET]"
            return saner_streng(værdi)
        return værdi

    def kontrollér_restdata(self, raw):
        fundet = set()
        for nøgle, værdier in self.oprindelige.items():
            for værdi in værdier:
                if værdi in raw:
                    fundet.add(nøgle)
        kræv(not fundet, "usanerede restdata for nøglerne " + ", ".join(sorted(fundet)))


def forventede_signaler(chunks, forespørgsler):
    metoder = {str(item.get("id")): item.get("metode") for item in forespørgsler}
    tæller = {signal: 0 for signal in SIGNALER}
    for chunk in chunks:
        for besked in chunk:
            metode = besked.get("method")
            if not metode and "id" in besked:
                metode = metoder.get(str(besked["id"]))
            if "error" in besked:
                continue
            result = besked.get("result")
            if metode == "initialize" and isinstance(result, dict):
                tæller["initializeResponded"] += 1
            elif metode in ("session/new", "session/load") and isinstance(result, dict):
                tæller["sessionEstablished"] += 1
            elif metode == "session/set_config_option" and isinstance(result, dict):
                tæller["configOptionResponded"] += 1
            elif metode == "session/prompt" and isinstance(result, dict):
                tæller["promptResponded"] += 1
                if result.get("stopReason") == "end_turn":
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


def valider_fixture(fixture):
    kræv(isinstance(fixture, dict), "fixture roden skal være et JSON-objekt")
    kræv(fixture.get("oprindelse") == "enhed", "input har ikke oprindelse enhed")
    kræv(fixture.get("maskinel") == "Jolla Phone 2026", "input har forkert maskinel")
    kræv(fixture.get("cpu_arkitektur") in ("arm64", "aarch64"), "input har ukendt cpu_arkitektur")
    chunks = fixture.get("chunks")
    kræv(isinstance(chunks, list) and chunks, "input har ingen chunks")
    for chunk in chunks:
        kræv(isinstance(chunk, list), "en chunk skal være en liste")
        for besked in chunk:
            kræv(isinstance(besked, dict), "en ACP-besked skal være et objekt")
    forespørgsler = fixture.get("klientforespørgsler")
    kræv(isinstance(forespørgsler, list), "klientforespørgsler mangler")
    forventede = fixture.get("forventede_signaler")
    kræv(isinstance(forventede, dict), "forventede_signaler mangler")
    målte = forventede_signaler(chunks, forespørgsler)
    for navn in SIGNALER:
        kræv(forventede.get(navn, 0) == målte[navn], "forventede_signaler matcher ikke chunks for " + navn)
    for navn in KRÆVEDE_SIGNALER:
        kræv(målte[navn] >= 1, "obligatorisk signal mangler: " + navn)
    return målte


def resaner(fixture, kildehash):
    målte = valider_fixture(fixture)
    sanering = Sanering()
    chunks = [[sanering.saner(besked) for besked in chunk] for chunk in fixture["chunks"]]
    kræv(forventede_signaler(chunks, fixture["klientforespørgsler"]) == målte,
         "resaneringen ændrede ACP-signalerne")
    resultat = dict(fixture)
    resultat["chunks"] = chunks
    resultat["offline_resanering"] = {
        "kilde_fixture_sha256": kildehash,
        "metode": "Deterministisk sanering af resttekster samt besked- og toolkalds-ID'er; protokol og signaler er uændrede",
    }
    raw = json.dumps(resultat, ensure_ascii=False, indent=2) + "\n"
    kræv(not any(mønster.search(raw) for mønster in HEMMELIGE_MØNSTRE),
         "hemmelighedslignende indhold i output")
    sanering.kontrollér_restdata(raw)
    return raw


def gaa_med_session(værdi, sessionId=""):
    if isinstance(værdi, dict):
        aktiv = værdi.get("sessionId") if isinstance(værdi.get("sessionId"), str) else sessionId
        yield værdi, aktiv
        for item in værdi.values():
            yield from gaa_med_session(item, aktiv)
    elif isinstance(værdi, list):
        for item in værdi:
            yield from gaa_med_session(item, sessionId)


def gaa_strenge(værdi):
    if isinstance(værdi, dict):
        for item in værdi.values():
            yield from gaa_strenge(item)
    elif isinstance(værdi, list):
        for item in værdi:
            yield from gaa_strenge(item)
    elif isinstance(værdi, str):
        yield værdi


def kompakt_status(raw_bytes, kildehash):
    resultat = json.loads(raw_bytes.decode("utf-8"))
    objekter = list(gaa_med_session(resultat))
    alle = [objekt for objekt, _ in objekter]

    def felt(objekt, nøgle):
        værdi = objekt.get(nøgle, {})
        return værdi if isinstance(værdi, dict) else {}

    def antal(predikat):
        return sum(1 for objekt in alle if predikat(objekt))

    def metode(navn):
        return antal(lambda objekt: objekt.get("method") == navn)

    permissioner = [objekt for objekt in alle if objekt.get("method") == "session/request_permission"]
    allow_svar = [objekt for objekt in alle
                  if felt(felt(objekt, "result"), "outcome").get("outcome") == "selected"
                  and felt(felt(objekt, "result"), "outcome").get("optionId") == "allow_once"]
    initiale_edit = [(objekt, session) for objekt, session in objekter
                     if objekt.get("sessionUpdate") == "tool_call" and objekt.get("kind") == "edit"]
    færdige_edit = [(objekt, session) for objekt, session in objekter
                    if objekt.get("status") == "completed" and objekt.get("kind") == "edit"]
    edit_obs = initiale_edit + færdige_edit
    permission_ids = {objekt.get("id") for objekt in permissioner}
    allow_ids = {objekt.get("id") for objekt in allow_svar}
    permission_tool_ids = {felt(felt(objekt, "params"), "toolCall").get("toolCallId")
                           for objekt in permissioner}
    edit_tool_ids = {objekt.get("toolCallId") for objekt, _ in edit_obs}
    permission_sessions = {felt(objekt, "params").get("sessionId") for objekt in permissioner}
    edit_sessions = {session for _, session in edit_obs}
    session_korreleret = (len(permission_sessions) == 1 and permission_sessions == edit_sessions
                          and not any(value in (None, "") for value in permission_sessions | edit_sessions))
    tool_korreleret = (len(permission_ids) == 1 and permission_ids == allow_ids
                       and len(permission_tool_ids) == 1 and permission_tool_ids == edit_tool_ids
                       and not any(value in (None, "") for value in permission_tool_ids | edit_tool_ids))
    edit_korreleret = (session_korreleret and tool_korreleret and len(permissioner) == 1
                       and len(allow_svar) == 1 and len(initiale_edit) == 1 and len(færdige_edit) == 1)
    raw_nøgler = sorted({nøgle for objekt, _ in initiale_edit
                         for nøgle in felt(objekt, "rawInput")})
    forventede_raw_nøgler = ["filePath", "newString", "oldString", "replaceAll"]
    raw_nøgler_forventet = raw_nøgler == forventede_raw_nøgler
    agent_version = resultat.get("agent_version")
    if not isinstance(agent_version, str) or not re.fullmatch(r"[0-9]+(?:\.[0-9]+){0,3}", agent_version):
        agent_version = "[SANERET]"
    edit_input_saneret = bool(initiale_edit) and all(
        felt(objekt, "rawInput").get("filePath") == "[SANERET]"
        and felt(objekt, "rawInput").get("oldString") == "[SANERET]"
        and felt(objekt, "rawInput").get("newString") == "[SANERET]"
        and felt(objekt, "rawInput").get("replaceAll") is False
        for objekt, _ in initiale_edit
    )
    chunks = resultat.get("chunks", [])
    strenge = list(gaa_strenge(resultat))
    raw_tekst = raw_bytes.decode("utf-8")
    return {
        "oprindelse": resultat.get("oprindelse"),
        "maskinel": resultat.get("maskinel"),
        "cpu_arkitektur": resultat.get("cpu_arkitektur"),
        "agent_version": agent_version,
        "chunks": len(chunks),
        "beskeder": sum(len(chunk) for chunk in chunks if isinstance(chunk, list)),
        "signaler": resultat.get("forventede_signaler", {}),
        "kilde_sha256": kildehash,
        "resaneret_sha256": hashlib.sha256(raw_bytes).hexdigest(),
        "kildehash_match": felt(resultat, "offline_resanering").get("kilde_fixture_sha256") == kildehash,
        "sanerede_tekstfelter": sum(værdi == "[SANERET]" for værdi in strenge),
        "filtrerede_felter": sum(værdi == "[FILTRERET]" for værdi in strenge),
        "hemmelighedsmønstre": sum(len(mønster.findall(raw_tekst)) for mønster in HEMMELIGE_MØNSTRE),
        "unikke_besked_ider": len({objekt.get("messageId") for objekt in alle
                                   if isinstance(objekt.get("messageId"), str)}),
        "unikke_toolkalds_ider": len({objekt.get("toolCallId") for objekt in alle
                                      if isinstance(objekt.get("toolCallId"), str)}),
        "automatisk_restdata_kontrol": "bestået",
        "manuel_kontrol_krævet": True,
        "protokol": {
            "permission_requests": len(permissioner),
            "allow_once_svar": len(allow_svar),
            "initial_edit": len(initiale_edit),
            "completed_edit": len(færdige_edit),
            "edit_permission_korreleret": edit_korreleret,
            "session_korreleret": session_korreleret,
            "edit_input_saneret": edit_input_saneret,
            "edit_raw_input_noegler": raw_nøgler if raw_nøgler_forventet else ["[AFVIGENDE]"],
            "edit_raw_input_noegler_forventet": raw_nøgler_forventet,
            "end_turn": antal(lambda objekt: felt(objekt, "result").get("stopReason") == "end_turn"),
            "sanerede_billedblokke": antal(lambda objekt: objekt.get("type") == "image"
                                           and objekt.get("mimeType") == "image/png"
                                           and objekt.get("data") == "[SANERET]"),
            "fs_read_text_file": metode("fs/read_text_file"),
            "fs_write_text_file": metode("fs/write_text_file"),
        },
    }


def skriv_atomart(udfil, raw):
    udfil.parent.mkdir(parents=True, exist_ok=True)
    deskriptor, midlertidig = tempfile.mkstemp(prefix=udfil.name + ".", dir=udfil.parent)
    sti = Path(midlertidig)
    try:
        with os.fdopen(deskriptor, "w", encoding="utf-8") as fil:
            fil.write(raw)
        os.chmod(sti, 0o600)
        os.replace(sti, udfil)
    finally:
        if sti.exists():
            sti.unlink()


def main():
    parser = argparse.ArgumentParser(description="Resaner en eksisterende ACP-enhedsoptagelse uden ny agentkørsel")
    parser.add_argument("--indfil", required=True)
    parser.add_argument("--udfil", required=True)
    parser.add_argument("--overskriv", action="store_true")
    parser.add_argument("--kompakt-status", action="store_true",
                        help="Udskriv kompakt JSON-status uden resttekster")
    args = parser.parse_args()
    indfil = Path(args.indfil)
    udfil = Path(args.udfil)
    try:
        kræv(indfil.is_file() and not indfil.is_symlink(), "indfil skal være en almindelig fil")
        kræv(indfil.resolve() != udfil.resolve(), "indfil og udfil skal være forskellige")
        kræv(args.overskriv or not udfil.exists(), "udfil findes allerede; brug --overskriv udtrykkeligt")
        kildebytes = indfil.read_bytes()
        kildehash = hashlib.sha256(kildebytes).hexdigest()
        fixture = json.loads(kildebytes.decode("utf-8"))
        raw = resaner(fixture, kildehash)
        skriv_atomart(udfil, raw)
    except (OSError, UnicodeError, ValueError, Resaneringsfejl) as error:
        print("ACP_RESANERING_FEJL: " + str(error), file=sys.stderr)
        return 1
    print("ACP_RESANERING_OK udfil=" + str(udfil))
    print("MANUEL_SANERINGSKONTROL_KRÆVES: Kontrollér filen før den flyttes til tests/fixtures/acp_sessioner/.")
    if args.kompakt_status:
        print(json.dumps(kompakt_status(udfil.read_bytes(), kildehash), ensure_ascii=False, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
