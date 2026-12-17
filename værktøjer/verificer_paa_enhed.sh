#!/bin/bash
# Verificering af distributionsartefakt på mål-enheden (Jolla Phone 2026).
# Henter seneste GitHub Release for dette depot, tjekker RPM-indhold,
# installerer lokalt og kører appens selvtest. Seneste tag løses via
# github.com-redirect (url_effective), asset via direkte download-URL.
set -eu

REPO="storefyr/skrynjadepot_2b"
BASE="https://github.com/$REPO"
APP_BIN="/usr/bin/harbour-skrynja-2"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

TAG_URL="$(curl -sIL -o /dev/null -w '%{url_effective}' "$BASE/releases/latest")"
TAG="${TAG_URL##*/}"
VERSION="${TAG#v}"
echo "Seneste udgivelse: $TAG"

while true; do
    CODE="$(curl -sIL -o /dev/null -w '%{http_code}' "$BASE/releases/tag/$TAG")"
    if [ "$CODE" = "200" ]; then break; fi
    sleep 5
done

RPM="$TMP/harbour-skrynja-2-${VERSION}-1.aarch64.rpm"
curl -sL -o "$RPM" "$BASE/releases/download/$TAG/harbour-skrynja-2-${VERSION}-1.aarch64.rpm"

INDHOLD="$(rpm -qpl "$RPM")"
echo "$INDHOLD" | grep -q "^/usr/bin/harbour-skrynja-2$" || { echo "FEJL: binær mangler i RPM"; exit 1; }
echo "$INDHOLD" | grep -q "icons/hicolor" || { echo "FEJL: ikoner mangler i RPM"; exit 1; }

devel-su pkcon install-local "$RPM"

if [ ! -x "$APP_BIN" ]; then APP_BIN="$(command -v harbour-skrynja-2)"; fi
VERDICT="$("$APP_BIN" --selvtest)"
echo "$VERDICT"
echo "$VERDICT" | grep -q '"pass"' || { echo "FEJL: selvtest gav ikke pass"; exit 1; }

if git rev-parse --git-dir >/dev/null 2>&1; then
    git push origin "$TAG"
fi

echo "OK: verificering på enhed gennemført for tag $TAG"
