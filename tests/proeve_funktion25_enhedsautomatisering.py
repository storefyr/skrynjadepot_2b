import ast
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
SCRIPT = ROD / "værktøjer" / "gennemfør_funktion25_enhedsprøve.sh"
RPM_NAVN = "harbour-skrynja-2-0.0.0-1.aarch64.rpm"


def skriv_eksekverbar(sti, tekst):
    sti.write_text(tekst, encoding="utf-8")
    sti.chmod(sti.stat().st_mode | stat.S_IXUSR)


def lav_sag(rod):
    binmappe = rod / "bin"
    hjem = rod / "home"
    appdata = rod / "appdata"
    enhed = rod / "enhed"
    binmappe.mkdir()
    hjem.mkdir()
    appdata.mkdir()
    (enhed / "proc/device-tree").mkdir(parents=True)
    (enhed / "etc").mkdir()
    (enhed / "proc/device-tree/model").write_text("MT6858\n", encoding="utf-8")
    (enhed / "proc/device-tree/compatible").write_text("mediatek,MT6858\n", encoding="utf-8")
    (enhed / "etc/os-release").write_text("ID=sailfishos\n", encoding="utf-8")
    getprop_mappe = enhed / "getprop"
    getprop_mappe.mkdir()
    for noegle, vaerdi in {
        "ro.product.brand": "Jolla",
        "ro.product.device": "JP2601",
        "ro.product.manufacturer": "Jolla",
        "ro.product.model": "JP2601",
        "ro.hardware": "mt6858",
    }.items():
        (getprop_mappe / noegle).write_text(vaerdi + "\n", encoding="utf-8")
    rpm = rod / RPM_NAVN
    rpm.write_bytes(b"funktion25-test-rpm")
    sha = hashlib.sha256(rpm.read_bytes()).hexdigest()
    log = rod / "kald.log"
    skriv_eksekverbar(binmappe / "uname", "#!/bin/sh\nprintf 'aarch64\\n'\n")
    skriv_eksekverbar(binmappe / "getprop", "#!/bin/sh\ncat \"$SKRYNJA_ENHEDSROOT/getprop/$1\"\n")
    skriv_eksekverbar(binmappe / "rpm", """#!/bin/sh
if [ "$1" = "-qpl" ]; then
    printf '%s\\n' '/usr/bin/harbour-skrynja-2'
    exit 0
fi
if [ "$1" = "-q" ] && [ "$2" = "--qf" ]; then
    printf '0.0.0-1\\n'
    exit 0
fi
if [ "$1" = "-q" ]; then
    printf 'harbour-skrynja-2-0.0.0-1.aarch64\\n'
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
import json
import os
from pathlib import Path
import sys

with open(os.environ['STUB_LOG'], 'a', encoding='utf-8') as log:
    log.write('app ' + ' '.join(sys.argv[1:]) + '\\n')
tæller_sti = Path(os.environ['STUB_LOG'] + '.taeller')
tæller = int(tæller_sti.read_text() if tæller_sti.exists() else '0') + 1
tæller_sti.write_text(str(tæller))
aktuel = '--optag-acp' in sys.argv
appdata = Path(os.environ['SKRYNJA_PROGRAM_DATA'])
Path(os.environ['SKRYNJA_UFIL_STI']).write_text('funktion 25 OK\\n', encoding='utf-8')
rc = 0
if not aktuel and tæller == 1:
    rc = int(os.environ.get('STUB_PRE_RC', '0'))
if not aktuel and tæller == 3:
    rc = int(os.environ.get('STUB_POST_RC', '0'))
if aktuel:
    rc = int(os.environ.get('STUB_APP_RC', '0'))
verdict = {
    'resultat': 'pass' if rc == 0 else 'fail',
    'funktion': 'terminal_tilladelse_på_enhed',
    'agent_respons': 'Begge read-only-kald er gennemført.',
    'tilladelse': 'allow_once',
    'tilladelser': ['allow_once', 'allow_once'],
    'terminal_kommando': 'pwd',
    'terminal_completed': True,
    'read_file_completed': True,
    'fil_laest': True,
    'output_foer_tilladelse': False,
    'builtin_bash_modus': True,
    'builtin_read_file_modus': True,
    'terminal_capability_annonceret': False,
    'klient_fs_skrivning': False,
    'stopReason': 'end_turn',
    'round_ended': True,
    'selvtest_exitkode': rc,
    'selvtest_resultat': 'pass' if rc == 0 else 'fail',
    'vurdering': 'pass' if rc == 0 else 'fail',
    'acp_optagelse_skrevet': aktuel,
    'exact_enhed': True,
    'maskinel_model': 'MT6858',
    'os_id': 'sailfishos',
    'bygge_abi': 'aarch64-little_endian-lp64',
    'maskinel_identitet': {
        'model': 'MT6858',
        'os_id': 'sailfishos',
        'abi': 'aarch64-little_endian-lp64',
        'brand': 'Jolla',
        'device': 'JP2601',
        'manufacturer': 'Jolla',
        'product_model': 'JP2601',
        'hardware': 'mt6858',
        'compatible': 'mediatek,MT6858'
    }
}
omit_permission = aktuel and os.environ.get('STUB_OMIT_SECOND_PERMISSION') == '1'
tidlig_output = aktuel and os.environ.get('STUB_OUTPUT_BEFORE_PERMISSION') == '1'
allow_always = aktuel and os.environ.get('STUB_ALLOW_ALWAYS') == '1'
forkert_tool = aktuel and os.environ.get('STUB_WRONG_TOOL') == '1'
if omit_permission or tidlig_output or allow_always or forkert_tool:
    verdict['resultat'] = 'fail'
    verdict['vurdering'] = 'fail'
    verdict['selvtest_resultat'] = 'fail'
    verdict['selvtest_exitkode'] = 1
    rc = 1
if omit_permission:
    verdict['tilladelser'] = ['allow_once']
    verdict['read_file_completed'] = False
    verdict['fil_laest'] = False
if tidlig_output:
    verdict['output_foer_tilladelse'] = True
if allow_always:
    verdict['tilladelser'] = ['allow_once', 'allow_always']
    verdict['tilladelse'] = 'allow_always'
if forkert_tool:
    verdict['read_file_completed'] = False
    verdict['fil_laest'] = False
if aktuel and os.environ.get('STUB_SECRET_RESPONSE') == '1':
    verdict['agent_respons'] = 'ghp_' + 'A' * 32
if aktuel and os.environ.get('STUB_WRONG_IDENTITY') == '1':
    verdict['maskinel_identitet']['device'] = 'JP2602'
(appdata / 'funktion25-verdict.json').write_text(json.dumps(verdict, ensure_ascii=False), encoding='utf-8')
if aktuel:
    session = 'saneret-session'
    bash_id = 'saneret-toolskald-1'
    read_id = 'saneret-toolskald-2'
    def update(body):
        return {'jsonrpc': '2.0', 'method': 'session/update',
                'params': {'sessionId': session, 'update': body}}
    def permission(request_id, tool_id):
        return {'id': request_id, 'jsonrpc': '2.0', 'method': 'session/request_permission',
                'params': {'sessionId': session, 'toolCall': {'toolCallId': tool_id},
                           'options': [{'optionId': 'allow_once', 'kind': 'allow_once'},
                                       {'optionId': 'allow_always', 'kind': 'allow_always'}]}}
    def allow(request_id, option='allow_once'):
        return {'id': request_id, 'jsonrpc': '2.0',
                'result': {'outcome': {'outcome': 'selected', 'optionId': option}}}
    bash = {'sessionUpdate': 'tool_call', 'toolCallId': bash_id, 'kind': 'execute',
            'status': 'in_progress', 'rawInput': {'command': '[SANERET]', 'description': '[SANERET]'}}
    read = {'sessionUpdate': 'tool_call', 'toolCallId': read_id, 'kind': 'read',
            'status': 'in_progress',
            'rawInput': {'filePath': '[SANERET]', 'offset': None, 'limit': 2000}}
    if forkert_tool:
        read = {'sessionUpdate': 'tool_call', 'toolCallId': read_id, 'kind': 'other',
                'status': 'failed', 'rawInput': {'path': '[SANERET]'}}
    chunks = [
        [{'id': 1, 'jsonrpc': '2.0', 'method': 'initialize',
          'params': {'clientCapabilities': {'fs': {'available': True}}}}],
        [{'id': 1, 'jsonrpc': '2.0', 'result': {'protocolVersion': 1}}],
        [{'id': 2, 'jsonrpc': '2.0', 'method': 'session/new', 'params': {'cwd': '[SANERET]'}}],
        [{'id': 2, 'jsonrpc': '2.0', 'result': {'sessionId': session}}],
        [{'id': 3, 'jsonrpc': '2.0', 'result': {'configOptions': []}}],
        [{'id': 4, 'jsonrpc': '2.0', 'result': {'configOptions': []}}],
        [{'id': 5, 'jsonrpc': '2.0', 'method': 'session/prompt',
          'params': {'sessionId': session, 'prompt': [{'type': 'text', 'text': '[SANERET]'}]}}],
        [update(bash)]
    ]
    if tidlig_output:
        chunks.append([update({'sessionUpdate': 'tool_call_update', 'toolCallId': bash_id,
                               'kind': 'execute', 'status': 'in_progress',
                               'content': [{'type': 'content', 'content': {'type': 'text', 'text': '[SANERET]'}}]} )])
    chunks.extend([[permission(10001, bash_id)], [allow(10001)],
                   [update({'sessionUpdate': 'tool_call_update', 'toolCallId': bash_id,
                            'kind': 'execute', 'status': 'completed',
                            'rawOutput': {'stdout': '[SANERET]', 'stderr': '[SANERET]', 'truncated': False}})],
                   [update(read)]])
    if not omit_permission and not forkert_tool:
        chunks.extend([[permission(10002, read_id)],
                       [allow(10002, 'allow_always' if allow_always else 'allow_once')],
                       [update({'sessionUpdate': 'tool_call_update', 'toolCallId': read_id,
                                'kind': 'read', 'status': 'completed',
                                'rawOutput': {'filePath': '[SANERET]', 'content': '[SANERET]'}})]])
    chunks.extend([
        [update({'sessionUpdate': 'agent_message_chunk', 'messageId': 'saneret-besked-1',
                 'content': {'type': 'text', 'text': '[SANERET]'}})],
        [{'id': 5, 'jsonrpc': '2.0', 'result': {'stopReason': 'end_turn'}}]
    ])
    if os.environ.get('STUB_ADD_FS_WRITE') == '1':
        chunks.append([{'id': 10003, 'jsonrpc': '2.0', 'method': 'fs/write_text_file',
                        'params': {'sessionId': session, 'path': '[SANERET]', 'content': '[SANERET]'}}])
    permission_count = 1 if omit_permission or forkert_tool else 2
    optagelse = {
        'oprindelse': os.environ.get('STUB_ORIGIN', 'enhed'),
        'maskinel': 'Jolla Phone 2026',
        'cpu_arkitektur': 'arm64',
        'agent_version': '3.2.9',
        'forventede_signaler': {
            'initializeResponded': 1,
            'sessionEstablished': 1,
            'configOptionResponded': 2,
            'permissionRequestReceived': permission_count,
            'promptResponded': 1,
            'roundEnded': 1,
            'agentMessageChunk': 1
        },
        'chunks': chunks
    }
    (appdata / 'funktion25-acp.json').write_text(json.dumps(optagelse, ensure_ascii=False), encoding='utf-8')
sys.exit(rc)
""")
    miljø = os.environ.copy()
    miljø.update({
        "PATH": str(binmappe) + os.pathsep + miljø["PATH"],
        "HOME": str(hjem),
        "SKRYNJA_ENHEDSROOT": str(enhed),
        "SKRYNJA_PROGRAM_DATA": str(appdata),
        "SKRYNJA_PROGRAM_BIN": str(binmappe / "harbour-skrynja-2"),
        "SKRYNJA_UFIL_STI": str(hjem / "funktion25-readonly.txt"),
        "SKRYNJA_STOP_SEKUNDER": "0",
        "SKRYNJA_RPM_NAME": RPM_NAVN,
        "SKRYNJA_RPM_SHA256": sha,
        "SKRYNJA_RUN_ID": "123456",
        "SKRYNJA_ARTEFAKT": "MIDLERTIDIG-funktion25-test-rpm",
        "STUB_RPM": str(rpm),
        "STUB_LOG": str(log),
        "STUB_ARTEFAKT": "MIDLERTIDIG-funktion25-test-rpm"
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
    return evaluering, proces.stdout


def terminal_bevis_fra_script(tekst):
    start = tekst.index("import datetime\n", tekst.index("python3 - <<'PY'"))
    end = tekst.index("\nPY\nEVAL_RC=", start)
    module = ast.parse(tekst[start:end])
    navne = {"gaa_med_session", "har_output", "terminal_bevis"}
    body = [node for node in module.body
            if isinstance(node, ast.FunctionDef) and node.name in navne]
    assert {node.name for node in body} == navne
    namespace = {}
    exec(compile(ast.Module(body=body, type_ignores=[]), str(SCRIPT), "exec"), namespace)
    return namespace["terminal_bevis"]


def hoved():
    if not SCRIPT.is_file():
        raise AssertionError("værktøjer/gennemfør_funktion25_enhedsprøve.sh mangler")
    subprocess.run(["bash", "-n", str(SCRIPT)], check=True)
    tekst = SCRIPT.read_text(encoding="utf-8")
    assert tekst.count("--selvtest-terminal") >= 3
    assert '"$PROGRAM_BIN" --selvtest ' not in tekst
    assert '"$PROGRAM_BIN" --selvtest\n' not in tekst
    assert "git push" not in tekst
    assert "tests/fixtures/acp_sessioner" not in tekst
    assert "UDSKIFT_MED" not in tekst
    assert "51967859755" in tekst
    assert "MIDLERTIDIG-funktion25-read-only-rpm" in tekst
    assert "harbour-skrynja-2-99.0.9-1.aarch64.rpm" in tekst
    assert "d93797c9a93291d485780b2b31a5e6e9649dc731db4ed1afb46391544a06a3f3" in tekst
    assert "exact_enhed" in tekst
    assert "maskinel_identitet" in tekst
    assert "ro.product.device" in tekst
    assert "JP2601" in tekst
    assert "mediatek,MT6858" in tekst
    assert "session/request_permission" in tekst
    assert "fs/write_text_file" in tekst

    fixture_sti = ROD / "tests/fixtures/acp_sessioner/jolla_phone_2026_funktion25_99009.json"
    fixture_raw = fixture_sti.read_bytes()
    assert hashlib.sha256(fixture_raw).hexdigest() == "1664a597ae9583ae6775ed1ace6fca02dc83fd999aa3f7aa91d5a691586235c0"
    fixture = json.loads(fixture_raw.decode("utf-8"))
    assert fixture["offline_resanering"]["kilde_fixture_sha256"] == "1edbf2a5deaf1415e7a3471d9b370011344638258a488a94eec876e5634f127c"
    terminal_bevis = terminal_bevis_fra_script(tekst)
    bevis_ok, bevis_aarsag = terminal_bevis(fixture)
    assert bevis_ok, bevis_aarsag
    negativ = json.loads(json.dumps(fixture))
    negativ["chunks"] = [[besked for besked in chunk
                          if besked.get("method") != "session/request_permission"]
                         for chunk in negativ["chunks"]]
    bevis_ok, _ = terminal_bevis(negativ)
    assert not bevis_ok

    with tempfile.TemporaryDirectory(prefix="funktion25-script-") as midlertidig:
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
        assert evaluering["release"] == "0.0.0-1"
        assert evaluering["maskinel"] == "Jolla Phone 2026 (Sailfish OS, aarch64)"
        assert evaluering["tilladelser"] == ["allow_once", "allow_once"]
        assert evaluering["terminal_completed"] is True
        assert evaluering["read_file_completed"] is True
        assert evaluering["fil_laest"] is True
        assert evaluering["output_foer_tilladelse"] is False
        assert evaluering["selvtest_foer"] is True
        assert evaluering["selvtest_efter"] is True
        assert evaluering["for_selvtest_exitkode"] == 0
        assert evaluering["efter_selvtest_exitkode"] == 0
        assert evaluering["acp_optagelse_valideret"] is True
        kald = log.read_text(encoding="utf-8")
        assert "gh run download 123456" in kald, kald
        assert "install-local" in kald, kald
        appkald = [linje for linje in kald.splitlines() if linje.startswith("app ")]
        assert appkald == [
            "app --selvtest-terminal",
            "app --selvtest-terminal --optag-acp",
            "app --selvtest-terminal"
        ], appkald

        sag = basis / "lokal"
        sag.mkdir()
        miljø, rpm, log = lav_sag(sag)
        proces = kør(SCRIPT, miljø, "--artefakt", str(rpm), "--udmappe", str(sag / "resultat"))
        assert proces.returncode == 0, proces.stdout
        assert læs_evaluering(sag / "resultat")["vurdering"] == "pass"
        assert "gh run download" not in log.read_text(encoding="utf-8")

        sag = basis / "checksum"
        sag.mkdir()
        miljø, rpm, log = lav_sag(sag)
        miljø["SKRYNJA_RPM_SHA256"] = "0" * 64
        proces = kør(SCRIPT, miljø, "--artefakt", str(rpm), "--udmappe", str(sag / "resultat"))
        assert proces.returncode != 0, proces.stdout
        assert "install-local" not in (log.read_text(encoding="utf-8") if log.exists() else "")

        for navn, variabel, felt in (
            ("uden-andet-permission", "STUB_OMIT_SECOND_PERMISSION", "acp_optagelse_valideret"),
            ("output-foer-tilladelse", "STUB_OUTPUT_BEFORE_PERMISSION", "acp_optagelse_valideret"),
            ("allow-always", "STUB_ALLOW_ALWAYS", "acp_optagelse_valideret"),
            ("forkert-tool", "STUB_WRONG_TOOL", "acp_optagelse_valideret"),
            ("klient-fs", "STUB_ADD_FS_WRITE", "acp_optagelse_valideret"),
            ("sandkasse", "STUB_ORIGIN", "acp_optagelse_valideret"),
        ):
            sag = basis / navn
            sag.mkdir()
            miljø, rpm, log = lav_sag(sag)
            miljø[variabel] = "sandkasse" if variabel == "STUB_ORIGIN" else "1"
            forvent_fail(SCRIPT, miljø, sag, felt)

        sag = basis / "app-identitet-uoverensstemmelse"
        sag.mkdir()
        miljø, rpm, log = lav_sag(sag)
        miljø["STUB_WRONG_IDENTITY"] = "1"
        forvent_fail(SCRIPT, miljø, sag, "exact_enhed")

        sag = basis / "hemmelig-respons"
        sag.mkdir()
        miljø, rpm, log = lav_sag(sag)
        miljø["STUB_SECRET_RESPONSE"] = "1"
        evaluering, output = forvent_fail(SCRIPT, miljø, sag, "hemmelighedsfri")
        assert "ghp_" + "A" * 32 not in output
        assert "ghp_" + "A" * 32 not in (sag / "resultat/evaluering.json").read_text(encoding="utf-8")

        sag = basis / "pre-fejl"
        sag.mkdir()
        miljø, rpm, log = lav_sag(sag)
        miljø["STUB_PRE_RC"] = "1"
        evaluering, _ = forvent_fail(SCRIPT, miljø, sag, "selvtest_foer")
        assert "--optag-acp" not in log.read_text(encoding="utf-8")

        sag = basis / "post-fejl"
        sag.mkdir()
        miljø, rpm, log = lav_sag(sag)
        miljø["STUB_POST_RC"] = "1"
        forvent_fail(SCRIPT, miljø, sag, "selvtest_efter")
        assert "--optag-acp" in log.read_text(encoding="utf-8")

        sag = basis / "forkert-enhed"
        sag.mkdir()
        miljø, rpm, log = lav_sag(sag)
        (sag / "enhed/proc/device-tree/model").write_text("Anden Telefon\n", encoding="utf-8")
        proces = kør(SCRIPT, miljø, "--artefakt", str(rpm), "--udmappe", str(sag / "resultat"))
        assert proces.returncode != 0, proces.stdout
        assert "install-local" not in (log.read_text(encoding="utf-8") if log.exists() else "")

        sag = basis / "generisk-mt6858"
        sag.mkdir()
        miljø, rpm, log = lav_sag(sag)
        for sti in (sag / "enhed/getprop").iterdir():
            sti.write_text("\n", encoding="utf-8")
        proces = kør(SCRIPT, miljø, "--artefakt", str(rpm), "--udmappe", str(sag / "resultat"))
        assert proces.returncode != 0, proces.stdout
        assert "install-local" not in (log.read_text(encoding="utf-8") if log.exists() else "")

        for navn, relativ_sti, vaerdi in (
            ("forkert-brand", "getprop/ro.product.brand", "Anden"),
            ("forkert-device", "getprop/ro.product.device", "JP2602"),
            ("forkert-manufacturer", "getprop/ro.product.manufacturer", "Anden"),
            ("forkert-product-model", "getprop/ro.product.model", "JP2602"),
            ("forkert-hardware", "getprop/ro.hardware", "mt6857"),
            ("forkert-compatible", "proc/device-tree/compatible", "mediatek,MT6857"),
        ):
            sag = basis / navn
            sag.mkdir()
            miljø, rpm, log = lav_sag(sag)
            (sag / "enhed" / relativ_sti).write_text(vaerdi + "\n", encoding="utf-8")
            proces = kør(SCRIPT, miljø, "--artefakt", str(rpm), "--udmappe", str(sag / "resultat"))
            assert proces.returncode != 0, navn + ": " + proces.stdout
            assert "install-local" not in (log.read_text(encoding="utf-8") if log.exists() else ""), navn

    print("FUNKTION25_ENHEDSAUTOMATISERING_OK")


if __name__ == "__main__":
    try:
        hoved()
    except Exception as fejl:
        print("FUNKTION25_ENHEDSAUTOMATISERING_FEJL: %s" % fejl, file=sys.stderr)
        sys.exit(1)
