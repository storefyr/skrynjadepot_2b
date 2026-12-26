#!/usr/bin/env python3
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile


def main():
    parser = argparse.ArgumentParser(description="Byg og kør Skrynjaprogram_2bs ACP-dialektprøve uden GUI.")
    parser.add_argument("--agent", help="Absolut sti til vibe-acp; standard er PATH-opslag.")
    parser.add_argument("--kun-genoptagelse", action="store_true",
                        help="Kør initialize → session/new → session/load uden prompt.")
    parser.add_argument("--selvtest-skaermbillede-med-edit", action="store_true",
                        help="Kør PNG → præcis edit → allow_once → verificeret fil → end_turn med streng policy.")
    parser.add_argument("--selvtest-terminal", action="store_true",
                        help="Kør read-only bash/read_file med to korrelerede allow_once og end_turn.")
    args = parser.parse_args()
    valgte = sum(bool(v) for v in (args.kun_genoptagelse,
                                  args.selvtest_skaermbillede_med_edit,
                                  args.selvtest_terminal))
    if valgte > 1:
        parser.error("Genoptagelse, skærmbillede og terminal kan ikke kombineres")
    root = Path(__file__).resolve().parents[1]
    agent = args.agent or shutil.which("vibe-acp")
    if not agent:
        print("ACP_DIALEKT_FEJL: vibe-acp blev ikke fundet", file=sys.stderr)
        return 2
    agent = str(Path(agent).resolve())
    if not Path(agent).is_file():
        print("ACP_DIALEKT_FEJL: agentstien findes ikke", file=sys.stderr)
        return 2
    if not os.environ.get("MISTRAL_API_KEY"):
        print("ACP_DIALEKT_FEJL: MISTRAL_API_KEY mangler i kørselsmiljøet", file=sys.stderr)
        return 2
    qmake = shutil.which("qmake")
    make = shutil.which("make")
    if not qmake or not make:
        print("ACP_DIALEKT_FEJL: qmake og make skal være installeret", file=sys.stderr)
        return 2
    if not Path("/tmp").is_dir():
        print("ACP_DIALEKT_FEJL: /tmp findes ikke", file=sys.stderr)
        return 2
    try:
        with tempfile.TemporaryDirectory(prefix="skrynja-acp-dialekt-", dir="/tmp") as build:
            build_path = Path(build)
            home = build_path / "hjem"
            home.mkdir()
            env = os.environ.copy()
            env.update({
                "HOME": str(home),
                "VIBE_HOME": str(home / "vibe"),
                "XDG_CONFIG_HOME": str(home / "config"),
                "XDG_DATA_HOME": str(home / "data"),
                "XDG_CACHE_HOME": str(home / "cache"),
            })
            version = subprocess.run([agent, "--version"], check=False, stdout=subprocess.PIPE,
                                     stderr=subprocess.STDOUT, text=True, env=env)
            if version.returncode != 0:
                print("ACP_DIALEKT_FEJL: agentens version kunne ikke aflæses", file=sys.stderr)
                return version.returncode
            print(version.stdout.strip().splitlines()[0])
            subprocess.run([qmake, str(root / "tests" / "acp_dialektprøve.pro")],
                           cwd=build, env=env, check=True)
            subprocess.run([make, "-j2"], cwd=build, env=env, check=True)
            binary = build_path / "acp_dialektprøve"
            command = [str(binary), agent]
            if args.kun_genoptagelse:
                command.append("--kun-genoptagelse")
            if args.selvtest_skaermbillede_med_edit:
                command.append("--selvtest-skaermbillede-med-edit")
            if args.selvtest_terminal:
                command.append("--selvtest-terminal")
            result = subprocess.run(command, cwd=build, env=env, check=False)
            return result.returncode
    except subprocess.CalledProcessError as error:
        print("ACP_DIALEKT_FEJL: byggetrin fejlede", file=sys.stderr)
        return error.returncode or 1


if __name__ == "__main__":
    sys.exit(main())
