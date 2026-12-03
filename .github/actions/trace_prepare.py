# Copyright 2026 The Lynxtron Authors. All rights reserved.
# Licensed under the Apache License Version 2.0 that can be found in the
# LICENSE file in the root directory of this source tree.
import json
import os
import re
import subprocess
import sys
import tempfile
import time
from datetime import datetime
from pathlib import Path


def windows_state():
    rc = Path("build/toolchain/win/rc/win")
    return sorted(p.name for p in rc.glob("TEMP-HABITAT-HTTP-*")), (rc / "rc.exe").is_file()


def node_refs():
    gitdir = Path("third_party/node/.git")
    if not gitdir.is_dir():
        return "no .git directory"
    # Check both objects without discovering a parent repository or updating the index.
    result = subprocess.run(
        ["git", f"--git-dir={gitdir}", "cat-file", "--batch-check=%(objectname) %(objecttype)"],
        input="HEAD^{commit}\nFETCH_HEAD^{commit}\n", text=True,
        stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
    )
    hashes = [s.split()[0] if s.endswith(" commit") else "missing"
              for s in result.stdout.splitlines()]
    return ("HEAD={} FETCH_HEAD={}".format(*hashes)
            if len(hashes) == 2 else f"unavailable (exit {result.returncode})")


def report(trace, active, heartbeat=True, windows=False):
    for line in iter(trace.readline, b""):
        if not line.endswith(b"\n"):
            trace.seek(-len(line), os.SEEK_CUR)
            break
        try:
            event = json.loads(line)
        except (UnicodeDecodeError, json.JSONDecodeError):
            continue
        sid = event["sid"]
        kind = event["event"]
        if (windows and kind == "start" and event["argv"][-3:] ==
                ["update-ref", "refs/patches/upstream-head", "HEAD"]
                and "third_party/node" in [a.replace("\\", "/") for a in event["argv"]]):
            active[sid] = ["patch update-ref", "third_party/node",
                           datetime.fromisoformat(event["time"].replace("Z", "+00:00")).timestamp()]
            print(f"[prepare] {event['time']} Node patch update-ref started", flush=True)
            continue
        commands = ("fetch", "checkout", "clean") if windows else ("fetch", "checkout")
        if kind == "start" and event["argv"][1:2] and event["argv"][1] in commands:
            active[sid] = [
                event["argv"][1], "unknown",
                datetime.fromisoformat(event["time"].replace("Z", "+00:00")).timestamp(),
            ]
        elif sid in active and kind == "def_repo" and event.get("worktree"):
            active[sid][1] = Path(os.path.relpath(event["worktree"])).as_posix()
            if windows and active[sid][:2] == ["clean", "build"]:
                print(f"[prepare] {event['time']} begin clean build", flush=True)
        elif windows and kind == "error":
            # Git errors may include authenticated URLs; log only known signatures.
            node = any(sid.startswith(k + "/") or sid == k for k, (cmd, repo, _) in
                       active.items() if cmd == "fetch" and repo == "third_party/node")
            if node:
                match = re.search(r"curl \d+|early EOF|connection reset|timed out|"
                                  r"could not resolve host|index-pack failed|not our ref",
                                  event.get("msg", ""), re.I)
                print(f"[prepare] {event['time']} Node fetch Git error: "
                      f"{match[0] if match else 'unclassified'}", flush=True)
        elif sid in active and kind == "exit":
            cmd, repo, _ = active.pop(sid)
            if cmd != "clean" or repo == "build":
                print(f"[prepare] {event['time']} finished {cmd} {repo}: "
                      f"{event['t_abs']:.1f}s, exit {event['code']}", flush=True)

    if not heartbeat:
        return
    now = time.time()
    pending = [f"{cmd} {repo} ({max(0, now - start):.0f}s)"
               for cmd, repo, start in sorted(active.values(), key=lambda item: item[2])]
    print("[prepare] active Git commands: " + (", ".join(pending) or "none"), flush=True)


def main():
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / "git-events"
        path.touch()
        env = dict(os.environ, GIT_TRACE2_EVENT=str(path.resolve()))
        with path.open("rb") as trace, subprocess.Popen(
            [sys.executable, "-u", "lynxtron_tools/prepare_build_env.py"], env=env
        ) as proc:
            active = {}
            windows = sys.platform == "win32"
            last_rc = last_refs = None
            heartbeat_at = time.monotonic() + 60
            refs_at = 0
            while True:
                try:
                    proc.wait(timeout=1 if windows else 60)
                except subprocess.TimeoutExpired:
                    pass
                now = time.monotonic()
                done = proc.returncode is not None
                heartbeat = done or now >= heartbeat_at
                report(trace, active, heartbeat, windows)
                if heartbeat:
                    heartbeat_at = now + 60
                if windows:
                    rc = windows_state()
                    if rc != last_rc:
                        print(f"[prepare] rc.exe temp_dirs={rc[0]} present={rc[1]}", flush=True)
                        last_rc = rc
                    if done or now >= refs_at:
                        refs = node_refs()
                        if refs != last_refs:
                            print(f"[prepare] Node {refs}", flush=True)
                            last_refs = refs
                        refs_at = now + 5
                if done:
                    return proc.returncode


if __name__ == "__main__":
    sys.exit(main())
