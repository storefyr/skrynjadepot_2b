#!/bin/bash
# Verificering af distributionsartefakt på mål-enheden (Jolla Phone 2026).
# Henter seneste GitHub Release for dette depot, tjekker RPM-indhold,
# installerer lokalt og kører appens selvtest. Seneste tag løses via
# github.com-redirect (url_effective), asset via direkte download-URL.
# Hvert trin måles og rapporteres med exit-kode.
set -u

REPO="storefyr/skrynjadepot_2b"
BASE="https://github.com/$REPO"
APP_BIN="/usr/bin/harbour-skrynja-2"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

TAG_URL="$(curl -sIL -o /dev/null -w '%{url_effective}' "$BASE/releases/latest")" || { echo "FEJL: kunne ikke løse seneste tag"; exit 1; }
TAG="${TAG_URL##*/}"
VERSION="${TAG#v}"
echo "Seneste udgivelse: $TAG"

while true; do
    CODE="$(curl -sIL -o /dev/null -w '%{http_code}' "$BASE/releases/tag/$TAG")"
    if [ "$CODE" = "200" ]; then break; fi
    sleep 5
done

RPM="$TMP/harbour-skrynja-2-${VERSION}-1.aarch64.rpm"
curl -sL -o "$RPM" "$BASE/releases/download/$TAG/harbour-skrynja-2-${VERSION}-1.aarch64.rpm" || { echo "FEJL: hentning af RPM fejlede"; exit 1; }

INDHOLD="$(rpm -qpl "$RPM")" || { echo "FEJL: rpm -qpl fejlede"; exit 1; }
echo "$INDHOLD" | grep -q "^/usr/bin/harbour-skrynja-2$" || { echo "FEJL: binær mangler i RPM"; exit 1; }
echo "$INDHOLD" | grep -q "icons/hicolor" || { echo "FEJL: ikoner mangler i RPM"; exit 1; }
echo "RPM-indhold OK"

if rpm -q "harbour-skrynja-2-${VERSION}-1.aarch64" >/dev/null 2>&1; then
    echo "Version $VERSION allerede installeret — springer pkcon over"
else
    devel-su pkcon install-local "$RPM"
    PKCON_RC=$?
    if [ "$PKCON_RC" -ne 0 ]; then
        echo "pkcon fejlede (exit $PKCON_RC) — prøver igen"
        devel-su pkcon install-local "$RPM"
        PKCON_RC=$?
    fi
    echo "pkcon exit=$PKCON_RC"
    rpm -q "harbour-skrynja-2-${VERSION}-1.aarch64" >/dev/null 2>&1 || { echo "FEJL: version $VERSION ikke installeret efter pkcon"; exit 1; }
fi

if [ ! -x "$APP_BIN" ]; then APP_BIN="$(command -v harbour-skrynja-2)"; fi
[ -n "$APP_BIN" ] || { echo "FEJL: binær ikke fundet"; exit 1; }
VERDICT_DIR="$HOME/.local/share/harbour/harbour-skrynja-2"
mkdir -p "$VERDICT_DIR"
VERDICT_JSON="$VERDICT_DIR/selftest-verdict.json"
rm -f "$VERDICT_JSON"
"$APP_BIN" --selvtest >"$TMP/selvtest.log" 2>&1
SELFTEST_RC=$?
echo "selvtest exit=$SELFTEST_RC"
echo "--- selvtest-log ---"
cat "$TMP/selvtest.log"
echo "--- verdict ---"
if [ -f "$VERDICT_JSON" ]; then cat "$VERDICT_JSON"; echo; else find "$HOME" -name "selvtest-verdict.json" -exec cat {} \; 2>/dev/null; echo; fi
if [ "$SELFTEST_RC" -ne 0 ]; then echo "FEJL: selvtest exit $SELFTEST_RC (se log/verdict ovenfor)"; exit 1; fi
if grep -q '"pass"' "$TMP/selvtest.log" || find "$HOME" -name "selvtest-verdict.json" -exec grep -l '"pass"' {} \; 2>/dev/null | grep -q .; then
    echo "OK: selvtest pass"
else
    echo "FEJL: selvtest gav ikke pass"
    exit 1
fi

if git rev-parse --git-dir >/dev/null 2>&1; then
    git push origin "$TAG"
fi

echo "OK: verificering på enhed gennemført for tag $TAG"
