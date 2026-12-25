#!/usr/bin/env python3
"""Writes a file for --play that starts Bowling and rolls balls.

Usage: python tools/bowling_steps.py steps.txt [--force G] [--turn G G ...]

The save file must exist already, otherwise the game asks for it first. The
swing is an arm that turns about the shoulder: from in front of the player down
and back, and forward again. The sensor feels gravity, the pull of the turn and
its change of speed. --force is the pull at the release, --turn the push to the
side, which gives the ball its spin. There is one throw for each --turn.
"""

import argparse
import math

START = [  # The way through the menus, with one guest Mii
    (0, ".", 0, 0), (19, "AB", 0, 0), (22, ".", 0, 0), (24, ".", -0.53, 0.02),
    (26, "A", -0.53, 0.02), (26.3, ".", -0.55, -0.14),
    (29, "A", -0.55, -0.14), (29.3, ".", -0.55, -0.14),
] + [s for t in range(32, 50, 2) for s in ((t, "A", -0.3, 0), (t + 0.3, ".", -0.3, 0))] + [
    (52, "AB", -0.3, 0), (53, ".", -0.3, 0),
]
STEP = 1 / 60
TOP = math.radians(-90)     # The remote points up, in front of the player
BACK = math.radians(130)    # The arm is behind the player
END = math.radians(-60)
ARM = 0.7 / 9.81            # Length of the arm in meters, by gravity


def move(start, end, seconds):
    """Angles of a smooth move, one for each step."""
    num = round(seconds / STEP)
    return [start + (end - start) * (1 - math.cos(math.pi * i / num)) / 2
            for i in range(1, num + 1)]


def throw(time, force, turn):
    """Steps of one throw. The top speed of the swing is in the middle."""
    middle = (BACK + END) / 2
    speed = math.sqrt(max(force - math.sin(middle), 0.1) / ARM)
    seconds = (BACK - END) * math.pi / 2 / speed
    back = [TOP] * 60 + move(TOP, BACK, 1.0) + [BACK] * 6
    forward = move(BACK, END, seconds)
    angles = back + forward + [END] * 90
    release = len(back) + round(len(forward) * 0.6)
    steps = [(time - 1.5, ".", 0, 0, 0, 0, -1)]
    for i in range(1, len(angles) - 1):
        a, b, c = angles[i - 1:i + 2]
        spin = (c - a) / 2 / STEP
        change = (a - 2 * b + c) / STEP ** 2
        side = turn if abs(i - release) < 8 else 0
        steps.append((time + i * STEP, "B" if i < release else ".", 0, 0, side,
                      -math.cos(b) + change * ARM,
                      math.sin(b) + spin ** 2 * ARM))
    return steps


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("file")
    parser.add_argument("--force", type=float, default=3.0)
    parser.add_argument("--turn", type=float, nargs="+", default=[0.0])
    parser.add_argument("--first", type=float, default=60.0, help="time of the first throw")
    parser.add_argument("--every", type=float, default=20.0, help="seconds between throws")
    args = parser.parse_args()

    steps = list(START)
    for t in (55, 57, 59):  # Close the texts
        steps += [(t, "A", -0.3, 0), (t + 0.3, ".", -0.3, 0)]
    for i, turn in enumerate(args.turn):
        steps += throw(args.first + i * args.every, args.force, turn)
    with open(args.file, "w", encoding="ascii") as file:
        for step in steps:
            file.write(" ".join([f"{step[0]:.3f}", step[1]] + [f"{v:.3f}" for v in step[2:]]) + "\n")
    print(f"{len(steps)} steps, {steps[-1][0]:.0f} seconds")


if __name__ == "__main__":
    main()
