#!/usr/bin/env python3
"""Make the files of a release for Options > Check for updates on the PS Vita.

  scripts/make_update.py package.vpk <build number> <out folder>

Takes the game's files out of the package (not sce_sys/, the icon and the
title: changing those needs a new installation) and writes update.txt, their
list. The format is explained in OpenClaw/Engine/Update/UpdateCore.h.
"""
import hashlib
import pathlib
import re
import sys
import zipfile


def main():
    if len(sys.argv) != 4 or not re.fullmatch(r"[1-9][0-9]*", sys.argv[2]):
        sys.exit(__doc__)
    package, build, out = sys.argv[1], sys.argv[2], pathlib.Path(sys.argv[3])
    out.mkdir(parents=True, exist_ok=True)
    lines = ["captain-claw-update 1", "build " + build]
    seen = set()
    with zipfile.ZipFile(package) as vpk:
        for name in sorted(vpk.namelist()):
            if name.endswith("/") or name.startswith("sce_sys/"):
                continue
            # (the game refuses any other name)
            if not re.fullmatch(r"[A-Za-z0-9_-][A-Za-z0-9._-]*(/[A-Za-z0-9_-][A-Za-z0-9._-]*)*", name):
                sys.exit("make_update: cannot use the name " + name)
            asset = name.replace("/", "_")   # a release has no folders
            if asset in seen or asset == "update.txt":
                sys.exit("make_update: two files called " + asset)
            seen.add(asset)
            content = vpk.read(name)
            (out / asset).write_bytes(content)
            lines.append(f"file {hashlib.sha256(content).hexdigest()} {len(content)} {name} {asset}")
    if "eboot.bin" not in seen:
        sys.exit("make_update: no eboot.bin, not a Vita package")
    (out / "update.txt").write_text("\n".join(lines + ["end"]) + "\n", newline="\n")
    print(f"build {build}: {len(seen)} files in {out}")


if __name__ == "__main__":
    main()
