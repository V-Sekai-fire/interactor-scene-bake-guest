# SPDX-FileCopyrightText: 2026 K. S. Ernest (iFire) Lee
# SPDX-License-Identifier: MIT
"""Run the gates of this checkout and report each one.

  nix run .#gates                   run every gate
  nix run .#gates -- style build       run some
  nix run .#gates -- -b [gate...]   the same in a systemd user unit, which outlives the terminal
  nix run .#gates -- --trace <gate>...  show the output as it comes, print each command, keep the scratch files
  nix run .#gates -- list           name the gates
  nix run .#gates -- status         print the table of the last run

A failed gate does not stop the rest. Each gate's log and the table (summary.md, to paste in a pull request) are in
~/.local/state/scene-bake-gates/<time>-<commit>-<pid>. Exits 0 only when every gate passed.
"""

import argparse
import fcntl
import os
import re
import signal
import subprocess
import sys
import time
from pathlib import Path

STATE = Path(os.environ.get("XDG_STATE_HOME") or Path.home() / ".local/state") / "scene-bake-gates"


def git(*arguments: str) -> str:
    return subprocess.run(["git", *arguments], check=True, capture_output=True, text=True).stdout.strip()


def find_gates(directory: Path) -> dict[str, str]:
    """Every gates/<name>.sh but lib.sh, with the description on its second line; so a new one needs no listing."""
    found = {}
    for path in sorted(directory.glob("*.sh")):
        if path.name != "lib.sh":
            found[path.stem] = path.read_text().splitlines()[1].removeprefix(f"# {path.stem} -- ")
    return found


def table(title: str, rows: dict[str, tuple[str, str]], logs: Path) -> str:
    lines = [title, "", "| Gate | Result | Time |", "| --- | --- | --- |"]
    lines += [f"| `{gate}` | {result} | {taken} |" for gate, (result, taken) in rows.items()]
    return "\n".join([*lines, "", f"Logs: {logs}", ""])


def run_gate(directory: Path, gate: str, log: Path, trace: bool) -> bool:
    """A pass needs exit status 0 and the gate's own PASS line, so a script that ends early is not a pass."""
    with log.open("w") as output:
        process = subprocess.Popen(
            [directory / f"{gate}.sh"],
            stdin=subprocess.DEVNULL,
            stdout=output,
            stderr=subprocess.STDOUT,
            start_new_session=True,
            env=os.environ | {"GATE_TRACE": "1" if trace else "0"},
        )
        follower = subprocess.Popen(["tail", f"--pid={process.pid}", "-n", "+1", "-F", log]) if trace else None
        try:
            status = process.wait()
            if follower:
                follower.wait()
        except BaseException:
            # By session, since `timeout` puts each step in a process group of its own.
            subprocess.run(["pkill", "-TERM", "-s", str(process.pid)])
            process.wait()
            raise
    verdict = re.compile(rf"^PASS {re.escape(gate)} \(\d+ steps\)$", re.MULTILINE)
    return status == 0 and bool(verdict.search(log.read_text(errors="replace")))


def run_all(root: Path, names: list[str], trace: bool) -> int:
    STATE.mkdir(parents=True, exist_ok=True)
    lock = (STATE / "lock").open("w")
    try:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        print("the gates are already running; `nix run .#gates -- status` shows the table")
        return 1
    commit = git("rev-parse", "--short", "HEAD")
    where = f"Gates at `{commit}`"
    if git("status", "--porcelain"):
        where += " with uncommitted changes"
    logs = STATE / f"{time.strftime('%Y%m%dT%H%M%S')}-{commit}-{os.getpid()}"
    logs.mkdir()
    last = STATE / "last"
    last.unlink(missing_ok=True)
    last.symlink_to(logs)

    rows = {gate: ("not run", "") for gate in names}

    def save(state: str) -> str:
        text = table(f"{where}: {state}", rows, logs)
        (logs / "summary.md").write_text(text)
        return text

    try:
        for gate in names:
            rows[gate] = ("running", "")
            save("still running")
            print(f"{gate:<20}", end="\n" if trace else " ", flush=True)
            start = time.monotonic()
            passed = run_gate(root / "gates", gate, logs / f"{gate}.log", trace)
            minutes, seconds = divmod(round(time.monotonic() - start), 60)
            rows[gate] = ("pass" if passed else "**FAIL**", f"{minutes} min {seconds} s")
            print(*rows[gate], flush=True)
    except KeyboardInterrupt:
        rows[gate] = ("stopped", "")
        print("\n" + save("stopped before the end"))
        return 130
    count = sum(result == "pass" for result, _ in rows.values())
    print("\n" + save(f"{count} of {len(rows)} passed"))
    return 0 if count == len(rows) else 1


def main() -> int:
    parser = argparse.ArgumentParser(
        prog="nix run .#gates --", description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter
    )
    parser.add_argument("-b", "--background", action="store_true", help="run in a systemd user unit")
    parser.add_argument("-t", "--trace", action="store_true", help="show the output, print each command, keep the files")
    parser.add_argument("gates", nargs="*", metavar="gate", help="gates to run, or `list` or `status`; default all")
    options = parser.parse_args()
    root = Path(git("rev-parse", "--show-toplevel"))
    known = find_gates(root / "gates")
    if options.gates == ["list"]:
        for gate, description in known.items():
            print(f"{gate:<20} {description}")
        return 0
    if options.gates == ["status"]:
        summary = STATE / "last/summary.md"
        print(summary.read_text() if summary.exists() else "no run yet")
        return 0
    unknown = [gate for gate in options.gates if gate not in known]
    if unknown or not known:
        print(f"no gate named {', '.join(unknown)}; `nix run .#gates -- list` names them")
        return 2
    names = options.gates or list(known)
    if options.background:
        subprocess.run(
            ["systemd-run", "--user", "--quiet", "--collect", "--unit=scene-bake-gates", f"--working-directory={root}",
             f"--setenv=PATH={os.environ['PATH']}", sys.executable, sys.argv[0], *(["--trace"] if options.trace else []), *names],
            check=True,
        )
        print(f"running {len(names)} gates in scene-bake-gates.service; `nix run .#gates -- status` shows the table")
        return 0
    return run_all(root, names, options.trace)


if __name__ == "__main__":
    signal.signal(signal.SIGTERM, signal.default_int_handler)
    signal.signal(signal.SIGHUP, signal.default_int_handler)  # the terminal was closed
    sys.exit(main())
