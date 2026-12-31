#!/usr/bin/env python3
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
"""Key hook bench in IDEmu (rhmiapp/key_hook_bench.cpp): runs the key hook's iDrive-side code inside the real HmiMain3D
of an IDEmu NBT EVO environment and feeds it controller keys over IDEmu's virtual MOST.

Why LD_PRELOAD and not the iDrive app: the HMI in IDEmu (f30-bmw-2, NBTevo 007_051_002) loads no plugins at all, not
even its own ActiveSeating / SecurityMenu, so libNbtAad.so never runs there. The bench library runs the same
key_hook_idrive.hpp from a thread of its own, with nbt-aad's state file replaced by /var/opt/khbench.ctl.

Steps (each is a subcommand; `all` runs them in order):
  stage    copy rhmiapp/libKeyHookBench.so into <IDEmu>/idemu/plugins/KeyHookBench/ and mark the shim stale, so the
           next start rebuilds the shim disk with it (the env's shim.img is backed up to debug/ first)
  boot     cold-start the environment and wait until it runs
  preload  replace IDEmu's HMI loop with one that starts HmiMain3D with LD_PRELOAD=libKeyHookBench.so
  run      wait for the hook, send MEDIA / MAP / OPTION / BACK / knob-push messages,
           switch the owner (Android Auto, iDrive mid-press, nbt-aad quiet, gone), check the log lines; the marker goes after
           40 s (5 minutes in the real app); a firmware "never tested": refused, then allowed by the override
  ccs35    after run: the newer controller's messages (C46 / C47)
  crash    with the hook in for long, kill HmiMain3D with SIGSEGV: it comes back; kill it again soon after the hook went
           in: the restart must find the marker and keep the hook off
  stop     clean end: the hook comes out and the marker is deleted; prints the bench log
  unstage  remove the staged files and restore the env's shim.img (stop the environment first)

Never send many keys at once: a burst of 40 NAV messages within a second crashes IDEmu's HMI with or without the hook
(2026-12-16). IDEmu's sender also merges a queued Status with the next one for the same function, so keys need ~0.3 s
between them.

HmiMain3D that exits with 138 every ~30 s, also without this library, is the guest's watchdog on a slow host (laptop on
battery, 2026-12-28), not a crash. Then run IDEmu with a slower guest clock (idemu.runtime.CPU: cntfrq=2048000 instead of
6144000) and this script with IDEMU_TIME_SCALE=3. Never test "nbt-aad hangs" by stopping it (slay -s STOP): the MOST
server waits for the stopped client and iDrive gets no keys either; tools/keyown_fake.cpp plays nbt-aad instead.
"""
import argparse
import json
import os
import shutil
import sys
import time
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
M7 = os.path.dirname(HERE)
IDEMU = os.environ.get("IDEMU_DIR", os.path.join(M7, "..", "..", "IDEmu"))
ENV = os.environ.get("IDEMU_ENV", "f30-bmw-2")
API = os.environ.get("IDEMU_API", "http://127.0.0.1:8765/api")
SOCK = os.environ.get("IDEMU_SHELL_SOCK", "/tmp/idemu-%d/%s/shell.sock" % (os.getuid(), ENV))
SCALE = float(os.environ.get("IDEMU_TIME_SCALE", "1"))   # guest clock N times slower than ours (see the note above)
BENCH = os.path.join(M7, "rhmiapp", "libKeyHookBench.so")
DATA = "/var/opt/aa"                     # the hand install's data dir: marker and keyhook-off
CTL, LOG, STOP = "/var/opt/khbench.ctl", "/var/opt/khbench.log", "/var/opt/khbench.stop"
HMI_ARGS = ("-c=DSI,MOSTSubSystem -ro=/opt/hmi/data/ro/ -rw=/var/opt/hmi/data/rw/ -sp=/var/opt/hmi/data/rw/ "
            "-vp=/opt/hmi/data/ro/ -cp=/opt/hmi/data/ro/ -iba1=/mnt/data/iba/swe1/ -iba2=/mnt/data/iba/anim-all/swe2/ "
            "-h=${IDEMU_HMI_HEARTBEAT:-10000} -z=4 -os=0")   # as IDEmu's guest/boot.sh starts it


def api(path, body=None, timeout=60):
    req = urllib.request.Request(API + path, data=None if body is None else json.dumps(body).encode(),
                                 method="GET" if body is None else "POST")
    with urllib.request.urlopen(req, timeout=timeout) as r:
        return json.loads(r.read().decode() or "{}")


def guest(cmd, timeout=40):
    sys.path.insert(0, IDEMU)
    from idemu import guestfs                           # IDEmu's console session (no SSH binary channel needed)
    for attempt in range(3):                            # the console is sometimes busy for a moment (HMI start-up)
        try:
            with guestfs.GuestSession(SOCK, timeout=timeout) as g:
                rc, out = g.run(cmd, timeout)
            return rc, out.decode("utf-8", "replace")
        except guestfs.GuestError:
            if attempt == 2:
                raise
            time.sleep(3)


def key(data_hex, fkt=0xC20, inst=1):
    """One Status (C20 PushButton) from the front controller, as the HMI's subscription receives it."""
    r = api("/v850/publish", {"fblock": 0xE5, "inst": inst, "fkt": fkt, "data": data_hex})
    if r.get("delivered") != 1:
        sys.exit("IDEmu did not deliver %X (is the HMI subscribed yet?): %r" % (fkt, r))
    time.sleep(0.5)


def position_requests():
    """iDrive's own requests to restart the older controller's knob position (C30 Set), oldest first."""
    return [x["data"] for x in api("/v850/trace?since=0&fblock=229")["trace"]
            if x["inst"] == 1 and x["fkt"] == 0xC30 and x["op"] == 0]


def bench_log():
    return guest("cat %s" % LOG)[1]


def wait_for(text, seconds):
    end = time.time() + seconds * SCALE
    while time.time() < end:
        if text in bench_log():
            return True
        time.sleep(2)
    return False


OWN = 0x7C                               # OPTION COM MEDIA NAV MAP are Android Auto's


def ctl(mode, alive, connected, pretend, own=OWN, flags=1, publish=1, page=0):
    guest("echo '%d %d %d %d %d %d %d %d' > %s" % (mode, alive, connected, pretend, own, flags, publish, page, CTL))


def plugins_dir():
    """An environment with its own plugins folder (f30-plugins) is built from that one only."""
    own = os.path.join(IDEMU, "environments", ENV, "plugins")
    return own if os.path.isdir(own) else os.path.join(IDEMU, "idemu", "plugins")


def cmd_stage(_):
    if not os.path.isfile(BENCH):
        sys.exit("build it first: ./build.sh milestone-7 rhmiapp/libKeyHookBench.so")
    env = os.path.join(IDEMU, "environments", ENV)
    backup = os.path.join(env, "debug", "shim.img.before-keyhook")
    if not os.path.exists(backup):
        os.makedirs(os.path.dirname(backup), exist_ok=True)
        shutil.copy2(os.path.join(env, "images", "shim.img"), backup)
    dst = os.path.join(plugins_dir(), "KeyHookBench")
    os.makedirs(dst, exist_ok=True)
    shutil.copy2(BENCH, dst)
    os.utime(os.path.join(IDEMU, "idemu", "guest", "boot.sh"))   # shim older than boot.sh: rebuilt at the next start
    print("staged %s; shim backup %s" % (dst, backup))


def cmd_boot(_):
    api("/env/%s/start" % ENV, {"cold": True})
    for _ in range(60):
        time.sleep(3)
        if api("/run/status").get("state") == "running":
            print("running")
            return
    sys.exit("the environment did not come up")


def cmd_preload(_):
    rc, out = guest("ls /fs/shim/plug/KeyHookBench/libKeyHookBench.so && cp /fs/shim/plug/KeyHookBench/libKeyHookBench.so "
                    "/var/opt/ && chmod 755 /var/opt/libKeyHookBench.so")
    if rc:
        sys.exit("the shim has no bench library (run stage, then boot): " + out)
    guest("rm -f %s %s %s/khbench-armed %s/khbench-off" % (LOG, STOP, DATA, DATA))
    ctl(10, 1, 0, 0)                                     # block + bench, nbt-aad "running"
    _, ps = guest("pidin -f aA | grep -e boot.sh")
    for line in ps.splitlines():
        if "/fs/shim/boot.sh" in line and line.split()[0].isdigit():
            guest("slay -f %s" % line.split()[0])        # IDEmu's restart loop
    guest("slay -f HmiMain3D; sleep 2; cd /opt/hmi; (while : ; do LD_PRELOAD=/var/opt/libKeyHookBench.so "
          "/opt/hmi/bin/HmiMain3D %s > /var/hmi.log 2>&1; echo \"HMI exit status $? at $(date)\" >> /var/opt/khbench.exit; "
          "sleep 3; done) > /dev/null 2>&1 &" % HMI_ARGS)
    if not wait_for("bench library loaded", 60):
        sys.exit("HmiMain3D did not load the bench library")
    print("HmiMain3D runs with the bench library")


def check(cond, what):
    print(("ok    " if cond else "FAIL  ") + what)
    if not cond:
        print(bench_log())
        sys.exit(1)


def cmd_run(_):
    check(wait_for("key hook: installed", 120), "installed")
    time.sleep(20 * SCALE)                               # iDrive's start leaves the hook's poll no time: it passes everything
    check("key hook: library kept loaded (" in bench_log(), "our library is kept loaded (pinLibrary)")
    check("installed (keeps Android Auto's keys from iDrive" in bench_log(), "blocking")
    check("key hook: the iDrive build it was tested on" in bench_log(), "the tested build is recognised")
    key("011d0301000010"); key("011d0400000010")         # MEDIA: ours
    key("011d0501000040"); key("011d0600000040")         # MAP: ours
    key("011d0701000004"); key("011d0800000004")         # OPTION: ours, opens Settings
    key("011d0901000002"); key("011d0a00000002")         # BACK: iDrive's
    key("011d0b01001e01"); key("011d0c00001e01")         # knob push: iDrive's
    key("011d0d01000020")                                # NAV down: ours ...
    ctl(10, 1, 0, 0, 0, 0)                               # ... then a camera view comes up
    time.sleep(1.5 * SCALE)
    key("011d0e00000020")                                # NAV up: must follow its press
    key("011d0f01000010"); key("011d1000000010")         # MEDIA: iDrive's now
    ctl(10, 1, 0, 0, OWN, 1, 0)                          # nbt-aad hangs: its record goes stale
    time.sleep(4 * SCALE)
    key("011d1101000010"); key("011d1200000010")
    time.sleep(2.5 * SCALE)
    log = bench_log()
    for data, what, want in (
            ("01 1d 03 01 00 00 10", "MEDIA down", "kept from iDrive"), ("01 1d 04 00 00 00 10", "MEDIA up", "kept from iDrive"),
            ("01 1d 06 00 00 00 40", "MAP up", "kept from iDrive"), ("01 1d 07 01 00 00 04", "OPTIONS down", "kept from iDrive"),
            ("01 1d 09 01 00 00 02", "BACK down", "iDrive (iDrive's key now)"), ("01 1d 0b 01 00 1e 01", "PUSH down", "iDrive (iDrive's key now)"),
            ("01 1d 0e 00 00 00 20", "NAV up", "kept from iDrive (rest of a kept press)"),
            ("01 1d 0f 01 00 00 10", "MEDIA down", "iDrive (iDrive's key now)"),
            ("01 1d 11 01 00 00 10", "MEDIA down", "iDrive (nbt-aad or the app went quiet)")):
        check("%s %s -> %s" % (data, what, want) in log, "%s: %s" % (what, want))
    check("OPTION key for Settings: 1" in log, "OPTION asked for Settings once")
    check("MOST client learned from a controller message" in log and "(as expected on this firmware)" in log,
          "the learned MOST client is iDrive's")
    check(wait_for("without a crash: khbench-armed deleted", 60), "marker deleted while the hook is in")
    check(guest("ls %s/khbench-armed" % DATA)[0] != 0, "marker gone from flash")
    guest("rm %s" % CTL)
    check(wait_for("removed (nbt-aad is not running)", 10), "removed when nbt-aad goes away")
    removed = [l for l in bench_log().splitlines() if "key hook DSI: removed" in l]
    check(bool(removed) and " 0 unreadable streams" in removed[-1] and "8 kept from iDrive; 0 records lost" in removed[-1],
          "8 messages kept, all readable, no log record lost")
    print(removed[-1] if removed else "")
    check(guest("ls %s/khbench-armed" % DATA)[0] != 0, "no marker after the clean removal")
    ctl(10, 1, 0, 1)
    check(wait_for("not installed: this firmware was never tested", 10), "refused on a firmware it was never tested on")
    ctl(10 + 32, 1, 0, 1)
    check(wait_for("UNTESTED FIRMWARE", 10), "installed there with the override")
    key("011d2101000010"); key("011d2200000010")         # MEDIA: ours
    key("011d2301000002"); key("011d2400000002")         # BACK: iDrive's
    time.sleep(2.5 * SCALE)
    log = bench_log()
    for data, what, want in (("01 1d 21 01 00 00 10", "MEDIA down", "kept from iDrive"),
                             ("01 1d 22 00 00 00 10", "MEDIA up", "kept from iDrive"),
                             ("01 1d 23 01 00 00 02", "BACK down", "iDrive (iDrive's key now)")):
        check("%s %s -> %s" % (data, what, want) in log, "untested firmware: %s: %s" % (what, want))
    ctl(10, 1, 0, 0, 0x3FF)                              # Android Auto on screen: all of the controller
    time.sleep(3 * SCALE)
    key("011d3101000002"); key("011d3200000002")         # BACK
    key("011d3301081d01"); key("011d3400001d01")         # tilt left
    key("011d3501001e01"); key("011d3600001e01")         # knob push
    turn = lambda n, pos: key("011d%02x%04x1e00" % (n, pos), 0xC10)
    turn(0x01, 0x8000); turn(0x02, 0x8001); turn(0x03, 0x8003)
    ctl(10, 1, 0, 0, 0)                                  # Android Auto gone
    time.sleep(1.5 * SCALE)
    before = len(position_requests())
    turn(0x04, 0x8004)                                   # iDrive must get 8001
    guest("rm %s" % CTL)                                 # nbt-aad gone, iDrive still 3 turns behind
    check(wait_for("the hook comes out when iDrive restarts the knob position (3 turns apart)", 10), "stays in while turns are apart")
    check(wait_for("asked iDrive to restart the knob position", 10), "sent the invalid turn")
    time.sleep(1 * SCALE)
    asked = position_requests()
    check(len(asked) > before, "iDrive asked the controller to restart the position by itself")
    turn(0x05, 0x8003)                                   # not answered yet: still translated: 8000
    n = bench_log().count("key hook: removed (nbt-aad is not running)")
    key("011d%s00" % position_requests()[-1][4:6], 0xC30)   # the controller's answer
    end = time.time() + 15 * SCALE
    while time.time() < end and bench_log().count("key hook: removed (nbt-aad is not running)") == n:
        time.sleep(2)
    check(bench_log().count("key hook: removed (nbt-aad is not running)") > n, "then comes out")
    log = bench_log()
    for text in ("01 1d 31 01 00 00 02 BACK down -> kept from iDrive", "01 1d 33 01 08 1d 01 TILT down -> kept from iDrive",
                 "01 1d 34 00 00 1d 01 TILT up -> kept from iDrive", "01 1d 35 01 00 1e 01 PUSH down -> kept from iDrive",
                 "01 1d 01 80 00 1e 00 TURN -> iDrive (first turn", "01 1d 03 80 03 1e 00 TURN -> kept from iDrive",
                 "01 1d 04 80 04 1e 00 TURN -> iDrive (iDrive's key now, 3 kept turns taken off)",
                 "01 1d 05 80 03 1e 00 TURN -> iDrive (nbt-aad or the app went quiet, 3 kept turns taken off)"):
        check(text in log, text[21:])
    ctl(10, 1, 0, 0, 0x3FF, 1, 1, 1)                     # Android Auto on screen, iDrive on our blank page
    time.sleep(4 * SCALE)
    apart = bench_log().count("turns apart)")
    turn(0x11, 0x8000); turn(0x12, 0x8003); turn(0x13, 0x8005)
    knob35 = lambda n, pos: key("%02x%04x000000ff" % (n, pos), 0xC46, 3)
    knob35(1, 0x8000); knob35(2, 0x8004)
    check(wait_for("given to it on the blank page", 10), "kept turns given to iDrive on the blank page")
    time.sleep(1 * SCALE)
    n = bench_log().count("key hook: removed (nbt-aad is not running)")
    guest("rm %s" % CTL)
    end = time.time() + 10 * SCALE
    while time.time() < end and bench_log().count("key hook: removed (nbt-aad is not running)") == n:
        time.sleep(1)
    check(bench_log().count("key hook: removed (nbt-aad is not running)") > n and bench_log().count("turns apart)") == apart,
          "so it comes out at once, with both controllers")
    ctl(2, 1, 0, 0)
    check(wait_for("not installed: no phone connected", 10), "refused with no phone outside bench mode")
    ctl(10, 1, 0, 0)
    time.sleep(3 * SCALE)


def cmd_held(_):
    """The phone goes away with a kept key still held: the hook may only come out once it has kept the release too."""
    ctl(10, 1, 0, 0, 0x3FF)
    time.sleep(4 * SCALE)
    n = bench_log().count("key hook: removed (")
    key("011d4101000002")                                # BACK down: ours ...
    guest("rm %s" % CTL)                                 # ... and nbt-aad is gone
    check(wait_for("the hook comes out when the kept key still held is let go", 10), "stays in while a kept key is held")
    key("011d4201000010"); key("011d4300000010")         # MEDIA meanwhile: iDrive's
    time.sleep(3 * SCALE)
    check(bench_log().count("key hook: removed (") == n, "still in 3 s later")
    key("011d4400000002")                                # BACK up
    end = time.time() + 10 * SCALE
    while time.time() < end and bench_log().count("key hook: removed (") == n:
        time.sleep(1)
    log = bench_log()
    check(log.count("key hook: removed (") == n + 1, "comes out after the release")
    for text in ("01 1d 41 01 00 00 02 BACK down -> kept from iDrive", "01 1d 42 01 00 00 10 MEDIA down -> iDrive (nbt-aad or",
                 "01 1d 43 00 00 00 10 MEDIA up -> iDrive", "01 1d 44 00 00 00 02 BACK up -> kept from iDrive (rest of a kept"):
        check(text in log, text[21:])
    ctl(10, 1, 0, 0)
    time.sleep(3 * SCALE)


def cmd_ccs35(_):
    """The newer controller (CCS35up, C46 / C47 on E5/03). Only ever tested here, never on a car."""
    knob = lambda n, pos, push=0, tilt=0: key("%02x%04x%02x%02x0000ff" % (n, pos, push, tilt), 0xC46, 3)
    keys = lambda slot=None: key("".join("01" if i == slot else "00" for i in range(7)), 0xC47, 3)
    ctl(10, 1, 0, 0, 0x3FF)                              # Android Auto on screen: all of the controller
    time.sleep(4 * SCALE)
    check("key hook: installed" in bench_log(), "the hook is in")
    knob(1, 0x8000); knob(2, 0x8003); knob(3, 0x8003, 1); knob(4, 0x8003); knob(5, 0x8003, 0, 10); knob(6, 0x8003)
    keys(4); keys(); keys(1)                             # MEDIA; BACK down ...
    ctl(10, 1, 0, 0, 0)                                  # ... then Android Auto is gone
    time.sleep(1.5 * SCALE)
    keys(); keys(1); keys(); knob(7, 0x8004)             # BACK up: follows its press; the next one is iDrive's
    time.sleep(2.5 * SCALE)
    log = bench_log()
    for text in ("NEVER TESTED on a car", "C46 02 80 03 00 00 00 00 ff TURN -> kept from iDrive", "ff PUSH down -> kept from iDrive",
                 "ff PUSH up -> kept from iDrive", "ff TILT down -> kept from iDrive", "C47 00 00 00 00 01 00 00 MEDIA down -> kept from iDrive",
                 "C47 00 01 00 00 00 00 00 BACK down -> kept from iDrive", "C47 00 00 00 00 00 00 00 BACK up -> kept from iDrive",
                 "C47 00 01 00 00 00 00 00 BACK down -> iDrive", "C47 00 00 00 00 00 00 00 BACK up -> iDrive"):
        check(text in log, text)
    check(any("C46 07 80 04" in l and "TURN -> iDrive" in l and "3 kept turns taken off" in l for l in log.splitlines()),
          "a passed turn, 3 kept ones taken off")
    knob(0x20, 0x7FF0); knob(0x30, 0x7FFF)               # iDrive activated the controller again
    time.sleep(2.5 * SCALE)
    check(any("C46 30 7f ff" in l and "taken off" not in l for l in bench_log().splitlines()), "position restart recognised")


def cmd_crash(_):
    ctl(10, 1, 0, 0)
    check(wait_for("key hook: installed", 120), "installed")
    # This HmiMain3D had the hook in for long (run), so there is no marker: a crash now does not keep the hook off.
    loads = bench_log().count("bench library loaded")
    guest("slay -s SEGV HmiMain3D")
    end = time.time() + 180 * SCALE
    while time.time() < end:
        new = bench_log().split("bench library loaded")
        if len(new) > loads + 1 and "key hook: installed" in new[-1]:
            break
        time.sleep(2)
    else:
        check(False, "the hook came back after a late crash")
    check("marker was still on flash" not in bench_log(), "late crash: no marker, the hook came back")
    # The phone goes while turns are apart: the hook stays in without a marker, and has one again when the phone is back.
    armed = lambda: guest("ls %s/khbench-armed" % DATA)[0] == 0
    ctl(10, 1, 0, 0, 0x3FF)
    time.sleep(3 * SCALE)
    check(armed(), "marker there while the hook works")
    key("011d0180001e00", 0xC10); key("011d0280031e00", 0xC10)          # 3 turns kept
    guest("rm %s" % CTL)
    check(wait_for("khbench-armed deleted: nothing is kept any more", 10), "marker deleted although the hook stays in")
    check(not armed() and "key hook: removed" not in bench_log().split("bench library loaded")[-1], "gone from flash, hook still in")
    ctl(10, 1, 0, 0)
    check(wait_for("keeps Android Auto's keys again (new marker)", 10) and armed(), "back before it came out: new marker")
    guest("slay -s SEGV HmiMain3D")                      # the second crash, soon after the hook went in
    check(wait_for("marker was still on flash at start", 120), "the restart found the marker")
    check(guest("ls %s/khbench-off" % DATA)[0] == 0, "khbench-off written")
    check(wait_for("not installed: turned off after an unclean end", 30), "stays off")
    guest("rm %s/khbench-off" % DATA)
    print("khbench-off deleted: the hook comes back")


def cmd_stop(_):
    guest("echo stop > %s" % STOP)                       # this QNX image has no touch
    check(wait_for("bench stopped", 15), "bench stopped")
    check(guest("ls %s/khbench-armed" % DATA)[0] != 0, "marker deleted")
    print(bench_log())


def cmd_unstage(_):
    if api("/run/status").get("state") != "stopped":
        sys.exit("stop the environment first (POST %s/env/%s/stop)" % (API, ENV))
    env = os.path.join(IDEMU, "environments", ENV)
    shutil.rmtree(os.path.join(plugins_dir(), "KeyHookBench"), ignore_errors=True)
    try:
        os.rmdir(os.path.join(IDEMU, "idemu", "plugins"))
    except OSError:
        pass
    backup = os.path.join(env, "debug", "shim.img.before-keyhook")
    if os.path.exists(backup):
        shutil.copy2(backup, os.path.join(env, "images", "shim.img"))
    print("unstaged")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("step", choices=["stage", "boot", "preload", "run", "held", "ccs35", "crash", "stop", "unstage", "all"])
    a = p.parse_args()
    steps = {"stage": cmd_stage, "boot": cmd_boot, "preload": cmd_preload, "run": cmd_run, "held": cmd_held, "ccs35": cmd_ccs35, "crash": cmd_crash,
             "stop": cmd_stop, "unstage": cmd_unstage}
    if a.step == "all":
        for s in ("stage", "boot", "preload", "run", "held", "ccs35", "crash", "stop"):
            print("== " + s)
            steps[s](a)
    else:
        steps[a.step](a)


if __name__ == "__main__":
    main()
