import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile

ROD = Path(__file__).resolve().parents[1]
SCRIPT = ROD / "værktøjer" / "gennemfør_funktion24_enhedsprøve.sh"
RPM_NAVN = "harbour-skrynja-2-99.0.7-1.aarch64.rpm"


def skriv_eksekverbar(sti, tekst):
    sti.write_text(tekst, encoding="utf-8")
    sti.chmod(sti.stat().st_mode | stat.S_IXUSR)


def lav_sag(rod):
    binmappe = rod / "bin"
    hjem = rod / "home"
    appdata = rod / "appdata"
    binmappe.mkdir()
    hjem.mkdir()
    appdata.mkdir()
    rpm = rod / RPM_NAVN
    rpm.write_bytes(b"funktion24-test-rpm")
    sha = hashlib.sha256(rpm.read_bytes()).hexdigest()
    log = rod / "kald.log"
    skriv_eksekverbar(binmappe / "rpm", """#!/bin/sh
if [ "$1" = "-qpl" ]; then
    printf '%s\\n' '/usr/bin/harbour-skrynja-2' '/usr/share/harbour-skrynja-2/qml/Funktion24Selvtest.qml' '/usr/share/harbour-skrynja-2/qml/pages/Funktion24TestSide.qml'
    exit 0
fi
if [ "$1" = "-q" ] && [ "$2" = "--qf" ]; then
    printf '99.0.7-1\\n'
    exit 0
fi
if [ "$1" = "-q" ]; then
    printf 'harbour-skrynja-2-99.0.7-1.aarch64\\n'
    exit 0
fi
exit 1
""")
    skriv_eksekverbar(binmappe / "devel-su", """#!/bin/sh
printf 'devel-su %s\\n' "$*" >> "$STUB_LOG"
exit 0
""")
    skriv_eksekverbar(binmappe / "pkcon", """#!/bin/sh
printf 'pkcon %s\\n' "$*" >> "$STUB_LOG"
exit 0
""")
    skriv_eksekverbar(binmappe / "pkill", """#!/bin/sh
printf 'pkill %s\\n' "$*" >> "$STUB_LOG"
exit 0
""")
    skriv_eksekverbar(binmappe / "gh", """#!/bin/sh
printf 'gh %s\\n' "$*" >> "$STUB_LOG"
dir=''
while [ "$#" -gt 0 ]; do
    if [ "$1" = "--dir" ]; then
        dir="$2"
        shift 2
    else
        shift
    fi
done
mkdir -p "$dir/$STUB_ARTEFAKT"
cp "$STUB_RPM" "$dir/$STUB_ARTEFAKT/$SKRYNJA_RPM_NAME"
""")
    skriv_eksekverbar(binmappe / "harbour-skrynja-2", """#!/usr/bin/env python3
import hashlib
import json
import os
from pathlib import Path
import sys

with open(os.environ['STUB_LOG'], 'a', encoding='utf-8') as log:
    log.write('app ' + ' '.join(sys.argv[1:]) + '\\n')
appdata = Path(os.environ['SKRYNJA_PROGRAM_DATA'])
png = b'\\x89PNG\\r\\n\\x1a\\nfunktion24-syntetisk'
Path(os.environ['SKRYNJA_BILLEDE_STI']).write_bytes(png)
Path(os.environ['SKRYNJA_UFIL_STI']).write_text('funktion 24 OK\\n', encoding='utf-8')
blokke = [{'type': 'text', 'text': '[SANERET]'}]
if os.environ.get('STUB_OMIT_IMAGE') != '1':
    blokke.append({'type': 'image', 'mimeType': 'image/png', 'data': '[SANERET]'})
verdict = {
    'resultat': 'pass',
    'funktion': 'skærmbillede_i_session',
    'skærmbillede_sendt': True,
    'skærmbillede_sha256': hashlib.sha256(png).hexdigest(),
    'agent_respons': 'Edit udført.',
    'tilladelse': 'allow_once',
    'fil_skrevet': True,
    'builtin_edit_modus': True,
    'builtin_edit_skrivning': True,
    'edit_completed': True,
    'fil_aendret_foer_tilladelse': False,
    'stopReason': 'end_turn',
    'round_ended': True,
    'selvtest_exitkode': 0,
    'selvtest_resultat': 'pass',
    'vurdering': 'pass',
    'acp_optagelse_skrevet': True
}
if os.environ.get('STUB_EARLY_WRITE') == '1':
    verdict['fil_aendret_foer_tilladelse'] = True
    verdict['builtin_edit_skrivning'] = False
    verdict['resultat'] = 'fail'
    verdict['vurdering'] = 'fail'
if os.environ.get('STUB_UNAUTHORIZED_WRITE') == '1':
    verdict['tilladelse'] = ''
    verdict['builtin_edit_skrivning'] = False
    verdict['resultat'] = 'fail'
    verdict['vurdering'] = 'fail'
(appdata / 'funktion24-verdict.json').write_text(json.dumps(verdict, ensure_ascii=False), encoding='utf-8')
tool_id = 'saneret-toolskald-1'
session_id = 'saneret-session'
raw = {'filePath': '[SANERET]', 'oldString': '[SANERET]', 'newString': '[SANERET]', 'replaceAll': False}
initial = {'sessionUpdate': 'tool_call', 'toolCallId': tool_id, 'kind': 'edit',
           'status': 'in_progress', 'rawInput': raw}
completed = {'sessionUpdate': 'tool_call_update', 'toolCallId': tool_id, 'kind': 'edit',
             'status': 'completed'}
permission = {'id': 10001, 'jsonrpc': '2.0', 'method': 'session/request_permission',
              'params': {'sessionId': session_id, 'toolCall': {'toolCallId': tool_id},
                         'options': [{'optionId': 'allow_once', 'kind': 'allow_once'},
                                     {'optionId': 'reject_once', 'kind': 'reject_once'}]}}
allow = {'id': 10001, 'jsonrpc': '2.0',
         'result': {'outcome': {'outcome': 'selected', 'optionId': 'allow_once'}}}
prompt = {'id': 6, 'jsonrpc': '2.0', 'method': 'session/prompt',
          'params': {'sessionId': session_id, 'prompt': blokke}}
stop = {'id': 6, 'jsonrpc': '2.0', 'result': {'stopReason': 'end_turn'}}
chunks = [[prompt], [{'jsonrpc': '2.0', 'method': 'session/update',
                      'params': {'sessionId': session_id, 'update': initial}}]]
if os.environ.get('STUB_OMIT_PERMISSION') != '1':
    chunks.extend([[permission], [allow]])
if os.environ.get('STUB_OMIT_EDIT_COMPLETED') != '1':
    chunks.append([{'jsonrpc': '2.0', 'method': 'session/update',
                    'params': {'sessionId': session_id, 'update': completed}}])
chunks.append([stop])
optagelse = {
    'oprindelse': os.environ.get('STUB_ORIGIN', 'enhed'),
    'maskinel': 'Jolla Phone 2026',
    'cpu_arkitektur': 'arm64',
    'forventede_signaler': {
        'sessionEstablished': 1,
        'permissionRequestReceived': 0 if os.environ.get('STUB_OMIT_PERMISSION') == '1' else 1,
        'promptResponded': 1,
        'roundEnded': 1,
        'agentMessageChunk': 1
    },
    'chunks': chunks
}
(appdata / 'funktion24-acp.json').write_text(json.dumps(optagelse, ensure_ascii=False), encoding='utf-8')
sys.exit(int(os.environ.get('STUB_APP_RC', '0')))
""")
    miljø = os.environ.copy()
    miljø.update({
        "PATH": str(binmappe) + os.pathsep + miljø["PATH"],
        "HOME": str(hjem),
        "SKRYNJA_PROGRAM_DATA": str(appdata),
        "SKRYNJA_PROGRAM_BIN": str(binmappe / "harbour-skrynja-2"),
        "SKRYNJA_BILLEDE_STI": str(rod / "skaermbillede.png"),
        "SKRYNJA_UFIL_STI": str(hjem / "funktion24.txt"),
        "SKRYNJA_STOP_SEKUNDER": "0",
        "SKRYNJA_RPM_NAME": RPM_NAVN,
        "SKRYNJA_RPM_SHA256": sha,
        "SKRYNJA_RUN_ID": "123456",
        "SKRYNJA_ARTEFAKT": "MIDLERTIDIG-funktion24-edit-selvtest-rpm",
        "STUB_RPM": str(rpm),
        "STUB_LOG": str(log),
        "STUB_ARTEFAKT": "MIDLERTIDIG-funktion24-edit-selvtest-rpm"
    })
    return miljø, rpm, log


def kør(script, miljø, *args):
    return subprocess.run([str(script)] + list(args), cwd=script.parent, env=miljø,
                          text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          timeout=30)


def læs_evaluering(resultatmappe):
    return json.loads((resultatmappe / "evaluering.json").read_text(encoding="utf-8"))


def forvent_fail(script, miljø, mappe, felt=None):
    resultatmappe = mappe / "resultat"
    proces = kør(script, miljø, "--artefakt", str(mappe / RPM_NAVN), "--udmappe", str(resultatmappe))
    assert proces.returncode != 0, proces.stdout
    evaluering = læs_evaluering(resultatmappe)
    assert evaluering["vurdering"] == "fail", evaluering
    if felt:
        assert evaluering[felt] is False, evaluering
    return evaluering


def hoved():
    if not SCRIPT.is_file():
        raise AssertionError("værktøjer/gennemfør_funktion24_enhedsprøve.sh mangler")
    subprocess.run(["bash", "-n", str(SCRIPT)], check=True)
    tekst = SCRIPT.read_text(encoding="utf-8")
    assert "--selvtest-skaermbillede-med-edit" in tekst
    assert "--optag-acp" in tekst
    assert "git push" not in tekst
    assert "tests/fixtures/acp_sessioner" not in tekst
    assert "UDSKIFT_MED" not in tekst
    assert "51847009923" in tekst
    assert "3a109e5f68e9ac75ece9c564634ecda8db727076f21e38caf3a6bc1336cd6f2d" in tekst
    dialektscript = (ROD / "værktøjer" / "kør_acp_dialektprøve.py").read_text(encoding="utf-8")
    dialektkilde = (ROD / "tests" / "acp_dialektprøve.cpp").read_text(encoding="utf-8")
    workflow = (ROD / ".github" / "workflows" / "release.yml").read_text(encoding="utf-8")
    assert "--selvtest-skaermbillede-med-edit" in dialektscript
    assert '"VIBE_HOME": str(home / "vibe")' in dialektscript
    assert dialektscript.index('"VIBE_HOME"') < dialektscript.index("version = subprocess.run")
    assert "text=True, env=env)" in dialektscript
    assert "editBevisOk" in dialektkilde
    assert "--selvtest-skaermbillede-med-edit" in workflow

    with tempfile.TemporaryDirectory(prefix="funktion24-script-") as midlertidig:
        basis = Path(midlertidig)

        sag = basis / "download"
        sag.mkdir()
        miljø, rpm, log = lav_sag(sag)
        isoleret = sag / "isoleret"
        isoleret.mkdir()
        script = isoleret / SCRIPT.name
        shutil.copy2(SCRIPT, script)
        resultatmappe = sag / "resultat"
        proces = kør(script, miljø, "--udmappe", str(resultatmappe))
        assert proces.returncode == 0, proces.stdout
        evaluering = læs_evaluering(resultatmappe)
        assert evaluering["vurdering"] == "pass", evaluering
        assert evaluering["release"] == "99.0.7-1", evaluering
        assert evaluering["maskinel"] == "Jolla Phone 2026", evaluering
        assert evaluering["skærmbillede_sendt"] is True
        assert evaluering["agent_respons"]
        assert evaluering["tilladelse"] == "allow_once"
        assert evaluering["fil_skrevet"] is True
        assert evaluering["builtin_edit_skrivning"] is True
        assert evaluering["edit_completed"] is True
        assert evaluering["fil_aendret_foer_tilladelse"] is False
        assert evaluering["stopReason"] == "end_turn"
        assert evaluering["round_ended"] is True
        assert evaluering["selvtest_exitkode"] == 0
        assert evaluering["selvtest_resultat"] == "pass"
        assert evaluering["acp_optagelse_valideret"] is True
        kald = log.read_text(encoding="utf-8")
        assert "gh run download 123456" in kald, kald
        assert "install-local" in kald, kald
        assert "--selvtest-skaermbillede-med-edit --optag-acp" in kald, kald

        sag = basis / "lokal"
        sag.mkdir()
        miljø, rpm, log = lav_sag(sag)
        resultatmappe = sag / "resultat"
        proces = kør(SCRIPT, miljø, "--artefakt", str(rpm), "--udmappe", str(resultatmappe))
        assert proces.returncode == 0, proces.stdout
        assert læs_evaluering(resultatmappe)["vurdering"] == "pass"
        assert "gh run download" not in log.read_text(encoding="utf-8")

        sag = basis / "checksum"
        sag.mkdir()
        miljø, rpm, log = lav_sag(sag)
        miljø["SKRYNJA_RPM_SHA256"] = "0" * 64
        proces = kør(SCRIPT, miljø, "--artefakt", str(rpm), "--udmappe", str(sag / "resultat"))
        assert proces.returncode != 0, proces.stdout
        assert "install-local" not in (log.read_text(encoding="utf-8") if log.exists() else "")

        sag = basis / "sandkasse"
        sag.mkdir()
        miljø, rpm, log = lav_sag(sag)
        miljø["STUB_ORIGIN"] = "sandkasse"
        evaluering = forvent_fail(SCRIPT, miljø, sag, "acp_optagelse_valideret")
        assert evaluering["acp_optagelse_valideret"] is False

        sag = basis / "uden-billede"
        sag.mkdir()
        miljø, rpm, log = lav_sag(sag)
        miljø["STUB_OMIT_IMAGE"] = "1"
        forvent_fail(SCRIPT, miljø, sag, "acp_optagelse_valideret")

        sag = basis / "uden-permission"
        sag.mkdir()
        miljø, rpm, log = lav_sag(sag)
        miljø["STUB_OMIT_PERMISSION"] = "1"
        forvent_fail(SCRIPT, miljø, sag, "builtin_edit_skrivning")

        sag = basis / "uden-edit-completed"
        sag.mkdir()
        miljø, rpm, log = lav_sag(sag)
        miljø["STUB_OMIT_EDIT_COMPLETED"] = "1"
        forvent_fail(SCRIPT, miljø, sag, "builtin_edit_skrivning")

        sag = basis / "tidlig-skrivning"
        sag.mkdir()
        miljø, rpm, log = lav_sag(sag)
        miljø["STUB_EARLY_WRITE"] = "1"
        evaluering = forvent_fail(SCRIPT, miljø, sag, "builtin_edit_skrivning")
        assert evaluering["fil_aendret_foer_tilladelse"] is True

        sag = basis / "uautoriseret-skrivning"
        sag.mkdir()
        miljø, rpm, log = lav_sag(sag)
        miljø["STUB_UNAUTHORIZED_WRITE"] = "1"
        forvent_fail(SCRIPT, miljø, sag, "builtin_edit_skrivning")

    print("FUNKTION24_ENHEDSAUTOMATISERING_OK")


if __name__ == "__main__":
    try:
        hoved()
    except Exception as fejl:
        print("FUNKTION24_ENHEDSAUTOMATISERING_FEJL: %s" % fejl, file=sys.stderr)
        sys.exit(1)
