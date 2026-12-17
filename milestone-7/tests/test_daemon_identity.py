#!/usr/bin/env python3
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
"""Exercise the production QNX identity query with procfs/stat system calls substituted."""
import os
from pathlib import Path
import subprocess
import tempfile
source = (Path(__file__).resolve().parents[1] / 'rhmiapp/nbt_aad_app.cpp').read_text()
def block(signature):
    start = source.index(signature); brace = source.index('{', start); end, depth = brace + 1, 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}'); end += 1
    return source[start:end]
stand = r'''
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string>
'''
stand += block('struct DaemonIdentity {') + ';\n' + block('enum DaemonIdentityResult {') + ';\n'
stand += block('bool sameDaemonIdentity(') + '\n' + block('bool daemonExecutablePath(') + '\n'
stand += r'''
struct procfs_info { pid_t pid; uint64_t start_time; };
struct procfs_debuginfo { uintptr_t vaddr; char path[1]; };
namespace nbt { const char* daemonPath() { return "/opt/aa/nbt-aad"; } }
int opens, maps, stats, closed, failOpen, failInfo, failMap, failStat;
bool wrongInode;
procfs_info kernel;
std::string actualPath;
int fakeOpen(const char*, int) { ++opens; return failOpen ? -1 : 3; }
int fakeClose(int fd) { assert(fd == 3); ++closed; return 0; }
int fakeDevctl(int fd, int command, void* out, size_t, void*) {
    assert(fd == 3);
    if (command == 1) { if (failInfo) return 5; *(procfs_info*)out = kernel; return 0; }
    assert(command == 2); ++maps; if (failMap) return 5;
    strcpy(((procfs_debuginfo*)out)->path,"opt/aa/nbt-aad"); return 0;
}
int fakeStat(const char* path, struct stat* out) {
    ++stats; if (stats == failStat) return -1;
    if (stats == 2) actualPath = path;
    memset(out,0,sizeof(*out)); out->st_dev = 4; out->st_ino = stats == 2 && wrongInode ? 11 : 10; return 0;
}
#define __QNX__ 1
#define EOK 0
#define DCMD_PROC_INFO 1
#define DCMD_PROC_MAPDEBUG_BASE 2
#define open fakeOpen
#define close fakeClose
#define devctl fakeDevctl
#define stat(...) fakeStat(__VA_ARGS__)
'''
stand += block('DaemonIdentityResult queryDaemonIdentity(') + '\n' + block('bool readDaemonIdentity(') + '\n'
stand += r'''
void reset() { opens=maps=stats=closed=failOpen=failInfo=failMap=failStat=0; wrongInode=false; kernel={42,100}; actualPath.clear(); }
int main() {
    DaemonIdentity out, captured={42,100};
    reset(); assert(queryDaemonIdentity(1,out,&captured)==IDENTITY_UNAVAILABLE && opens==0);
    reset(); failOpen=1; assert(queryDaemonIdentity(42,out,&captured)==IDENTITY_UNAVAILABLE && !out.pid);
    reset(); failInfo=1; assert(queryDaemonIdentity(42,out,&captured)==IDENTITY_UNAVAILABLE && maps==0 && closed==1);
    reset(); kernel.start_time=0; assert(queryDaemonIdentity(42,out,&captured)==IDENTITY_UNAVAILABLE && maps==0);
    reset(); kernel.start_time=101; failMap=1;
    assert(queryDaemonIdentity(42,out,&captured)==IDENTITY_OTHER && maps==0 && out.started==101 && closed==1);
    reset(); kernel.pid=43; assert(queryDaemonIdentity(42,out,&captured)==IDENTITY_OTHER && maps==0);
    reset(); failMap=1; assert(queryDaemonIdentity(42,out,&captured)==IDENTITY_UNAVAILABLE && out.started==100);
    for (int failure=1; failure<=2; ++failure) {
        reset(); failStat=failure; assert(queryDaemonIdentity(42,out,&captured)==IDENTITY_UNAVAILABLE);
    }
    reset(); wrongInode=true; assert(queryDaemonIdentity(42,out,&captured)==IDENTITY_OTHER);
    reset(); assert(queryDaemonIdentity(42,out,&captured)==IDENTITY_VERIFIED && actualPath=="/opt/aa/nbt-aad");
    reset(); assert(readDaemonIdentity(42,out));
    reset(); failMap=1; assert(!readDaemonIdentity(42,out));
    reset(); wrongInode=true; assert(!readDaemonIdentity(42,out));
    puts("QNX identity query: generation before maps, transient procfs/stat, wrong executable, strict wrapper PASS");
}
'''
with tempfile.TemporaryDirectory(prefix='nbt-daemon-identity-') as tmp:
    tmp=Path(tmp); cpp=tmp/'test.cpp'; binary=tmp/'test'; cpp.write_text(stand)
    subprocess.run([os.environ.get('HOST_CXX','c++'),'-std=c++11','-Wall','-Wextra',str(cpp),'-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
