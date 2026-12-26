#!/usr/bin/env bash
set -eu

RUN_ID=${SKRYNJA_RUN_ID:-"51963312631"}
ARTEFAKT=${SKRYNJA_ARTEFAKT:-"MIDLERTIDIG-funktion25-read-only-rpm"}
RPM_NAME=${SKRYNJA_RPM_NAME:-"harbour-skrynja-2-99.0.8-1.aarch64.rpm"}
RPM_SHA=${SKRYNJA_RPM_SHA256:-"64aac4d10638c3d45077fee44494063a03f21e876ce7031f37c4d1292196e454"}
REPO=${SKRYNJA_REPO:-"storefyr/skrynjadepot_2b"}
PROGRAM_BIN=${SKRYNJA_PROGRAM_BIN:-"/usr/bin/harbour-skrynja-2"}
PROGRAM_DATA=${SKRYNJA_PROGRAM_DATA:-"$HOME/.local/share/harbour/harbour-skrynja-2"}
UFIL_STI=${SKRYNJA_UFIL_STI:-"$HOME/funktion25-readonly.txt"}
ENHEDSROOT=${SKRYNJA_ENHEDSROOT:-""}
STOP_SEKUNDER=${SKRYNJA_STOP_SEKUNDER:-"2"}
LOKAL_ARTEFAKT=""
UDMAPPE=""

fejl()
{
    printf 'FUNKTION25_FEJL=%s\n' "$*" >&2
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

laes_modell()
{
    for RELATIV in /proc/device-tree/model /sys/firmware/devicetree/base/model /sys/devices/virtual/dmi/id/product_name; do
        FIL="$ENHEDSROOT$RELATIV"
        if [ -r "$FIL" ]; then
            VALUE=$(tr -d '\000' < "$FIL" | sed -e 's/^[[:space:]]*//' -e 's/[[:space:]]*$//')
            if [ -n "$VALUE" ]; then
                printf '%s' "$VALUE"
                return 0
            fi
        fi
    done
    return 1
}

laes_compatible()
{
    for RELATIV in /proc/device-tree/compatible /sys/firmware/devicetree/base/compatible; do
        FIL="$ENHEDSROOT$RELATIV"
        if [ -r "$FIL" ]; then
            VALUE=$(tr '\000' '\n' < "$FIL" | sed -e 's/^[[:space:]]*//' -e 's/[[:space:]]*$//')
            if [ -n "$VALUE" ]; then
                printf '%s' "$VALUE"
                return 0
            fi
        fi
    done
    return 1
}

GETPROP=$(command -v getprop 2>/dev/null || true)
laes_getprop()
{
    [ -n "$GETPROP" ] || return 1
    "$GETPROP" "$1" 2>/dev/null | head -n 1 | tr -d '\r\n' | sed -e 's/^[[:space:]]*//' -e 's/[[:space:]]*$//'
}

MODEL=$(laes_modell) || fejl "maskinelmodel kunne ikke måles"
COMPATIBLE=$(laes_compatible || true)
BRAND=$(laes_getprop ro.product.brand || true)
DEVICE=$(laes_getprop ro.product.device || true)
MANUFACTURER=$(laes_getprop ro.product.manufacturer || true)
PRODUCT_MODEL=$(laes_getprop ro.product.model || true)
HARDWARE=$(laes_getprop ro.hardware || true)
OS_FIL="$ENHEDSROOT/etc/os-release"
[ -r "$OS_FIL" ] || fejl "/etc/os-release kunne ikke læses"
OS_ID=$(sed -n 's/^ID=//p' "$OS_FIL" | head -n 1 | tr -d '"' | tr -d "'" | tr '[:upper:]' '[:lower:]')
ABI=$(uname -m | tr '[:upper:]' '[:lower:]')
[ "$OS_ID" = "sailfishos" ] || fejl "forkert OS-ID: $OS_ID"
case "$ABI" in
    aarch64*|arm64*) ;;
    *) fejl "forkert ABI: $ABI" ;;
esac
if [ "$MODEL" != "Jolla Phone 2026" ]; then
    [ "$MODEL" = "MT6858" ] || fejl "forkert maskinelmodel: $MODEL"
    [ "$BRAND" = "Jolla" ] || fejl "Jolla-brand mangler for MT6858"
    [ "$DEVICE" = "JP2601" ] || fejl "JP2601-device mangler for MT6858"
    [ "$MANUFACTURER" = "Jolla" ] || fejl "Jolla-manufacturer mangler for MT6858"
    [ "$PRODUCT_MODEL" = "JP2601" ] || fejl "JP2601-product-model mangler for MT6858"
    [ "$(printf '%s' "$HARDWARE" | tr '[:upper:]' '[:lower:]')" = "mt6858" ] || fejl "mt6858-hardware mangler"
    printf '%s\n' "$COMPATIBLE" | tr '[:upper:]' '[:lower:]' | grep -Fxq 'mediatek,mt6858' || fejl "mediatek,MT6858-compatible mangler"
fi

ARBEJDSMAPPE=$(mktemp -d /tmp/funktion25-enhed.XXXXXX)
trap 'rm -rf "$ARBEJDSMAPPE"' EXIT

if [ -n "$LOKAL_ARTEFAKT" ]; then
    KILDE=$LOKAL_ARTEFAKT
else
    [ -n "$RUN_ID" ] || fejl "run-ID mangler"
    [ -n "$ARTEFAKT" ] || fejl "artefaktnavn mangler"
    gh run download "$RUN_ID" --repo "$REPO" --name "$ARTEFAKT" --dir "$ARBEJDSMAPPE/download"
    KILDE="$ARBEJDSMAPPE/download"
fi
[ -e "$KILDE" ] || fejl "artefaktstien findes ikke"
[ -n "$RPM_NAME" ] || fejl "RPM-navn mangler"
if [ -f "$KILDE" ]; then
    RPM_STI=$KILDE
else
    RPM_STI=$(find "$KILDE" -type f -name "$RPM_NAME" -print)
fi
ANTAL=$(printf '%s\n' "$RPM_STI" | sed '/^$/d' | wc -l | tr -d ' ')
[ "$ANTAL" -eq 1 ] || fejl "præcis én RPM med navnet $RPM_NAME kræves"
[ "$(basename "$RPM_STI")" = "$RPM_NAME" ] || fejl "uventet RPM-navn"
[ -n "$RPM_SHA" ] || fejl "RPM-SHA-256 mangler"
FAKTISK_SHA=$(sha256sum "$RPM_STI" | awk '{print $1}')
[ "$FAKTISK_SHA" = "$RPM_SHA" ] || fejl "SHA-256 afviger: $FAKTISK_SHA"
INDHOLD=$(rpm -qpl "$RPM_STI")
printf '%s\n' "$INDHOLD" | grep -Fxq /usr/bin/harbour-skrynja-2 || fejl "RPM mangler programmet"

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
FORVENTET_RELEASE=${RPM_NAME#harbour-skrynja-2-}
FORVENTET_RELEASE=${FORVENTET_RELEASE%.aarch64.rpm}
[ "$RELEASE" = "$FORVENTET_RELEASE" ] || fejl "installeret release $RELEASE matcher ikke $FORVENTET_RELEASE"

if [ -z "$UDMAPPE" ]; then
    UDMAPPE="$HOME/funktion25-resultat-$(date -u +%Y%m%dT%H%M%SZ)"
fi
if [ -d "$UDMAPPE" ] && [ -n "$(ls -A "$UDMAPPE")" ]; then
    fejl "udmappen er ikke tom: $UDMAPPE"
fi
mkdir -p "$UDMAPPE"
chmod 700 "$UDMAPPE"

kopier_hvis_findes()
{
    if [ -f "$1" ]; then
        cp "$1" "$2"
    fi
}

verdict_ok()
{
    python3 -c 'import json,sys
try:
    v=json.load(open(sys.argv[1], encoding="utf-8"))
except (OSError, ValueError):
    sys.exit(1)
ok=(v.get("resultat")=="pass" and v.get("selvtest_resultat")=="pass"
    and v.get("selvtest_exitkode")==0 and v.get("round_ended") is True
    and v.get("stopReason")=="end_turn" and v.get("terminal_completed") is True
    and v.get("read_file_completed") is True and v.get("fil_laest") is True
    and v.get("output_foer_tilladelse") is False
    and v.get("tilladelser")==["allow_once", "allow_once"])
sys.exit(0 if ok else 1)' "$1"
}

rm -f "$PROGRAM_DATA/funktion25-verdict.json" "$PROGRAM_DATA/funktion25-acp.json" "$UFIL_STI"
set +e
"$PROGRAM_BIN" --selvtest-terminal > "$ARBEJDSMAPPE/foer.log" 2>&1
FOER_RC=$?
set -e
cp "$ARBEJDSMAPPE/foer.log" "$UDMAPPE/foer-programmel.log"
kopier_hvis_findes "$PROGRAM_DATA/funktion25-verdict.json" "$UDMAPPE/foer-verdict.json"
FOER_OK=false
if [ "$FOER_RC" -eq 0 ] && verdict_ok "$UDMAPPE/foer-verdict.json"; then
    FOER_OK=true
fi

HOVED_RC=99
EFTER_RC=99
if [ "$FOER_OK" = true ]; then
    rm -f "$PROGRAM_DATA/funktion25-verdict.json" "$PROGRAM_DATA/funktion25-acp.json" "$UFIL_STI"
    set +e
    "$PROGRAM_BIN" --selvtest-terminal --optag-acp > "$ARBEJDSMAPPE/hoved.log" 2>&1
    HOVED_RC=$?
    set -e
    cp "$ARBEJDSMAPPE/hoved.log" "$UDMAPPE/programmel.log"
    kopier_hvis_findes "$PROGRAM_DATA/funktion25-verdict.json" "$UDMAPPE/verdict.json"
    kopier_hvis_findes "$PROGRAM_DATA/funktion25-acp.json" "$UDMAPPE/acp.json"
    kopier_hvis_findes "$UFIL_STI" "$UDMAPPE/funktion25-readonly.txt"

    rm -f "$PROGRAM_DATA/funktion25-verdict.json" "$PROGRAM_DATA/funktion25-acp.json" "$UFIL_STI"
    set +e
    "$PROGRAM_BIN" --selvtest-terminal > "$ARBEJDSMAPPE/efter.log" 2>&1
    EFTER_RC=$?
    set -e
    cp "$ARBEJDSMAPPE/efter.log" "$UDMAPPE/efter-programmel.log"
    kopier_hvis_findes "$PROGRAM_DATA/funktion25-verdict.json" "$UDMAPPE/efter-verdict.json"
fi
chmod 600 "$UDMAPPE"/*

set +e
VERDICT_STI="$UDMAPPE/verdict.json" ACP_STI="$UDMAPPE/acp.json" FIL_STI="$UDMAPPE/funktion25-readonly.txt" FOER_VERDICT_STI="$UDMAPPE/foer-verdict.json" EFTER_VERDICT_STI="$UDMAPPE/efter-verdict.json" EVAL_STI="$UDMAPPE/evaluering.json" RELEASE="$RELEASE" MODEL="$MODEL" OS_ID="$OS_ID" ABI="$ABI" COMPATIBLE="$COMPATIBLE" BRAND="$BRAND" DEVICE="$DEVICE" MANUFACTURER="$MANUFACTURER" PRODUCT_MODEL="$PRODUCT_MODEL" HARDWARE="$HARDWARE" FOER_RC="$FOER_RC" HOVED_RC="$HOVED_RC" EFTER_RC="$EFTER_RC" FOER_OK="$FOER_OK" RPM_SHA256="$FAKTISK_SHA" python3 - <<'PY'
import datetime
import json
import os
from pathlib import Path
import re
import sys


def laes_json(sti):
    try:
        værdi = json.loads(Path(sti).read_text(encoding="utf-8"))
        return værdi if isinstance(værdi, dict) else {}
    except (OSError, ValueError):
        return {}


def gaa_med_session(værdi, session=""):
    if isinstance(værdi, dict):
        aktiv = værdi.get("sessionId") if isinstance(værdi.get("sessionId"), str) else session
        yield værdi, aktiv
        for barn in værdi.values():
            yield from gaa_med_session(barn, aktiv)
    elif isinstance(værdi, list):
        for barn in værdi:
            yield from gaa_med_session(barn, session)


def har_output(update):
    raw = update.get("rawOutput")
    return (raw is not None) or bool(update.get("content"))


def terminal_bevis(acp):
    objekter = list(gaa_med_session(acp.get("chunks", [])))
    alle = [objekt for objekt, _ in objekter]
    permissioner = [(i, objekt) for i, (objekt, _) in enumerate(objekter)
                    if objekt.get("method") == "session/request_permission"]
    prompts = [objekt for objekt in alle if objekt.get("method") == "session/prompt"]
    stop = [objekt for objekt in alle if objekt.get("result", {}).get("stopReason") == "end_turn"]
    tools = [(i, objekt, session) for i, (objekt, session) in enumerate(objekter)
             if objekt.get("sessionUpdate") in ("tool_call", "tool_call_update")]
    if len(permissioner) != 2 or len(prompts) != 1 or len(stop) != 1:
        return False, "to permission, én prompt og ét end_turn kræves"
    for _, objekt in enumerate(alle):
        metode = str(objekt.get("method", ""))
        if metode.startswith("terminal/") or metode in ("fs/read_text_file", "fs/write_text_file"):
            return False, "terminal/* eller klient-FS er ikke tilladt"
    initial = [(i, objekt, session) for i, objekt, session in tools
               if objekt.get("sessionUpdate") == "tool_call"]
    if len(initial) != 2:
        return False, "præcis to initiale tool call kræves"
    bash_i, bash, bash_session = initial[0]
    read_i, read, read_session = initial[1]
    bash_raw = bash.get("rawInput", {})
    read_raw = read.get("rawInput", {})
    if (bash.get("kind") != "execute" or bash.get("status") != "in_progress"
            or bash_raw.get("command") != "[SANERET]"
            or set(bash_raw) not in ({"command"}, {"command", "description"})):
        return False, "første kald er ikke saneret bash pwd"
    if (read.get("kind") != "read" or read.get("status") != "in_progress"
            or set(read_raw) != {"filePath", "offset", "limit"}
            or read_raw.get("filePath") != "[SANERET]"
            or read_raw.get("offset") is not None or read_raw.get("limit") != 2000):
        return False, "andet kald er ikke read_file med forventet skema"
    bash_id = bash.get("toolCallId")
    read_id = read.get("toolCallId")
    if not bash_id or not read_id or bash_id == read_id:
        return False, "toolkalds-ID'er mangler eller er dubletter"
    completed = [(i, objekt) for i, objekt, _ in tools if objekt.get("status") == "completed"]
    if [objekt.get("toolCallId") for _, objekt in completed] != [bash_id, read_id]:
        return False, "completed-rækkefølgen matcher ikke de to initiale kald"
    for i, objekt, _ in tools:
        tool_id = objekt.get("toolCallId")
        if tool_id not in (bash_id, read_id) or objekt.get("status") not in ("in_progress", "completed"):
            return False, "ekstra eller failed tool-opdatering"
        forventet_kind = "execute" if tool_id == bash_id else "read"
        if objekt.get("kind") not in (None, forventet_kind):
            return False, "tool-opdatering ændrer kind"
    permission_ids = set()
    permission_position = {}
    session_ids = {bash_session, read_session}
    for i, permission in permissioner:
        params = permission.get("params", {})
        request_id = permission.get("id")
        tool_id = params.get("toolCall", {}).get("toolCallId")
        session_id = params.get("sessionId")
        if not request_id or tool_id not in (bash_id, read_id) or not session_id:
            return False, "permission mangler korrelation"
        if tool_id in permission_position:
            return False, "dublet permission for samme tool call"
        options = params.get("options", [])
        if not any(isinstance(option, dict) and option.get("optionId") == "allow_once"
                   and option.get("kind") == "allow_once" for option in options):
            return False, "allow_once-option mangler"
        permission_ids.add(request_id)
        permission_position[tool_id] = i
        session_ids.add(session_id)
    if set(permission_position) != {bash_id, read_id} or len(session_ids) != 1 or "" in session_ids:
        return False, "permission og tool call deler ikke én session"
    prompt_session = prompts[0].get("params", {}).get("sessionId")
    if prompt_session not in session_ids:
        return False, "prompt har afvigende session"
    selected = [(i, objekt) for i, (objekt, _) in enumerate(objekter)
                if objekt.get("id") in permission_ids
                and objekt.get("result", {}).get("outcome", {}).get("outcome") == "selected"]
    if len(selected) != 2:
        return False, "præcis to tilladelsessvar kræves"
    allow_position = {}
    for i, response in selected:
        outcome = response.get("result", {}).get("outcome", {})
        if outcome.get("optionId") != "allow_once":
            return False, "kun allow_once må besvares"
        request_id = response.get("id")
        tool_id = next((key for key, value in permission_position.items()
                        if any(p.get("id") == request_id and p.get("params", {}).get("toolCall", {}).get("toolCallId") == key
                               for _, p in permissioner)), None)
        if tool_id is None:
            return False, "tilladelsessvar kan ikke korreleres"
        allow_position[tool_id] = i
    for tool_id, initial_i in ((bash_id, bash_i), (read_id, read_i)):
        if tool_id not in permission_position or tool_id not in allow_position:
            return False, "manglende permission eller allow_once"
        completed_i = next(i for i, objekt in completed if objekt.get("toolCallId") == tool_id)
        if not initial_i < permission_position[tool_id] < allow_position[tool_id] < completed_i:
            return False, "permission og completed har forkert rækkefølge"
        for i, objekt, _ in tools:
            if objekt.get("toolCallId") == tool_id and har_output(objekt) and i < allow_position[tool_id]:
                return False, "output kom før allow_once"
    initialize = [objekt for objekt in alle if objekt.get("method") == "initialize"]
    if not initialize:
        return False, "initialize mangler"
    for objekt in initialize:
        capabilities = objekt.get("params", {}).get("clientCapabilities", {})
        fs = capabilities.get("fs", {})
        if "terminal" in capabilities or fs.get("readTextFile") is True or fs.get("writeTextFile") is True:
            return False, "initialize annoncerer forbudte rettigheder"
    signaler = acp.get("forventede_signaler", {})
    if (signaler.get("permissionRequestReceived") != 2
            or signaler.get("configOptionResponded") != 2
            or signaler.get("sessionEstablished", 0) < 1
            or signaler.get("promptResponded") != 1
            or signaler.get("roundEnded", 0) < 1
            or signaler.get("agentMessageChunk", 0) < 1):
        return False, "signalmetadata matcher ikke read-only-kæden"
    return True, ""


def verdict_ok(værdi):
    return (værdi.get("resultat") == "pass"
            and værdi.get("selvtest_resultat") == "pass"
            and værdi.get("selvtest_exitkode") == 0
            and værdi.get("round_ended") is True
            and værdi.get("stopReason") == "end_turn"
            and værdi.get("terminal_completed") is True
            and værdi.get("read_file_completed") is True
            and værdi.get("fil_laest") is True
            and værdi.get("output_foer_tilladelse") is False
            and værdi.get("tilladelser") == ["allow_once", "allow_once"])


verdict = laes_json(os.environ["VERDICT_STI"])
foer_verdict = laes_json(os.environ["FOER_VERDICT_STI"])
efter_verdict = laes_json(os.environ["EFTER_VERDICT_STI"])
acp = laes_json(os.environ["ACP_STI"])
try:
    fil_tekst = Path(os.environ["FIL_STI"]).read_text(encoding="utf-8")
except (OSError, UnicodeError):
    fil_tekst = ""
foer_rc = int(os.environ["FOER_RC"])
hoved_rc = int(os.environ["HOVED_RC"])
efter_rc = int(os.environ["EFTER_RC"])
foer_ok = os.environ["FOER_OK"] == "true" and foer_rc == 0 and verdict_ok(foer_verdict)
efter_ok = efter_rc == 0 and verdict_ok(efter_verdict)
try:
    bevis_ok, bevis_aarsag = terminal_bevis(acp)
except Exception:
    bevis_ok = False
    bevis_aarsag = "ugyldig ACP-struktur"
hemmelige_mønstre = (
    re.compile(r"gh[pouhr]_[A-Za-z0-9]{20,}"),
    re.compile(r"github_pat_[A-Za-z0-9_]{20,}"),
    re.compile(r"sk-[A-Za-z0-9_-]{20,}"),
    re.compile(r"xox[baprs]-[A-Za-z0-9-]{10,}"),
    re.compile(r"Bearer\s+[A-Za-z0-9._~-]+", re.I),
    re.compile(r"-----BEGIN [A-Z ]*PRIVATE KEY-----[\s\S]*?-----END [A-Z ]*PRIVATE KEY-----"),
    re.compile(r"-----BEGIN [A-Z ]*PRIVATE KEY-----"),
    re.compile(r"eyJ[A-Za-z0-9_-]{8,}\.[A-Za-z0-9_-]{8,}\.[A-Za-z0-9_-]{8,}"),
    re.compile(r"(MISTRAL_API_KEY|GH_TOKEN|GITHUB_TOKEN|API_KEY|ACCESS_TOKEN|SECRET_KEY|TOKEN)\s*[:=]\s*(?!\[FILTRERET\])[^\s]+", re.I),
)


def saner_tekst(værdi):
    for mønster in hemmelige_mønstre:
        værdi = mønster.sub("[FILTRERET]", værdi)
    return værdi


acp_tekst = json.dumps(acp, ensure_ascii=False)
alle_tekster = "\n".join(json.dumps(værdi, ensure_ascii=False)
                       for værdi in (acp, verdict, foer_verdict, efter_verdict))
acp_hemmeligheder = any(mønster.search(acp_tekst) for mønster in hemmelige_mønstre)
hemmeligheder = any(mønster.search(alle_tekster) for mønster in hemmelige_mønstre)
abi = os.environ["ABI"].lower()
app_abi = str(verdict.get("bygge_abi", "")).lower()


def har_mt6858_compatible(værdi):
    normaliseret = str(værdi).replace("\0", "\n").replace("\r", "\n")
    return any(linje.strip().lower() == "mediatek,mt6858"
               for linje in normaliseret.split("\n"))


markedsfoert_model = os.environ["MODEL"] == "Jolla Phone 2026"
maalt_model = (os.environ["MODEL"] == "MT6858"
               and os.environ["BRAND"] == "Jolla"
               and os.environ["DEVICE"] == "JP2601"
               and os.environ["MANUFACTURER"] == "Jolla"
               and os.environ["PRODUCT_MODEL"] == "JP2601"
               and os.environ["HARDWARE"].lower() == "mt6858"
               and har_mt6858_compatible(os.environ["COMPATIBLE"]))
app_identitet = verdict.get("maskinel_identitet", {})
if not isinstance(app_identitet, dict):
    app_identitet = {}
forventet_identitet = {
    "model": os.environ["MODEL"],
    "os_id": os.environ["OS_ID"],
    "abi": app_abi,
    "brand": os.environ["BRAND"],
    "device": os.environ["DEVICE"],
    "manufacturer": os.environ["MANUFACTURER"],
    "product_model": os.environ["PRODUCT_MODEL"],
    "hardware": os.environ["HARDWARE"],
    "compatible": os.environ["COMPATIBLE"],
}
enhed_ok = ((markedsfoert_model or maalt_model)
            and os.environ["OS_ID"] == "sailfishos"
            and (abi.startswith("aarch64") or abi.startswith("arm64"))
            and (app_abi.startswith("aarch64") or app_abi.startswith("arm64"))
            and verdict.get("exact_enhed") is True
            and verdict.get("maskinel_model") == os.environ["MODEL"]
            and verdict.get("os_id") == os.environ["OS_ID"]
            and app_identitet == forventet_identitet)
acp_ok = (acp.get("oprindelse") == "enhed"
          and acp.get("maskinel") == "Jolla Phone 2026"
          and acp.get("cpu_arkitektur") in ("arm64", "aarch64")
          and not acp_hemmeligheder and bevis_ok)
agent_respons_rå = str(verdict.get("agent_respons", ""))
agent_respons = saner_tekst(agent_respons_rå)
betingelser = {
    "selvtest_foer": foer_ok,
    "programmel_exitkode": hoved_rc == 0,
    "selvtest_resultat": verdict_ok(verdict),
    "selvtest_efter": efter_ok,
    "agent_respons": bool(agent_respons_rå.strip()),
    "hemmelighedsfri": not hemmeligheder,
    "tilladelser": verdict.get("tilladelser") == ["allow_once", "allow_once"],
    "terminal_completed": verdict.get("terminal_completed") is True,
    "read_file_completed": verdict.get("read_file_completed") is True,
    "fil_laest": verdict.get("fil_laest") is True and fil_tekst == "funktion 25 OK\n",
    "output_foer_tilladelse": verdict.get("output_foer_tilladelse") is False,
    "builtin_read_only": (verdict.get("builtin_bash_modus") is True
                          and verdict.get("builtin_read_file_modus") is True
                          and verdict.get("terminal_capability_annonceret") is False
                          and verdict.get("klient_fs_skrivning") is False),
    "round_ended": verdict.get("round_ended") is True and verdict.get("stopReason") == "end_turn",
    "exact_enhed": enhed_ok,
    "acp_optagelse": acp_ok and verdict.get("acp_optagelse_skrevet") is True,
}
vurdering = "pass" if all(betingelser.values()) else "fail"
aarsager = [navn for navn, ok in betingelser.items() if not ok]
if not bevis_ok and bevis_aarsag:
    aarsager.append(bevis_aarsag)
if hemmeligheder:
    aarsager.append("hemmelighedsmønster i optagelse eller verdict")
evaluering = {
    "funktion": "terminal_tilladelse_på_enhed",
    "release": os.environ["RELEASE"],
    "maskinel": "Jolla Phone 2026 (Sailfish OS, aarch64)",
    "maskinel_model": os.environ["MODEL"],
    "maskinel_identitet": app_identitet,
    "os_id": os.environ["OS_ID"],
    "bygge_abi": app_abi,
    "exact_enhed": enhed_ok,
    "agent_respons": agent_respons,
    "tilladelse": str(verdict.get("tilladelse", "")),
    "tilladelser": verdict.get("tilladelser", []),
    "terminal_completed": verdict.get("terminal_completed") is True,
    "read_file_completed": verdict.get("read_file_completed") is True,
    "fil_laest": betingelser["fil_laest"],
    "output_foer_tilladelse": verdict.get("output_foer_tilladelse") is True,
    "builtin_bash_modus": verdict.get("builtin_bash_modus") is True,
    "builtin_read_file_modus": verdict.get("builtin_read_file_modus") is True,
    "terminal_capability_annonceret": verdict.get("terminal_capability_annonceret") is True,
    "klient_fs_skrivning": verdict.get("klient_fs_skrivning") is True,
    "stopReason": verdict.get("stopReason", ""),
    "round_ended": verdict.get("round_ended") is True,
    "selvtest_exitkode": hoved_rc,
    "selvtest_resultat": str(verdict.get("selvtest_resultat", verdict.get("resultat", "fail"))),
    "selvtest_foer": foer_ok,
    "selvtest_efter": efter_ok,
    "for_selvtest_exitkode": foer_rc,
    "efter_selvtest_exitkode": efter_rc,
    "vurdering": vurdering,
    "hemmelighedsfri": not hemmeligheder,
    "acp_optagelse_valideret": betingelser["acp_optagelse"],
    "rpm_sha256": os.environ["RPM_SHA256"],
    "tidsstempel": datetime.datetime.now(datetime.timezone.utc).replace(microsecond=0).isoformat().replace("+00:00", "Z"),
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
    printf 'FUNKTION25_RESULTAT=pass\n'
else
    printf 'FUNKTION25_RESULTAT=fail\n'
fi
printf 'RESULTATMAPPE=%s\n' "$UDMAPPE"
printf 'Manuel saneringskontrol kræves før fixture-import. Ingen import eller push er udført.\n'
exit "$EVAL_RC"
