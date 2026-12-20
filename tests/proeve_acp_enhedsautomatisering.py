#!/usr/bin/env python3
import hashlib
import json
import os
import shutil
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "værktøjer" / "gennemfør_acp_enhedsoptagelse.sh"


def executable(path, content):
    path.write_text(content, encoding="utf-8")
    path.chmod(0o755)


def run(command, env, cwd=ROOT):
    return subprocess.run(command, cwd=cwd, env=env, text=True,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE)


def make_case(parent, name, origin="enhed", secret=False):
    case = parent / name
    bin_dir = case / "bin"
    home = case / "home"
    app_data = case / "app-data"
    state = case / "state"
    for directory in (bin_dir, home, app_data, state):
        directory.mkdir(parents=True, exist_ok=True)
    rpm = case / "harbour-skrynja-2-99.0.0-1.aarch64.rpm"
    rpm.write_bytes(("test-rpm-" + name).encode("utf-8"))
    digest = hashlib.sha256(rpm.read_bytes()).hexdigest()
    fixture = json.loads((ROOT / "tests/fixtures/acp_sessioner/syntetisk_runde.json").read_text(encoding="utf-8"))
    fixture["oprindelse"] = origin
    fixture["maskinel"] = "Jolla Phone 2026" if origin == "enhed" else "ikke en enhedsoptagelse"
    fixture["cpu_arkitektur"] = "arm64"
    if secret:
        fixture["beskrivelse"] = "ghp_" + "A" * 32
    fixture_path = case / "fixture.json"
    fixture_path.write_text(json.dumps(fixture, ensure_ascii=False), encoding="utf-8")
    log = case / "kald.log"
    app = case / "harbour-skrynja-2"
    executable(app, """#!/usr/bin/env python3
import json
import os
from pathlib import Path
import sys
with open(os.environ['STUB_LOG'], 'a', encoding='utf-8') as log:
    log.write('app ' + ' '.join(sys.argv[1:]) + '\\n')
data = json.loads(Path(os.environ['STUB_FIXTURE']).read_text(encoding='utf-8'))
origin = os.environ.get('STUB_OPRINDELSE', 'enhed')
data['oprindelse'] = origin
data['maskinel'] = 'Jolla Phone 2026' if origin == 'enhed' else 'ikke en enhedsoptagelse'
app_data = Path(os.environ['STUB_APP_DATA'])
app_data.mkdir(parents=True, exist_ok=True)
(app_data / 'selvtest-verdict.json').write_text(json.dumps({'resultat': 'pass', 'acp_optagelse_skrevet': True}), encoding='utf-8')
(app_data / 'acp_enhedsoptagelse.json').write_text(json.dumps(data, ensure_ascii=False), encoding='utf-8')
""")
    executable(bin_dir / "gh", """#!/usr/bin/env python3
import os
from pathlib import Path
import shutil
import sys
with open(os.environ['STUB_LOG'], 'a', encoding='utf-8') as log:
    log.write('gh ' + ' '.join(sys.argv[1:]) + '\\n')
args = sys.argv[1:]
out = Path(args[args.index('--dir') + 1])
out.mkdir(parents=True, exist_ok=True)
shutil.copyfile(os.environ['STUB_RPM'], out / Path(os.environ['STUB_RPM']).name)
""")
    executable(bin_dir / "rpm", """#!/usr/bin/env python3
import os
from pathlib import Path
import sys
if sys.argv[1] == '-qpl':
    print('/usr/bin/harbour-skrynja-2')
    print('/usr/share/icons/hicolor/86x86/apps/harbour-skrynja-2.png')
    sys.exit(0)
if sys.argv[1] == '-q':
    sys.exit(0 if (Path(os.environ['STUB_STATE']) / 'installeret').exists() else 1)
sys.exit(2)
""")
    executable(bin_dir / "devel-su", """#!/usr/bin/env python3
import os
from pathlib import Path
import sys
with open(os.environ['STUB_LOG'], 'a', encoding='utf-8') as log:
    log.write('devel-su ' + ' '.join(sys.argv[1:]) + '\\n')
(Path(os.environ['STUB_STATE']) / 'installeret').touch()
""")
    env = os.environ.copy()
    env.update({
        "PATH": str(bin_dir) + os.pathsep + env["PATH"],
        "HOME": str(home),
        "SKRYNJA_APP_BIN": str(app),
        "SKRYNJA_APP_DATA": str(app_data),
        "SKRYNJA_RUN_ID": "12345",
        "SKRYNJA_RPM_SHA256": digest,
        "SKRYNJA_RPM_NAME": rpm.name,
        "STUB_RPM": str(rpm),
        "STUB_FIXTURE": str(fixture_path),
        "STUB_STATE": str(state),
        "STUB_LOG": str(log),
        "STUB_APP_DATA": str(app_data),
        "STUB_OPRINDELSE": origin,
    })
    return case, env, rpm, digest, log


def standalone(case):
    directory = case / "isoleret"
    directory.mkdir()
    target = directory / "gennemfør_acp_enhedsoptagelse.sh"
    shutil.copyfile(SCRIPT, target)
    target.chmod(0o755)
    return target


def assert_success(result, label):
    if result.returncode != 0:
        raise AssertionError(label + " fejlede\nSTDOUT:\n" + result.stdout + "\nSTDERR:\n" + result.stderr)


def main():
    syntax = subprocess.run(["bash", "-n", str(SCRIPT)], text=True,
                            stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    assert_success(syntax, "bash -n")
    script_text = SCRIPT.read_text(encoding="utf-8")
    for required in ("DEFAULT_RUN_ID", "DEFAULT_EXPECTED_SHA", "DEFAULT_RPM_NAME", "50644665552", "harbour-skrynja-2-99.0.2-1.aarch64.rpm", "5b1e7bc4f206ef08dc95d8064be91debc7eaa1449e8eb8d9f1ae668bfe961834"):
        if required not in script_text:
            raise AssertionError("manglende indbygget standardmetadata: " + required)
    for forbidden in ("SKRYNJA_MANIFEST", "tjek_acp_enhedsoptagelser.py", "ROOT="):
        if forbidden in script_text:
            raise AssertionError("scriptet er ikke selvstændigt: " + forbidden)
    with tempfile.TemporaryDirectory(prefix="skrynja-acp-automatisering-") as temporary:
        parent = Path(temporary)
        case, env, rpm, digest, log = make_case(parent, "standard")
        script = standalone(case)
        result = run(["bash", str(script)], env, cwd=script.parent)
        assert_success(result, "standardforløb")
        output = Path(env["HOME"]) / "acp_enhedsoptagelse.json"
        if not output.is_file():
            raise AssertionError("standardforløbet skrev ikke udfilen")
        fixture = json.loads(output.read_text(encoding="utf-8"))
        if fixture.get("oprindelse") != "enhed" or fixture.get("maskinel") != "Jolla Phone 2026":
            raise AssertionError("standardforløbet ændrede enhedsmetadata")
        calls = log.read_text(encoding="utf-8")
        if "run download 12345" not in calls or "--selvtest --optag-acp" not in calls or "devel-su pkcon install-local" not in calls:
            raise AssertionError("standardforløbet udførte ikke hele kæden: " + calls)
        local_output = case / "lokal.json"
        before = log.read_text(encoding="utf-8")
        result = run(["bash", str(script), "--artefakt", str(rpm), "--udfil", str(local_output)], env, cwd=script.parent)
        assert_success(result, "lokal artefakttilstand")
        if not local_output.is_file():
            raise AssertionError("lokal artefakttilstand skrev ikke udfilen")
        after = log.read_text(encoding="utf-8")
        if after.count("gh run download") != before.count("gh run download"):
            raise AssertionError("lokal artefakttilstand kaldte gh")
        mismatch_output = case / "forkert-checksum.json"
        result = run(["bash", str(script), "--artefakt", str(rpm), "--udfil", str(mismatch_output), "--sha256", "0" * 64], env, cwd=script.parent)
        if result.returncode == 0 or mismatch_output.exists():
            raise AssertionError("checksummis-match blev ikke afvist")
        bad_case, bad_env, bad_rpm, bad_digest, _ = make_case(parent, "forkert-oprindelse", "sandkasse")
        bad_script = standalone(bad_case)
        bad_output = bad_case / "afvist.json"
        result = run(["bash", str(bad_script), "--artefakt", str(bad_rpm), "--udfil", str(bad_output), "--sha256", bad_digest], bad_env, cwd=bad_script.parent)
        if result.returncode == 0 or bad_output.exists():
            raise AssertionError("forkert fixtureoprindelse blev ikke afvist")
        if "sandkasse" not in result.stderr or "arm64" not in result.stderr:
            raise AssertionError("afvisningen mangler diagnostiske metadata: " + result.stderr)
        secret_case, secret_env, secret_rpm, secret_digest, _ = make_case(parent, "hemmelighed", secret=True)
        secret_script = standalone(secret_case)
        secret_output = secret_case / "afvist-hemmelighed.json"
        result = run(["bash", str(secret_script), "--artefakt", str(secret_rpm), "--udfil", str(secret_output), "--sha256", secret_digest], secret_env, cwd=secret_script.parent)
        if result.returncode == 0 or secret_output.exists():
            raise AssertionError("hemmelighedslignende fixture blev ikke afvist")
    print("ACP_ENHEDSAUTOMATISERING_OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
