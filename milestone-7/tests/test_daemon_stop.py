#!/usr/bin/env python3
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
"""Run the production state/start/stop functions with only OS/process boundaries faked."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'rhmiapp/nbt_aad_app.cpp').read_text()


def block(signature):
    start = source.index(signature)
    brace = source.index('{', start)
    while source.find(';', start, brace) != -1:
        start = source.index(signature, brace)
        brace = source.index('{', start)
    end, depth = brace + 1, 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


stand = r'''
#include <assert.h>
#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <map>
#include <string>
#include <vector>
'''
stand += block('struct DaemonIdentity {') + ';\n'
stand += block('enum DaemonIdentityResult {') + ';\n'
stand += block('struct DaemonState {') + ';\n'
stand += r'''
struct Process { bool alive, trusted; uint64_t started; };
std::map<int, Process> processes;
std::vector<int> signals;
std::string logs;
const char* kStateFile;
time_t clockNow = 100;
bool pong = false;
int launches = 0, shows = 0, quits = 0;
bool identityUnavailable = false, diesDuringQuery = false;
DaemonIdentity g_launchedDaemon = {0, 0}, g_stoppingDaemon = {0, 0};
pid_t g_autostartPid = 0, g_stopPid = 0;
time_t g_stopTime = 0, g_lastLaunch = 0, g_startTime = 0, g_stopSilentSince = 0;
int g_stopStage = 0, g_prevOverlay = 0;
bool g_stopSawPort = false;
bool g_restartAfterStop = false, g_wantHome = false, g_entryStart = false, g_popupAside = false;
struct Watch { void reset(uint32_t) {} } g_ow;
struct App { void triggerEvent(unsigned) {} };
App* g_runApp = 0;
uint32_t nowMs() { return (uint32_t)clockNow * 1000; }
bool holdEnabled() { return false; }
unsigned menuReturnEvent() { return 0; }
time_t fakeTime(time_t*) { return clockNow; }
void alog(const char* fmt, ...) {
    char b[512]; va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof(b), fmt, ap); va_end(ap);
    logs += b; logs += '\n';
}
bool controlPortBusy(bool = false) { return pong; }
bool portBound = false;
const uint16_t kDaemonCtlPort = 52790;
bool controlPortBound() { return portBound; }      // real one binds 52790 without SO_REUSEADDR: EADDRINUSE = taken
bool pidAlive(int pid);
DaemonIdentityResult queryDaemonIdentity(int pid, DaemonIdentity& out, const DaemonIdentity* captured = NULL) {
    out.pid = 0; out.started = 0;
    if (diesDuringQuery) { processes[pid].alive = false; return IDENTITY_UNAVAILABLE; }
    if (pid <= 1 || !processes[pid].alive || !processes[pid].started) return IDENTITY_UNAVAILABLE;
    out.pid = pid; out.started = processes[pid].started;
    if ((captured && (captured->pid != pid || captured->started != out.started)) || !processes[pid].trusted) return IDENTITY_OTHER;
    return identityUnavailable ? IDENTITY_UNAVAILABLE : IDENTITY_VERIFIED;
}
int fakeKill(pid_t pid, int sig) {
    if (!sig) { if (processes[pid].alive) return 0; errno = ESRCH; return -1; }
    assert(pid > 1); signals.push_back(sig); return 0;
}
void sendShow() { ++shows; }
void sendToDaemon(const char* s) { assert(!strcmp(s, "quit")); ++quits; }
pid_t launchDaemon() {
    ++launches; processes[43] = Process{true, true, 200};
    g_launchedDaemon = DaemonIdentity{43, 200}; return 43;
}
void recoverScreenIfUnclean() {} // LayerManager recovery is outside this process-ownership test.
#define time fakeTime
#define kill fakeKill
'''
for signature in ('bool sameDaemonIdentity(', 'bool daemonExecutablePath(', 'bool readDaemonIdentity(', 'bool launchedDaemonAlive(', 'bool pidAlive(',
                  'DaemonState readDaemonState(', 'void startDaemonOrShow(', 'void beginStop(',
                  'void finishStopAndMaybeRestart(', 'void serviceStop('):
    stand += '\n' + block(signature) + '\n'
stand += r'''
void record(const char* text) { FILE* f = fopen(kStateFile, "w"); assert(f); fputs(text, f); fclose(f); }
void reset() {
    unlink(kStateFile); processes.clear(); signals.clear(); logs.clear(); pong = false;
    launches = shows = quits = 0; clockNow = 100; g_stopPid = 0; g_stopStage = 0;
    portBound = false; g_stopSawPort = false; g_stopSilentSince = 0;
    identityUnavailable = diesDuringQuery = false;
    g_lastLaunch = 0; g_restartAfterStop = false;
    g_launchedDaemon = g_stoppingDaemon = DaemonIdentity{0, 0};
}
int main(int argc, char** argv) {
    assert(argc == 2); kStateFile = argv[1];
    char executable[64];
    assert(daemonExecutablePath("opt/aa/nbt-aad", executable, sizeof(executable)) && !strcmp(executable, "/opt/aa/nbt-aad"));
    assert(daemonExecutablePath("/opt/aa/nbt-aad", executable, sizeof(executable)) && !strcmp(executable, "/opt/aa/nbt-aad"));
    assert(!daemonExecutablePath("", executable, sizeof(executable)) && !daemonExecutablePath(0, executable, sizeof(executable)));
    assert(!daemonExecutablePath("opt/aa/nbt-aad", executable, 5));
    reset();
    // State publication can fail or lag: the verified spawn identity still prevents duplicate starts and false exits.
    processes[42] = Process{true, true, 100}; g_launchedDaemon = DaemonIdentity{42, 100};
    assert(readDaemonState().pid == 42 && !strcmp(readDaemonState().state, "starting"));
    startDaemonOrShow(); assert(launches == 0 && shows == 1);
    beginStop(false); assert(g_stopPid == 42 && quits == 1);
    clockNow += 1; serviceStop(); assert(g_stopPid == 42 && logs.find("has exited") == std::string::npos);
    clockNow += 2; serviceStop(); assert(signals.size() == 1 && signals[0] == SIGTERM);
    clockNow += 7; serviceStop(); assert(signals.size() == 2 && signals[1] == SIGKILL);
    processes[42].alive = false; serviceStop(); assert(!g_stopPid && launches == 0);

    reset();
    // UDP can lose its pong while the process initializes, and a port nobody ever saw (NBT_CTL=0, or 'quit' in the
    // window before the daemon claims 52790) proves nothing: unknown identity must never become an exit/restart proof.
    processes[99] = Process{true, false, 300}; record("starting 99 0 0 0 0\n"); pong = true;
    beginStop(true); assert(g_stopPid == -1);
    pong = false; clockNow += 2; serviceStop(); assert(g_stopPid == -1 && launches == 0);
    clockNow += 9; serviceStop(); assert(!g_stopPid && !g_restartAfterStop && signals.empty() && launches == 0);
    assert(logs.find("has exited") == std::string::npos && logs.find("exit unconfirmed") != std::string::npos);

    reset();
    // Port still bound 10 s after 'quit': no identity, no signal, no restart - and the wait stays bounded.
    processes[99] = Process{true, false, 300}; record("starting 99 0 0 0 0\n"); pong = true; portBound = true;
    beginStop(true); assert(g_stopPid == -1 && quits == 1);
    clockNow += 11; serviceStop();
    assert(!g_stopPid && !g_restartAfterStop && launches == 0 && signals.empty());
    assert(logs.find("exit unconfirmed") != std::string::npos);

    reset();
    // #401 review F2: the pid never verified, but the daemon did hold the control port and is gone after 'quit'.
    // That is a proven exit, so a queued Restart must still happen - once - instead of leaving the car with no daemon.
    processes[99] = Process{true, false, 300}; record("starting 99 0 0 0 0\n"); pong = true; portBound = true;
    beginStop(true); assert(g_stopPid == -1 && quits == 1 && g_restartAfterStop);
    clockNow += 2; serviceStop(); assert(g_stopPid == -1 && launches == 0);   // port still up: waiting
    portBound = false; pong = false;                 // 'quit' handled: the process exited and 52790 is free
    serviceStop(); assert(g_stopPid == -1 && launches == 0);                  // first free poll: not proof yet
    clockNow += 2; serviceStop(); assert(g_stopPid == -1 && launches == 0);   // quiet since 2 s ago: still waiting
    clockNow += 2; serviceStop();
    assert(!g_stopPid && !g_restartAfterStop && launches == 1 && processes[43].alive && signals.empty());
    serviceStop(); serviceStop(); assert(launches == 1);                      // exactly one replacement
    assert(logs.find("treating it as exited") != std::string::npos);

    reset();
    const char* bad[] = {"idle 1\n", "idle 0\n", "idle -1\n", "idle 88\n", "garbage\n"};
    for (unsigned n = 0; n < sizeof(bad)/sizeof(bad[0]); ++n) {
        record(bad[n]); assert(readDaemonState().pid == 0); beginStop(false); serviceStop();
    }
    assert(signals.empty() && !g_stopPid);

    reset();
    // A daemon started outside this plugin is controllable only through its verified executable/start identity.
    processes[42] = Process{true, true, 100}; record("idle 42 0 0 0 0\n");
    beginStop(false); assert(g_stopPid == 42 && g_stoppingDaemon.started == 100);
    processes[42].alive = false; serviceStop(); assert(!g_stopPid && signals.empty());

    reset();
    // Reusing the numeric PID, even for another executable of the same name, invalidates the captured generation.
    processes[42] = Process{true, true, 100}; g_launchedDaemon = DaemonIdentity{42, 100}; beginStop(true);
    processes[42].started = 101; clockNow += 4; serviceStop();
    assert(!g_stopPid && !g_restartAfterStop && signals.empty() && launches == 0);
    assert(logs.find("no signal or restart") != std::string::npos);

    reset();
    // State absent + transient procfs failure must retain the spawn identity without authorizing a PID or a duplicate.
    processes[42] = Process{true, true, 100}; g_launchedDaemon = DaemonIdentity{42, 100};
    identityUnavailable = true;
    assert(readDaemonState().pid == -1 && readDaemonState().identity.pid == 0 && g_launchedDaemon.pid == 42);
    startDaemonOrShow(); assert(launches == 0 && shows == 1);
    identityUnavailable = false; assert(readDaemonState().pid == 42);

    reset();
    // Exit between kill(0) and procfs inspection must complete the queued Restart in this same poll.
    processes[42] = Process{true, true, 100}; g_launchedDaemon = DaemonIdentity{42, 100}; beginStop(true);
    diesDuringQuery = true; serviceStop(); diesDuringQuery = false;
    assert(!g_stopPid && launches == 1 && signals.empty()); serviceStop(); assert(launches == 1);

    reset();
    // An alive process with temporarily unavailable maps/stat must never receive TERM/KILL, even past their deadlines.
    processes[42] = Process{true, true, 100}; g_launchedDaemon = DaemonIdentity{42, 100}; beginStop(true);
    identityUnavailable = true; clockNow += 4; serviceStop();
    assert(g_stopPid == 42 && g_restartAfterStop && signals.empty() && launches == 0);
    clockNow += 6; serviceStop(); assert(g_stopPid == 42 && signals.empty() && launches == 0);
    processes[42].alive = false; serviceStop(); serviceStop();
    assert(!g_stopPid && launches == 1 && signals.empty());

    reset();
    // Unconfirmed exit stays bounded and cannot authorize a restart or a kill.
    processes[42] = Process{true, true, 100}; g_launchedDaemon = DaemonIdentity{42, 100}; beginStop(true);
    identityUnavailable = true; clockNow += 12; serviceStop();
    assert(!g_stopPid && !g_restartAfterStop && launches == 0 && signals.empty());
    assert(logs.find("exit unconfirmed") != std::string::npos);

    reset();
    // A verified wrong executable cancels immediately, and generation mismatch wins even if maps are unavailable.
    processes[42] = Process{true, true, 100}; g_launchedDaemon = DaemonIdentity{42, 100}; beginStop(true);
    processes[42].trusted = false; serviceStop();
    assert(!g_stopPid && !g_restartAfterStop && launches == 0 && signals.empty());
    reset(); processes[42] = Process{true, true, 100}; g_launchedDaemon = DaemonIdentity{42, 100}; beginStop(true);
    processes[42].started = 101; identityUnavailable = true; serviceStop();
    assert(!g_stopPid && !g_restartAfterStop && launches == 0 && signals.empty());

    reset();
    // Unknown kernel start time is never signal authority and remains bounded.
    processes[42] = Process{true, true, 100}; g_launchedDaemon = DaemonIdentity{42, 100}; beginStop(true);
    processes[42].started = 0; clockNow += 4; serviceStop(); assert(g_stopPid == 42 && signals.empty());
    clockNow += 8; serviceStop(); assert(!g_stopPid && launches == 0 && signals.empty());

    reset();
    // A late ready record is still the same process; Restart waits until that instance is actually gone.
    processes[42] = Process{true, true, 100}; g_launchedDaemon = DaemonIdentity{42, 100}; beginStop(true);
    record("idle 42 0 0 0 0\n"); clockNow += 1; serviceStop(); assert(g_stopPid == 42 && launches == 0);
    processes[42].alive = false; unlink(kStateFile); serviceStop();
    assert(!g_stopPid && launches == 1 && processes[43].alive);

    reset();
    // An independently started replacement must retain its record and must not be spawned a second time.
    processes[42] = Process{true, true, 100}; g_launchedDaemon = DaemonIdentity{42, 100}; beginStop(true);
    processes[42].alive = false; processes[43] = Process{true, true, 200}; record("idle 43 0 0 0 0\n");
    serviceStop(); assert(!g_stopPid && launches == 0 && shows == 1 && access(kStateFile, F_OK) == 0);

    reset();
    // An unknown older daemon can later publish a verified identity; only then may normal Stop escalate.
    pong = true; beginStop(false); assert(g_stopPid == -1);
    processes[42] = Process{true, true, 100}; record("starting 42 0 0 0 0\n");
    clockNow += 1; serviceStop(); assert(g_stopPid == 42 && signals.empty());
    processes[42].alive = false; serviceStop(); assert(!g_stopPid);
    puts("daemon state/start/stop: ownership, unknown PID, stale/reused PID, late initialization and restart PASS");
}
'''
with tempfile.TemporaryDirectory(prefix='nbt-daemon-stop-') as tmp:
    tmp = Path(tmp)
    cpp, binary = tmp / 'test.cpp', tmp / 'test'
    cpp.write_text(stand)
    subprocess.run([os.environ.get('HOST_CXX', 'c++'), '-std=c++11', '-Wall', '-Wextra',
                    str(cpp), '-o', str(binary)], check=True)
    subprocess.run([str(binary), str(tmp / 'state')], check=True)
