"""Writes the Challenge Series' targets (config/challenge-series.toml).

Drives every challenge with challengecheck (the player's car on autopilot,
several side by side) and sets each target from what the AI managed, by the
shares below: how the original game's own challenges stand to the same AI
(docs/port/challenge-series.md).

  python tools/challenge_targets.py <challengecheck> <game folder> [--check]

--check writes nothing: it lists the targets that differ and the runs that
are no fair measure (not finished; a knock in a Perfect Lap).
"""

import math
import os
import re
import subprocess
import sys

CONFIG = "config/challenge-series.toml"
JOBS = 8
# By level 1, 2, 3: the target as a share of the AI's time or speed.
SHARES = {
    "TimedLap": (1.06, 1.00, 0.96),
    "PerfectLap": (1.08, 1.04, 1.00),
    "Speed": (0.85, 0.92, 1.00),
    "SpeedSprint": (0.95, 0.98, 1.00),
}
LINE = re.compile(
    r"^(\S+?)-(\d)/(\d)\s+(\S+) .*?target\s+([\d.]+): (done|DNF)\s+([\d.]+) s,.*hold\s+([\d.]+), "
    r"finish\s+([\d.]+), .*, (\w+)"
)


def target(kind, level, time, hold, finish):
    share = SHARES[kind][level - 1]
    if kind in ("TimedLap", "PerfectLap"):
        return float(round(time * share))  # whole seconds: the HUD shows them best
    return float(math.floor((hold if kind == "Speed" else finish) * share))  # whole mph


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    tool, game = os.path.abspath(sys.argv[1]), sys.argv[2]
    check = "--check" in sys.argv
    runs = [
        subprocess.Popen(
            [tool, game, "--file", CONFIG, "--part", f"{i + 1}/{JOBS}"],
            stdout=subprocess.PIPE,
            stderr=subprocess.DEVNULL,
            text=True,
        )
        for i in range(JOBS)
    ]
    targets, unfair, changed = {}, 0, 0
    for run in runs:
        for line in run.communicate()[0].splitlines():
            m = LINE.match(line)
            if not m:
                sys.exit("not understood: " + line)
            name, level, n, kind, old, done, time, hold, finish, clean = m.groups()
            new = target(kind, int(level), float(time), float(hold), float(finish))
            targets[f"{name}-{level}", int(n)] = new
            if done != "done" or (kind == "PerfectLap" and clean != "clean"):
                print("unfair:", line)
                unfair += 1
            if new != float(old):
                changed += 1
                print(f"{name}-{level}/{n}: {old} -> {new:g}")
    text = open(CONFIG, encoding="utf-8", newline="").read()
    series, n, out = None, 0, []
    for line in text.split("\n"):
        if m := re.match(r'id\s*=\s*"([^"]+)"', line):
            series, n = m[1], 0
        if line.startswith("[[series.challenge]]"):
            n += 1
        if m := re.match(r"(target\s*=\s*)", line):
            line = m[1] + f"{targets[series, n]:g}"
        out.append(line)
    if not check:
        open(CONFIG, "w", encoding="utf-8", newline="").write("\n".join(out))
    print(f"{len(targets)} challenges, {changed} targets changed, {unfair} unfair runs")
    return 1 if unfair or (check and changed) else 0


if __name__ == "__main__":
    sys.exit(main())
