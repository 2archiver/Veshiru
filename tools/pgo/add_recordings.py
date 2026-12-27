#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
# SPDX-License-Identifier: GPL-3.0-or-later

r"""Adds performance recordings to the profile the PGO build is optimized with.

A recording is the zip that Settings > Testing > Performance Recording leaves on the desktop
(src/veshiru/testing/profile_recording.h). One command takes any number of them:

    python3 tools/pgo/add_recordings.py veshiru-recording-*.zip

It checks what each one says about itself, reads its counters, gives every recording the same say
however long it was, and all of them together twice the say of the profile that is there already
(--share), writes veshiru-windows.profdata and prints what changed. Commit that file; a release
build picks it up.

--names-only rewrites the names of the profile that is there and adds nothing. A file-local function
is stored under its source path, and one in an anonymous namespace also under a hash of that path, so
a profile from another checkout matches nothing until both name the checkout the release is built in.

Needs the llvm-profdata of the LLVM that tools/windows/install-llvm.ps1 pins (LLVM_ROOT, PATH or
--llvm-profdata) and Python's xxhash module.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

REPOSITORY = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
# Where GitHub's Windows runners build the release: what its functions' names hold.
RELEASE_CHECKOUT = "D:\\a\\Veshiru\\Veshiru\\"
SOURCE_ROOTS = ("src\\", "externals\\", "build\\", ".cache\\")
ANONYMOUS = re.compile(r"\?A0x([0-9A-F]{1,8})@")
FINAL, PARTIALS = "veshiru.profraw", ("partial-0.profraw", "partial-1.profraw")
MAX_PROFILE = 1 << 30


def run(*args, check=True):
    return subprocess.run(args, check=check, capture_output=True, text=True, errors="replace")


def total_count(profdata, path):
    for line in run(profdata, "show", path).stdout.splitlines():
        if line.startswith("Total count:"):
            return int(line.split(":")[1])
    sys.exit(f"{path}: llvm-profdata shows no counts")


def release_name(name):
    import xxhash

    path, sep, symbol = name.partition(";")
    if not sep:
        return name
    path = path.replace("/", "\\")
    starts = [path.find("\\" + root) + 1 for root in SOURCE_ROOTS if "\\" + root in path]
    if starts:
        path = path[min(starts):]
    elif not path.startswith(SOURCE_ROOTS):
        return name
    path = RELEASE_CHECKOUT + path
    tag = "%X" % (xxhash.xxh3_64_intdigest(path.encode()) & 0xFFFFFFFF)
    return path + ";" + ANONYMOUS.sub(f"?A0x{tag}@", symbol)


def normalize(profdata, source, target):
    """Writes `source` with every function under the name the release build gives it."""
    lines = run(profdata, "show", "--all-functions", source).stdout.splitlines()
    names = [l[2:-1] for l in lines if l.startswith("  ") and l[2:3] != " " and l.endswith(":")]
    renamed = {n: release_name(n) for n in names}
    # llvm-profdata's remapping file separates the two names with a space.
    changed = [(a, b) for a, b in renamed.items() if a != b and " " not in a + b]
    mapping = target + ".names"
    with open(mapping, "w", encoding="utf-8", newline="\n") as f:
        f.writelines(f"{a} {b}\n" for a, b in changed)
    run(profdata, "merge", "--instr", f"--remapping-file={mapping}", "-o", target, source)
    os.remove(mapping)
    return len(changed)


def read_recording(profdata, path, work):
    """Returns the recording's info and its profile, or exits with what is wrong with it."""
    with zipfile.ZipFile(path) as archive:
        entries = {e.filename: e for e in archive.infolist()}
        if "recording.json" not in entries:
            sys.exit(f"{path}: not a performance recording (no recording.json)")
        info = json.loads(archive.read("recording.json"))
        partials = sorted(PARTIALS, key=lambda n: n != info.get("newest_partial"))
        for name in (FINAL, *partials):
            entry = entries.get(name)
            if not entry or not 0 < entry.file_size <= MAX_PROFILE:
                continue
            raw = os.path.join(work, "raw.profraw")
            with archive.open(entry) as source, open(raw, "wb") as target:
                shutil.copyfileobj(source, target)
            out = os.path.join(work, f"{len(os.listdir(work))}.profdata")
            result = run(profdata, "merge", "-o", out, raw, check=False)
            os.remove(raw)
            if result.returncode == 0:
                info["file"] = name
                return info, out
            print(f"{path}: {name} is incomplete, trying the one before it")
    sys.exit(f"{path}: no counters in it can be read")


def describe(path, info):
    commit = str(info.get("commit", ""))
    if not re.fullmatch(r"[0-9a-f]{7,40}", commit):
        sys.exit(f"{path}: it names no commit")
    print(f"{os.path.basename(path)}: Veshiru {info.get('version')} ({commit[:10]}), {info['file']}")
    for game in info.get("games", []):
        print(f"  {game.get('name')} [{game.get('title_id')}]: {int(game.get('seconds', 0)) // 60} min")
    git = ("git", "-C", REPOSITORY)
    if run(*git, "merge-base", "--is-ancestor", commit, "HEAD", check=False).returncode != 0:
        print("  warning: that commit is not part of this branch")
        return
    changed = run(*git, "diff", "--name-only", commit, "HEAD", "--", "src").stdout.split()
    print(f"  {len(changed)} source files changed since; functions that changed lose their counts")


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("recordings", nargs="*")
    parser.add_argument("--profile", default=os.path.join(REPOSITORY, "veshiru-windows.profdata"))
    parser.add_argument("--share", type=float, default=2.0,
                        help="say of all recordings together, against 1 for the present profile")
    parser.add_argument("--replace", action="store_true", help="leave the present profile out")
    parser.add_argument("--names-only", action="store_true")
    parser.add_argument("--llvm-profdata", default="")
    args = parser.parse_args()
    if not args.recordings and not args.names_only:
        parser.error("name at least one recording")

    profdata = args.llvm_profdata
    if not profdata and os.environ.get("LLVM_ROOT"):
        profdata = shutil.which(os.path.join(os.environ["LLVM_ROOT"], "bin", "llvm-profdata")) or ""
    profdata = profdata or shutil.which("llvm-profdata")
    if not profdata:
        parser.error("no llvm-profdata: set LLVM_ROOT or pass --llvm-profdata")

    with tempfile.TemporaryDirectory() as work:
        present = os.path.join(work, "present.profdata")
        inputs = []
        if not args.replace:
            print(f"present profile: {normalize(profdata, args.profile, present)} names corrected")
            inputs.append((1, present))
        volume = total_count(profdata, present) if inputs else 0
        recordings = []
        for path in args.recordings:
            info, profile = read_recording(profdata, path, work)
            describe(path, info)
            named = profile + ".named"
            normalize(profdata, profile, named)
            recordings.append((total_count(profdata, named), named))
        if recordings:
            most = max(count for count, _ in recordings)
            goal = args.share * volume / len(recordings) if volume else most
            for count, profile in recordings:
                if count == 0:
                    sys.exit("a recording holds no counts at all")
                inputs.append((max(1, round(goal / count)), profile))
        out = os.path.join(work, "out.profdata")
        run(profdata, "merge", "--instr", "-o", out,
            *(f"-weighted-input={weight},{profile}" for weight, profile in inputs))
        if os.path.exists(present) and recordings:
            print(run(profdata, "overlap", present, out).stdout)
        print(run(profdata, "show", out).stdout)
        shutil.copyfile(out, args.profile)
    print(f"wrote {args.profile} ({os.path.getsize(args.profile) / 1048576:.1f} MiB)")


if __name__ == "__main__":
    main()
