#!/bin/sh
set -eu

RUN_ID=${SKRYNJA_RUN_ID:-"51840862402"}
ARTEFAKT=${SKRYNJA_ARTEFAKT:-"MIDLERTIDIG-funktion24-edit-selvtest-rpm"}
RPM_NAME=${SKRYNJA_RPM_NAME:-"harbour-skrynja-2-99.0.6-1.aarch64.rpm"}
RPM_SHA=${SKRYNJA_RPM_SHA256:-"439270c18cda38c7b819bb34d382d232b8504f5a155f258bee28cf89907c48b9"}
REPO=${SKRYNJA_REPO:-"storefyr/skrynjadepot_2b"}
PROGRAM_BIN=${SKRYNJA_PROGRAM_BIN:-"/usr/bin/harbour-skrynja-2"}
PROGRAM_DATA=${SKRYNJA_PROGRAM_DATA:-"$HOME/.local/share/harbour/harbour-skrynja-2"}
BILLEDE_STI=${SKRYNJA_BILLEDE_STI:-"/tmp/skrynja-2-skaermbillede.png"}
UFIL_STI=${SKRYNJA_UFIL_STI:-"$HOME/funktion24.txt"}
MASKINEL=${SKRYNJA_MASKINEL:-"Jolla Phone 2026"}
STOP_SEKUNDER=${SKRYNJA_STOP_SEKUNDER:-"2"}
LOKAL_ARTEFAKT=""
UDMAPPE=""

fejl()
{
    printf 'FUNKTION24_FEJL=%s\n' "$*" >&2
    exit 1
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --artefakt)
            [ "$#" -ge 2 ] || fejl "--artefakt mangler sti"
            LOKAL_ARTEFAKT=$2
            shift 2
            ;;
        --run-id)
            [ "$#" -ge 2 ] || fejl "--run-id mangler værdi"
            RUN_ID=$2
            shift 2
            ;;
        --sha256)
            [ "$#" -ge 2 ] || fejl "--sha256 mangler værdi"
            RPM_SHA=$2
            shift 2
            ;;
        --rpm-name)
            [ "$#" -ge 2 ] || fejl "--rpm-name mangler værdi"
            RPM_NAME=$2
            shift 2
            ;;
        --udmappe)
            [ "$#" -ge 2 ] || fejl "--udmappe mangler sti"
            UDMAPPE=$2
            shift 2
            ;;
        --help)
            printf 'Brug: %s [--artefakt STI | --run-id ID] [--sha256 SHA] [--rpm-name NAVN] [--udmappe STI]\n' "$0"
            exit 0
            ;;
        *)
            fejl "ukendt argument: $1"
            ;;
    esac
done

ARBEJDSMAPPE=$(mktemp -d /tmp/funktion24-enhed.XXXXXX)
trap 'rm -rf "$ARBEJDSMAPPE"' EXIT

if [ -n "$LOKAL_ARTEFAKT" ]; then
    KILDE=$LOKAL_ARTEFAKT
else
    gh run download "$RUN_ID" --repo "$REPO" --name "$ARTEFAKT" --dir "$ARBEJDSMAPPE/download"
    KILDE="$ARBEJDSMAPPE/download"
fi

[ -e "$KILDE" ] || fejl "artefaktstien findes ikke"
if [ -f "$KILDE" ]; then
    RPM_STI=$KILDE
else
    RPM_STI=$(find "$KILDE" -type f -name "$RPM_NAME" -print)
fi
ANTAL=$(printf '%s\n' "$RPM_STI" | sed '/^$/d' | wc -l | tr -d ' ')
[ "$ANTAL" -eq 1 ] || fejl "præcis én RPM med navnet $RPM_NAME kræves"
[ "$(basename "$RPM_STI")" = "$RPM_NAME" ] || fejl "uventet RPM-navn"
FAKTISK_SHA=$(sha256sum "$RPM_STI" | awk '{print $1}')
[ "$FAKTISK_SHA" = "$RPM_SHA" ] || fejl "SHA-256 afviger: $FAKTISK_SHA"
INDHOLD=$(rpm -qpl "$RPM_STI")
for KRAEVET_STI in /usr/bin/harbour-skrynja-2 /usr/share/harbour-skrynja-2/qml/Funktion24Selvtest.qml /usr/share/harbour-skrynja-2/qml/pages/Funktion24TestSide.qml; do
    printf '%s\n' "$INDHOLD" | grep -Fxq "$KRAEVET_STI" || fejl "RPM mangler $KRAEVET_STI"
done

if command -v pkill >/dev/null 2>&1; then
    pkill -TERM -f "$PROGRAM_BIN" >/dev/null 2>&1 || true
    sleep "$STOP_SEKUNDER"
fi
if [ "$(id -u)" -eq 0 ]; then
    pkcon install-local "$RPM_STI"
else
    devel-su pkcon install-local "$RPM_STI"
fi
rpm -q harbour-skrynja-2 >/dev/null
RELEASE=$(rpm -q --qf '%{VERSION}-%{RELEASE}\n' harbour-skrynja-2 | head -n 1)
[ -n "$RELEASE" ] || fejl "installeret version kunne ikke læses"

rm -f "$PROGRAM_DATA/funktion24-verdict.json" "$PROGRAM_DATA/funktion24-acp.json" "$BILLEDE_STI" "$UFIL_STI"
set +e
"$PROGRAM_BIN" --selvtest-skaermbillede-med-edit --optag-acp > "$ARBEJDSMAPPE/programmel.log" 2>&1
SELVTEST_RC=$?
set -e

if [ -z "$UDMAPPE" ]; then
    UDMAPPE="$HOME/funktion24-resultat-$(date -u +%Y%m%dT%H%M%SZ)"
fi
if [ -d "$UDMAPPE" ] && [ -n "$(ls -A "$UDMAPPE")" ]; then
    fejl "udmappen er ikke tom: $UDMAPPE"
fi
mkdir -p "$UDMAPPE"
chmod 700 "$UDMAPPE"
cp "$ARBEJDSMAPPE/programmel.log" "$UDMAPPE/programmel.log"
for PAR in "$PROGRAM_DATA/funktion24-verdict.json:verdict.json" "$PROGRAM_DATA/funktion24-acp.json:acp.json" "$BILLEDE_STI:skaermbillede.png" "$UFIL_STI:funktion24.txt"; do
    KILDE_FIL=${PAR%%:*}
    MAAL_FIL=${PAR#*:}
    if [ -f "$KILDE_FIL" ]; then
        cp "$KILDE_FIL" "$UDMAPPE/$MAAL_FIL"
    fi
done
chmod 600 "$UDMAPPE"/*

set +e
VERDICT_STI="$UDMAPPE/verdict.json" ACP_STI="$UDMAPPE/acp.json" PNG_STI="$UDMAPPE/skaermbillede.png" FIL_STI="$UDMAPPE/funktion24.txt" EVAL_STI="$UDMAPPE/evaluering.json" RELEASE="$RELEASE" MASKINEL="$MASKINEL" SELVTEST_RC="$SELVTEST_RC" RPM_SHA256="$FAKTISK_SHA" python3 - <<'PY'
import datetime
import hashlib
import json
import os
from pathlib import Path
import sys


def laes_json(sti):
    try:
        return json.loads(Path(sti).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}


def gaa_rekursivt(value):
    if isinstance(value, dict):
        yield value
        for barn in value.values():
            yield from gaa_rekursivt(barn)
    elif isinstance(value, list):
        for barn in value:
            yield from gaa_rekursivt(barn)


def metode_antal(value, method):
    return sum(1 for obj in gaa_rekursivt(value) if obj.get("method") == method)


def billedblok_fundet(value):
    for obj in gaa_rekursivt(value):
        if obj.get("method") != "session/prompt":
            continue
        for blok in obj.get("params", {}).get("prompt", []):
            if (isinstance(blok, dict) and blok.get("type") == "image"
                    and blok.get("mimeType") == "image/png"
                    and blok.get("data") == "[SANERET]"):
                return True
    return False


def edit_bevis(value):
    objekter = list(gaa_rekursivt(value))
    permissioner = [obj for obj in objekter if obj.get("method") == "session/request_permission"]
    allow_svar = []
    stop_svar = []
    tools = []
    prompts = []
    for obj in objekter:
        outcome = obj.get("result", {}).get("outcome", {})
        if outcome.get("outcome") == "selected" and outcome.get("optionId") == "allow_once":
            allow_svar.append(obj)
        if obj.get("result", {}).get("stopReason") == "end_turn":
            stop_svar.append(obj)
        if obj.get("method") == "session/prompt":
            prompts.append(obj)
        if obj.get("sessionUpdate") in ("tool_call", "tool_call_update"):
            tools.append(obj)
    if len(permissioner) != 1 or len(allow_svar) != 1 or len(stop_svar) != 1 or len(prompts) != 1:
        return False, "permission, allow_once, stopReason eller prompt har forkert antal"
    permission = permissioner[0]
    response = allow_svar[0]
    if response.get("id") != permission.get("id"):
        return False, "allow_once-svar er ikke korreleret med permission-request"
    params = permission.get("params", {})
    session_id = params.get("sessionId")
    permission_tool = params.get("toolCall", {}).get("toolCallId")
    if not session_id or not permission_tool:
        return False, "permission mangler session eller toolkalds-ID"
    options = params.get("options", [])
    if not any(isinstance(option, dict) and option.get("optionId") == "allow_once"
               and option.get("kind") == "allow_once" for option in options):
        return False, "allow_once-option mangler"
    initial = 0
    completed = 0
    edit_id = ""
    for tool in tools:
        tool_id = tool.get("toolCallId")
        if not tool_id or tool.get("kind") != "edit":
            return False, "uventet eller ufuldstændigt toolkald"
        if not edit_id:
            edit_id = tool_id
        if tool_id != edit_id:
            return False, "flere toolkalds-ID'er"
        art = tool.get("sessionUpdate")
        status = tool.get("status")
        if art == "tool_call":
            initial += 1
            raw = tool.get("rawInput", {})
            if (status != "in_progress" or set(raw) != {"filePath", "oldString", "newString", "replaceAll"}
                    or raw.get("filePath") != "[SANERET]"
                    or raw.get("oldString") != "[SANERET]"
                    or raw.get("newString") != "[SANERET]"
                    or raw.get("replaceAll") is not False):
                return False, "edit-initialisering har forkert status eller råinput"
        elif status == "completed":
            completed += 1
    if initial != 1 or completed != 1 or edit_id != permission_tool:
        return False, "edit er ikke entydigt initialiseret og afsluttet med permissionens toolkalds-ID"
    for obj in objekter:
        if obj.get("sessionUpdate") in ("tool_call", "tool_call_update"):
            parent_session = obj.get("sessionId")
            if parent_session is not None and parent_session != session_id:
                return False, "toolkald har afvigende session"
    if metode_antal(value, "fs/read_text_file") or metode_antal(value, "fs/write_text_file"):
        return False, "klient-FS er ikke tilladt"
    return billedblok_fundet(value), "billedblok eller edit-bevis mangler"


verdict = laes_json(os.environ["VERDICT_STI"])
acp = laes_json(os.environ["ACP_STI"])
try:
    png = Path(os.environ["PNG_STI"]).read_bytes()
except OSError:
    png = b""
try:
    fil_tekst = Path(os.environ["FIL_STI"]).read_text(encoding="utf-8")
except (OSError, UnicodeError):
    fil_tekst = ""
png_sha = hashlib.sha256(png).hexdigest() if png else ""
png_ok = bool(png.startswith(b"\x89PNG\r\n\x1a\n")) and verdict.get("skærmbillede_sha256") == png_sha
billede_sendt = verdict.get("skærmbillede_sendt") is True and png_ok
agent_respons = str(verdict.get("agent_respons", ""))
tilladelse = str(verdict.get("tilladelse", ""))
fil_skrevet = verdict.get("fil_skrevet") is True and fil_tekst.strip() == "funktion 24 OK"
round_ended = verdict.get("round_ended") is True
selvtest_rc = int(os.environ["SELVTEST_RC"])
selvtest_resultat = str(verdict.get("selvtest_resultat", verdict.get("resultat", "fail")))
signaler = acp.get("forventede_signaler", {})
signal_ok = all(int(signaler.get(navn, 0)) > 0 for navn in (
    "sessionEstablished", "permissionRequestReceived", "promptResponded",
    "roundEnded", "agentMessageChunk"))
bevis_ok, bevis_aarsag = edit_bevis(acp.get("chunks", []))
builtin_edit_skrivning = (verdict.get("builtin_edit_modus") is True
                          and verdict.get("builtin_edit_skrivning") is True
                          and verdict.get("edit_completed") is True
                          and verdict.get("fil_aendret_foer_tilladelse") is False
                          and verdict.get("stopReason") == "end_turn"
                          and bevis_ok)
acp_ok = (acp.get("oprindelse") == "enhed"
          and acp.get("maskinel") == "Jolla Phone 2026"
          and acp.get("cpu_arkitektur") in ("arm64", "aarch64")
          and signal_ok and billedblok_fundet(acp.get("chunks", [])) and bevis_ok)
acp_skrevet = verdict.get("acp_optagelse_skrevet") is True
betingelser = {
    "programmel_exitkode": selvtest_rc == 0,
    "selvtest_resultat": selvtest_resultat == "pass",
    "skærmbillede": billede_sendt,
    "agent_respons": bool(agent_respons.strip()),
    "tilladelse": tilladelse == "allow_once",
    "fil": fil_skrevet,
    "builtin_edit": builtin_edit_skrivning,
    "round_ended": round_ended,
    "acp_optagelse": acp_ok and acp_skrevet,
}
vurdering = "pass" if all(betingelser.values()) else "fail"
aarsager = [navn for navn, ok in betingelser.items() if not ok]
if not bevis_ok and bevis_aarsag:
    aarsager.append(bevis_aarsag)
evaluering = {
    "funktion": "skærmbillede_i_session",
    "release": os.environ["RELEASE"],
    "maskinel": os.environ["MASKINEL"],
    "skærmbillede_sendt": billede_sendt,
    "agent_respons": agent_respons,
    "tilladelse": tilladelse,
    "fil_skrevet": fil_skrevet,
    "builtin_edit_modus": verdict.get("builtin_edit_modus") is True,
    "builtin_edit_skrivning": builtin_edit_skrivning,
    "edit_completed": verdict.get("edit_completed") is True,
    "fil_aendret_foer_tilladelse": verdict.get("fil_aendret_foer_tilladelse") is True,
    "stopReason": verdict.get("stopReason", ""),
    "round_ended": round_ended,
    "selvtest_exitkode": selvtest_rc,
    "selvtest_resultat": selvtest_resultat,
    "vurdering": vurdering,
    "acp_optagelse_valideret": acp_ok and acp_skrevet,
    "skærmbillede_sha256": png_sha,
    "rpm_sha256": os.environ["RPM_SHA256"],
    "tidsstempel": datetime.datetime.utcnow().replace(microsecond=0).isoformat() + "Z",
    "årsag": "alle målepunkter er opfyldt" if vurdering == "pass" else "mangler: " + ", ".join(aarsager),
}
sti = Path(os.environ["EVAL_STI"])
midlertidig = sti.with_suffix(sti.suffix + ".tmp")
midlertidig.write_text(json.dumps(evaluering, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
os.chmod(midlertidig, 0o600)
os.replace(midlertidig, sti)
print(json.dumps(evaluering, ensure_ascii=False))
sys.exit(0 if vurdering == "pass" else 1)
PY
EVAL_RC=$?
set -e

if [ "$EVAL_RC" -eq 0 ]; then
    printf 'FUNKTION24_RESULTAT=pass\n'
else
    printf 'FUNKTION24_RESULTAT=fail\n'
fi
printf 'RESULTATMAPPE=%s\n' "$UDMAPPE"
printf 'Manuel saneringskontrol kræves før fixture-import. Ingen import eller push er udført.\n'
exit "$EVAL_RC"
