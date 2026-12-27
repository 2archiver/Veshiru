#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Veshiru Emulator Project
# SPDX-License-Identifier: GPL-3.0-or-later

"""Times two builds of the test program against each other, on one machine.

The tests run Veshiru's own code without a game: shader translation, texture decoding, the CPU
recompiler, the buffer and texture caches. The two programs take turns, so a machine that slows
down slows both, and each test counts with its fastest run. This says whether a profile helps that
code. It does not say what a game gains.

    python3 tools/pgo/compare_builds.py old/tests.exe new/tests.exe --rounds 7
"""

import argparse
import math
import os
import subprocess
import sys
import xml.etree.ElementTree as ElementTree

GROUPS = ("[video_core]", "[shader]", "[a64]", "[jit]", "[core]", "[common]", "[audio_core]", "[nvn]")


def run(program, group):
    result = subprocess.run([program, group, "--reporter", "xml", "--durations", "yes"],
                            cwd=os.path.dirname(program), capture_output=True)
    times = {}
    try:
        root = ElementTree.fromstring(result.stdout)
    except ElementTree.ParseError:
        return times
    for case in root.iter("TestCase"):
        outcome = case.find("OverallResult")
        if outcome is not None and outcome.get("success") == "true":
            times[case.get("name")] = float(outcome.get("durationInSeconds"))
    return times


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("old")
    parser.add_argument("new")
    parser.add_argument("--rounds", type=int, default=7)
    parser.add_argument("--shortest-ms", type=float, default=3.0,
                        help="leave out tests too short to time")
    args = parser.parse_args()
    args.old, args.new = os.path.abspath(args.old), os.path.abspath(args.new)

    lines = []
    logs = []
    for group in GROUPS:
        best = ({}, {})
        for number in range(args.rounds):
            order = ((0, args.old), (1, args.new))
            for side, program in order if number % 2 == 0 else reversed(order):
                for name, seconds in run(program, group).items():
                    best[side][name] = min(seconds, best[side].get(name, seconds))
        common = [n for n in best[0] if n in best[1] and best[0][n] * 1000 >= args.shortest_ms]
        if not common:
            lines.append(f"{group}: nothing long enough to time")
            continue
        ratios = {n: best[0][n] / best[1][n] for n in common}
        mean = math.exp(sum(math.log(r) for r in ratios.values()) / len(ratios))
        before, after = (sum(b[n] for n in common) * 1000 for b in best)
        logs += [math.log(r) for r in ratios.values()]
        lines.append(f"{group}: {len(common)} tests, {before:.0f} -> {after:.0f} ms, "
                     f"average test {100 * (mean - 1):+.1f}% speed")
        for name in sorted(ratios, key=ratios.get)[:3] + sorted(ratios, key=ratios.get)[-3:]:
            lines.append(f"    {100 * (ratios[name] - 1):+6.1f}%  {best[0][name] * 1000:8.1f} ms  "
                         f"{name[:90]}")
    if not logs:
        sys.exit("neither program ran a test")
    mean = math.exp(sum(logs) / len(logs))
    print("\n".join(lines))
    print(f"All {len(logs)} tests: average {100 * (mean - 1):+.1f}% speed with the new build")


if __name__ == "__main__":
    main()
