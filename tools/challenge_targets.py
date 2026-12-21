"""Writes the Challenge Series' targets (config/challenge-series.toml).

Drives every challenge with challengecheck (the player's car on autopilot,
several side by side) and sets each target from what the AI managed, by the
shares below: how the original game's own challenges stand to the same AI
(docs/port/challenge-series.md).

  python tools/challenge_targets.py <challengecheck> <game folder> [--check]

--check writes nothing: it lists the targets that differ and the runs that
are no fair measure (not finished; a knock in a Perfect Lap; a Show Off that
asks no more than the one before).
"""

import math
import os
import re
import subprocess
import sys

CONFIG = "config/challenge-series.toml"
JOBS = 8
# Easy, normal, hard (a kind's series 1, 2, 3).
# A time trial's and a perfect lap's target as a share of the AI's time.
SHARES = {"TimedLap": (1.06, 0.98, 0.92), "PerfectLap": (1.08, 1.02, 0.96)}
# A sprint's, from the AI's finish speed (0) to the best found with the
# nitrous kept for the end (1); the easy one a share of the AI's.
SPRINT_EASY, SPRINT = 0.93, (None, 0.5, 0.8)
# A speed challenge's: a share of what the AI holds; the hard one part of the
# way from there to its average speed, and never less than a little more.
HOLD_EASY, HOLD_HARD, HOLD_HARD_LEAST = 0.85, 0.2, 1.04
LINE = re.compile(
    r"^(\S+?)-(\d)/(\d)\s+(\S+) .*?target\s+([\d.]+): (done|DNF)\s+([\d.]+) s,\s+(\d+) m, "
    r"hold\s+([\d.]+), finish\s+([\d.]+), .*best\s+([\d.]+) mph, (\w+)"
)
# Show Off: the AI does no stunts. Its targets are set by hand; what they ask
# (over the car's multiplier) must rise from each to the next.
SHOW_OFF = re.compile(r"^(\S+)/(\d)\s+ShowOff .*?target\s+(\d+): (done|DNF)\s+multiplier [\d.]+, asks\s+(\d+), "
                      r"(\d+) zones, AI (\d+)")
SHOW_OFF_OVER_AI = 1.25  # speed alone scores: a target is at least this much over the AI's


def target(kind, level, time, length, hold, finish, best):
    if kind in SHARES:
        return float(round(time * SHARES[kind][level - 1]))  # whole seconds: the HUD shows them best
    if kind == "SpeedSprint":
        mph = finish * SPRINT_EASY if level == 1 else finish + (best - finish) * SPRINT[level - 1]
    elif level < 3:
        mph = hold * (HOLD_EASY if level == 1 else 1.0)
    else:
        average = length / time * 2.237
        mph = max(hold * HOLD_HARD_LEAST, hold + (average - hold) * HOLD_HARD)
    return float(math.floor(mph))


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
    targets, asks, unfair, changed = {}, {}, 0, 0
    for run in runs:
        for line in run.communicate()[0].splitlines():
            if m := SHOW_OFF.match(line):
                targets[m[1], int(m[2])] = float(m[3])
                asks[m[1], int(m[2])] = int(m[5])
                if m[4] != "done" or m[6] == "0":
                    print("unfair:", line)
                    unfair += 1
                if float(m[3]) < SHOW_OFF_OVER_AI * float(m[7]):
                    print("won by driving alone:", line)
                    unfair += 1
                continue
            m = LINE.match(line)
            if not m:
                sys.exit("not understood: " + line)
            name, level, n, kind, old, done, time, length, hold, finish, best, clean = m.groups()
            new = target(kind, int(level), *map(float, (time, length, hold, finish, best)))
            targets[f"{name}-{level}", int(n)] = new
            if done != "done" or (kind == "PerfectLap" and clean != "clean"):
                print("unfair:", line)
                unfair += 1
            if new != float(old):
                changed += 1
                print(f"{name}-{level}/{n}: {old} -> {new:g}")
    order = sorted(asks)
    for before, after in zip(order, order[1:]):
        if asks[after] <= asks[before]:
            print(f"no harder than the one before: {after[0]}/{after[1]}, {asks[before]} -> {asks[after]}")
            unfair += 1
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
