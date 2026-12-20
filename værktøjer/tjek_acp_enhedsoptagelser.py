#!/usr/bin/env python3
import argparse
import json
from pathlib import Path
import re
import sys

KRÆVEDE_SIGNALER = (
    "sessionEstablished",
    "permissionRequestReceived",
    "promptResponded",
    "roundEnded",
)
HEMMELIGE_MØNSTRE = (
    re.compile(r"ghp_[A-Za-z0-9]{20,}"),
    re.compile(r"gho_[A-Za-z0-9]{20,}"),
    re.compile(r"sk-[A-Za-z0-9]{20,}"),
    re.compile(r"Bearer\s+[A-Za-z0-9._-]+", re.I),
    re.compile(r"BEGIN [A-Z ]*PRIVATE KEY"),
)


def main():
    parser = argparse.ArgumentParser(description="Kræv saneret ACP-dækning fra Jolla Phone 2026.")
    parser.add_argument("--fixtures-mappe")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    mappe = Path(args.fixtures_mappe) if args.fixtures_mappe else root / "tests" / "fixtures" / "acp_sessioner"
    fejl = []
    godkendte = []
    filer = sorted(mappe.glob("*.json")) if mappe.is_dir() else []
    for sti in filer:
        raw = sti.read_text(encoding="utf-8")
        if any(mønster.search(raw) for mønster in HEMMELIGE_MØNSTRE):
            fejl.append(sti.name + ": hemmelighedslignende indhold")
            continue
        try:
            fixture = json.loads(raw)
        except ValueError:
            fejl.append(sti.name + ": ugyldig JSON")
            continue
        if fixture.get("oprindelse") not in ("syntetisk", "sandkasse", "enhed"):
            fejl.append(sti.name + ": manglende gyldig oprindelse")
            continue
        if not fixture.get("chunks"):
            fejl.append(sti.name + ": ingen chunks")
            continue
        if fixture.get("oprindelse") != "enhed":
            continue
        if fixture.get("maskinel") != "Jolla Phone 2026":
            fejl.append(sti.name + ": forkert maskinel")
            continue
        signaler = fixture.get("forventede_signaler", {})
        mangler = [signal for signal in KRÆVEDE_SIGNALER if signaler.get(signal, 0) < 1]
        if mangler:
            fejl.append(sti.name + ": mangler " + ", ".join(mangler))
            continue
        godkendte.append(sti.name)
    if fejl:
        for tekst in fejl:
            print("ACP_ENHEDSDÆKNING_FEJL: " + tekst, file=sys.stderr)
        return 1
    if not godkendte:
        print("ACP_ENHEDSDÆKNING_FEJL: ingen sanerede optagelser fra Jolla Phone 2026 dokumenterer sessionEstablished, permissionRequestReceived, promptResponded og roundEnded", file=sys.stderr)
        return 1
    print("ACP_ENHEDSDÆKNING_OK filer=" + ",".join(godkendte))
    return 0


if __name__ == "__main__":
    sys.exit(main())
