#!/bin/bash
set -u

fejl() {
    printf 'FEJL: %s\n' "$*" >&2
    exit 1
}

brug() {
    cat <<'EOF'
Brug: bash gennemfør_acp_enhedsoptagelse.sh [--run-id ID | --artefakt STI] [--udfil STI] [--sha256 HEX]
Scriptet er selvstændigt og kan kopieres alene til telefonen. Standardværdierne for run-ID, RPM-navn og SHA-256 er indbygget for den aktuelle midlertidige artefakt.
--run-id henter alle artefakter fra kørslen med autentificeret gh.
--artefakt accepterer en lokal RPM, ZIP eller mappe og kræver ikke gh; standardchecksum bruges også her, medmindre --sha256 overskriver den.
EOF
}

HOME_DIR="${HOME:-/home/defaultuser}"
DEFAULT_RUN_ID="${SKRYNJA_RUN_ID:-50644665552}"
DEFAULT_EXPECTED_SHA="${SKRYNJA_RPM_SHA256:-5b1e7bc4f206ef08dc95d8064be91debc7eaa1449e8eb8d9f1ae668bfe961834}"
DEFAULT_RPM_NAME="${SKRYNJA_RPM_NAME:-harbour-skrynja-2-99.0.2-1.aarch64.rpm}"
REPO="${SKRYNJA_REPO:-storefyr/skrynjadepot_2b}"
APP_BIN="${SKRYNJA_APP_BIN:-/usr/bin/harbour-skrynja-2}"
APP_DATA="${SKRYNJA_APP_DATA:-$HOME_DIR/.local/share/harbour/harbour-skrynja-2}"
RUN_ID=""
ARTEFAKT=""
EXPECTED_SHA=""
RPM_NAME=""
UDFIL=""
UDFIL_SAT=0

while [ "$#" -gt 0 ]; do
    case "$1" in
        --run-id)
            [ "$#" -ge 2 ] || { brug >&2; exit 2; }
            RUN_ID="$2"
            shift 2
            ;;
        --artefakt)
            [ "$#" -ge 2 ] || { brug >&2; exit 2; }
            ARTEFAKT="$2"
            shift 2
            ;;
        --udfil)
            [ "$#" -ge 2 ] || { brug >&2; exit 2; }
            UDFIL="$2"
            UDFIL_SAT=1
            shift 2
            ;;
        --sha256)
            [ "$#" -ge 2 ] || { brug >&2; exit 2; }
            EXPECTED_SHA="$2"
            shift 2
            ;;
        -h|--help)
            brug
            exit 0
            ;;
        *)
            brug >&2
            exit 2
            ;;
    esac
done

if [ -n "$RUN_ID" ] && [ -n "$ARTEFAKT" ]; then
    fejl "--run-id og --artefakt må ikke kombineres"
fi

if [ -z "$RUN_ID" ] && [ -z "$EXPECTED_SHA" ]; then
    EXPECTED_SHA="$DEFAULT_EXPECTED_SHA"
    RPM_NAME="$DEFAULT_RPM_NAME"
    if [ -z "$ARTEFAKT" ]; then
        RUN_ID="$DEFAULT_RUN_ID"
    fi
fi

if [ -z "$RUN_ID" ] && [ -z "$ARTEFAKT" ]; then
    fejl "ingen artefaktkilde er angivet"
fi
if [ -n "$RUN_ID" ] && [[ "$RUN_ID" =~ [^0-9] ]]; then
    fejl "run-ID skal være numerisk"
fi
if [ -n "$EXPECTED_SHA" ]; then
    EXPECTED_SHA="$(printf '%s' "$EXPECTED_SHA" | tr 'A-F' 'a-f')"
    if ! printf '%s\n' "$EXPECTED_SHA" | grep -Eq '^[0-9a-f]{64}$'; then
        fejl "SHA-256 skal være 64 hex-tegn"
    fi
fi

if [ -z "$UDFIL" ]; then
    UDFIL="$HOME_DIR/acp_enhedsoptagelse.json"
fi
if [ -e "$UDFIL" ]; then
    if [ "$UDFIL_SAT" -eq 1 ]; then
        fejl "udfilen findes allerede: $UDFIL"
    fi
    UDFIL="${UDFIL%.json}-$(date -u +%Y%m%dT%H%M%SZ).json"
fi
[ ! -e "$UDFIL" ] || fejl "udfilen findes allerede: $UDFIL"

TMP="$(mktemp -d "${TMPDIR:-/tmp}/skrynja-acp-enhed.XXXXXX")" || fejl "kan ikke oprette midlertidig mappe"
trap 'rm -rf "$TMP"' EXIT

if [ -n "$RUN_ID" ]; then
    command -v gh >/dev/null 2>&1 || fejl "gh kræves til automatisk hentning; brug --artefakt med en lokal RPM eller ZIP"
    mkdir -p "$TMP/download" || fejl "kan ikke oprette downloadmappe"
    gh run download "$RUN_ID" --repo "$REPO" --dir "$TMP/download" || fejl "gh kunne ikke hente kørsel $RUN_ID"
    INPUT="$TMP/download"
else
    if [ -d "$ARTEFAKT" ]; then
        INPUT="$ARTEFAKT"
    elif [ -f "$ARTEFAKT" ]; then
        case "$ARTEFAKT" in
            *.rpm)
                cp -- "$ARTEFAKT" "$TMP/" || fejl "kan ikke kopiere RPM"
                INPUT="$TMP"
                ;;
            *.zip)
                command -v unzip >/dev/null 2>&1 || fejl "unzip kræves til lokal ZIP"
                mkdir -p "$TMP/udpak" || fejl "kan ikke oprette udpakningsmappe"
                unzip -q "$ARTEFAKT" -d "$TMP/udpak" || fejl "kan ikke pakke ZIP ud"
                INPUT="$TMP/udpak"
                ;;
            *)
                fejl "artefakten skal være RPM, ZIP eller mappe"
                ;;
        esac
    else
        fejl "artefakten findes ikke: $ARTEFAKT"
    fi
fi

RPM_LIST="$TMP/rpm-liste"
find "$INPUT" -type f -name 'harbour-skrynja-2-*.aarch64.rpm' -print > "$RPM_LIST" || fejl "kan ikke søge efter RPM"
ANTAL="$(wc -l < "$RPM_LIST" | tr -d ' ')"
[ "$ANTAL" -eq 1 ] || fejl "forventede præcis én aarch64-RPM, fandt $ANTAL"
RPM="$(head -n 1 "$RPM_LIST")"
[ -f "$RPM" ] || fejl "RPM-fil mangler"
if [ -n "$RPM_NAME" ] && [ "$(basename "$RPM")" != "$RPM_NAME" ]; then
    fejl "RPM-navnet matcher ikke standardartefaktet"
fi

ACTUAL_SHA="$(sha256sum "$RPM" | awk '{print $1}')" || fejl "kan ikke beregne SHA-256"
if [ -n "$EXPECTED_SHA" ] && [ "$ACTUAL_SHA" != "$EXPECTED_SHA" ]; then
    fejl "RPM'ens SHA-256 matcher ikke den forventede værdi"
fi
printf 'RPM SHA-256: %s\n' "$ACTUAL_SHA"

rpm -qpl "$RPM" > "$TMP/rpm-indhold" || fejl "rpm -qpl fejlede"
if ! grep -q '^/usr/bin/harbour-skrynja-2$' "$TMP/rpm-indhold"; then
    fejl "RPM mangler applikationens binær"
fi
if ! grep -q 'icons/hicolor' "$TMP/rpm-indhold"; then
    fejl "RPM mangler ikoner"
fi

PACKAGE="$(basename "$RPM" .rpm)"
if ! rpm -q "$PACKAGE" >/dev/null 2>&1; then
    if [ "$(id -u)" -eq 0 ]; then
        pkcon install-local "$RPM" || fejl "pkcon install-local fejlede"
    else
        devel-su pkcon install-local "$RPM" || fejl "devel-su pkcon install-local fejlede"
    fi
fi
rpm -q "$PACKAGE" >/dev/null 2>&1 || fejl "RPM-pakken er ikke installeret"
[ -x "$APP_BIN" ] || fejl "applikationens binær findes ikke: $APP_BIN"

mkdir -p "$APP_DATA" || fejl "kan ikke oprette app-data-mappen"
VERDICT="$APP_DATA/selvtest-verdict.json"
FIXTURE="$APP_DATA/acp_enhedsoptagelse.json"
[ "$UDFIL" != "$FIXTURE" ] || fejl "udfil og appens fixture må ikke være samme fil"
rm -f -- "$VERDICT" "$FIXTURE" || fejl "kan ikke fjerne gamle selvtestresultater"

"$APP_BIN" --selvtest --optag-acp > "$TMP/selvtest.log" 2>&1
SELFTEST_RC=$?
if [ "$SELFTEST_RC" -ne 0 ]; then
    fejl "selvtest exit $SELFTEST_RC; rå log og fixture kopieres ikke"
fi

python3 - "$VERDICT" "$FIXTURE" <<'PY'
import json
import sys
fejl = []
try:
    with open(sys.argv[1], encoding="utf-8") as fil:
        verdict = json.load(fil)
    with open(sys.argv[2], encoding="utf-8") as fil:
        fixture = json.load(fil)
except (OSError, ValueError) as error:
    print("FEJL: kan ikke læse selvtestresultat: {}".format(error), file=sys.stderr)
    sys.exit(1)
if verdict.get("resultat") != "pass":
    fejl.append("verdict er ikke pass")
if verdict.get("acp_optagelse_skrevet") is not True:
    fejl.append("acp_optagelse_skrevet er ikke true")
if fixture.get("oprindelse") != "enhed":
    fejl.append("fixture har oprindelse {!r} og cpu_arkitektur={!r}; forventede 'enhed'".format(
        fixture.get("oprindelse"), fixture.get("cpu_arkitektur", "ukendt")))
if fixture.get("maskinel") != "Jolla Phone 2026":
    fejl.append("fixture har maskinel {!r}; forventede 'Jolla Phone 2026'".format(
        fixture.get("maskinel")))
if not fixture.get("chunks"):
    fejl.append("fixture har ingen chunks")
signaler = fixture.get("forventede_signaler", {})
for navn in ("sessionEstablished", "permissionRequestReceived", "promptResponded", "roundEnded"):
    if signaler.get(navn, 0) < 1:
        fejl.append("mangler signal {} (målt {})".format(navn, signaler.get(navn, 0)))
for tekst in fejl:
    print("FEJL: " + tekst, file=sys.stderr)
sys.exit(1 if fejl else 0)
PY
VALIDER_RC=$?
[ "$VALIDER_RC" -eq 0 ] || fejl "selvtestresultatet opfylder ikke enhedskravene"

STAGE="$TMP/godkendt"
mkdir -p "$STAGE" || fejl "kan ikke oprette kontrolmappe"
python3 - "$FIXTURE" "$STAGE/acp_enhedsoptagelse.json" <<'PY'
import re
import shutil
import sys
from pathlib import Path
source = Path(sys.argv[1])
destination = Path(sys.argv[2])
try:
    raw = source.read_text(encoding="utf-8")
except (OSError, UnicodeError) as error:
    print("FEJL: kan ikke læse fixture til saneringskontrol: {}".format(error), file=sys.stderr)
    sys.exit(1)
patterns = (
    re.compile(r"ghp_[A-Za-z0-9]{20,}"),
    re.compile(r"gho_[A-Za-z0-9]{20,}"),
    re.compile(r"sk-[A-Za-z0-9]{20,}"),
    re.compile(r"Bearer\s+[A-Za-z0-9._-]+", re.I),
    re.compile(r"BEGIN [A-Z ]*PRIVATE KEY"),
    re.compile(r"eyJ[A-Za-z0-9_-]{8,}\.[A-Za-z0-9_-]{8,}\.[A-Za-z0-9_-]{8,}"),
)
if any(pattern.search(raw) for pattern in patterns):
    print("FEJL: hemmelighedslignende indhold i fixture", file=sys.stderr)
    sys.exit(1)
shutil.copyfile(source, destination)
print("ACP_ENHEDSDÆKNING_OK")
PY
KONTROL_RC=$?
[ "$KONTROL_RC" -eq 0 ] || fejl "den automatiske saneringskontrol fejlede"

OUT_DIR="$(dirname "$UDFIL")"
mkdir -p "$OUT_DIR" || fejl "kan ikke oprette udmappe"
[ ! -e "$UDFIL" ] || fejl "udfilen opstod under kørslen: $UDFIL"
cp -- "$STAGE/acp_enhedsoptagelse.json" "$UDFIL" || fejl "kan ikke skrive udfil"
chmod 600 "$UDFIL" || fejl "kan ikke beskytte udfil"
printf 'ACP_ENHEDSOPTAGELSE_OK udfil=%s\n' "$UDFIL"
printf 'MANUEL_SANERINGSKONTROL_KRÆVES: Kontrollér filen før den flyttes til tests/fixtures/acp_sessioner/.\n'
exit 0
