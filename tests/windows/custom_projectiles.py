"""Check actual TProjectile motion using four existing custom maps.

Run python tests/windows/custom_projectiles.py GAME_DIRECTORY from a writable
folder. Use a staged noBox build with the named WWD files under data/pl/Custom.
No level data is bundled here. Positions and speeds refer to these map versions.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import tempfile

# Map, point inside the trigger, then (emitter x/y, velocity x/y, delay, rest).
CASES = {
    "3.00 AM": ((6750, 8766), [(6602, 8766, 506, 0, 0, 1340)]),
    "Assassin": ((30020, 8830), [(30170, 8856, -440, 0, 720, 1440)]),
    "Blackout v2.0": ((50560, 11750), [(50470, 11888, 0, -90, 0, 1780),
                                        (50662, 11647, 0, 90, 0, 1780)]),
    "Zone Prison": ((12100, 5200), [(12270, 5200, -700, 0, 0, 1500)]),
}

WATCH = re.compile(r"t=(\d+) step=\d+ watch \S*DartProjectile_\w+#(\d+) pos=([-\d.]+),([-\d.]+)")


def verify(text, expected):
    enter = re.search(r"t=(\d+) step=100 > cmd teleport", text)
    if not enter or "> quit" not in text or "NOT LOADED: TProjectile" in text:
        raise AssertionError("Incomplete run or missing TProjectile")
    tracks = {}
    for t, actor, x, y in WATCH.findall(text):
        tracks.setdefault(actor, []).append((int(t), float(x), float(y)))
    for x, y, vx, vy, delay, rest in expected:
        shots = sorted(v for v in tracks.values() if v[0][1:] == (x, y))
        if len(shots) < 2:
            raise AssertionError(f"Expected repeated fire from {x},{y}, got {len(shots)} shots")
        first = shots[0][0][0] - int(enter[1])
        gap = shots[1][0][0] - shots[0][0][0]
        # Allow three ticks to enter the sensor and update the camera.
        if not delay <= first <= delay + 55 or abs(gap - rest) > 20:
            raise AssertionError(f"Unexpected first shot / interval: {first} / {gap} ms")
        track = shots[0]
        if len(track) < 7:
            raise AssertionError("Shot disappeared before its motion could be measured")
        # Check the first six ticks of free flight. The last logged frame\n        # can already be stationary after hitting Claw or the terrain.\n        for t, px, py in track[1:7]:
            dt = (t - track[0][0]) / 1000
            if abs(px - x - vx * dt) > 1 or abs(py - y - vy * dt) > 1:
                raise AssertionError(f"Unexpected position {px},{py} after {dt} s")
        print(f"  {x},{y}  velocity {vx},{vy} px/s  first {first} ms  interval {gap} ms")


def run(game, name):
    (x, y), expected = CASES[name]
    # Keep Claw inside the sensor even if the floor below him moves.
    commands = ["wait 1500", f"custom {name}.wwd", "waitplay", "@5 cmd invulnerable",
                "@20 log 50", "@30 watch DartProjectile 16 2000"]
    commands.extend(f"@{t} cmd teleport {x} {y}" for t in range(100, 251, 6))
    commands.append("@276 quit")
    log = Path(f"{name}-projectiles.log").resolve()
    with tempfile.TemporaryDirectory() as tmp:
        script = Path(tmp) / "fire.txt"
        script.write_text("\n".join(commands) + "\n", encoding="utf-8")
        env = dict(os.environ, RECLAW_AUTOPLAY=str(script), RECLAW_AUTOPLAY_LOG=str(log),
                   RECLAW_FAST="1", RECLAW_NO_SAVES="1", RECLAW_PHYSICS="tiles5",
                   RECLAW_WINDOW="640x480@1", SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
        subprocess.run([str(game / "ReClaw.exe")], cwd=game, env=env, check=True, timeout=240,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    verify(log.read_text(encoding="utf-8", errors="replace"), expected)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", type=Path)
    parser.add_argument("--map", choices=CASES)
    args = parser.parse_args()
    for name in ([args.map] if args.map else CASES):
        print(name, flush=True)
        run(args.game.resolve(), name)
