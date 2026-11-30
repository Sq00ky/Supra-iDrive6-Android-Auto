#!/usr/bin/env python3
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
"""Exercise the actual partial-video and renderer cleanup, substituting only OS resources."""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]


def function(path, signature):
    source = (root / path).read_text()
    start = source.index(signature)
    end = source.index('{', start) + 1
    depth = 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]


stand = r'''
#include <assert.h>
#include <signal.h>
#include <stdio.h>
#include <pthread.h>
#include <vector>
int contexts = 0, windows = 0, signals = 0, closes = 0;
bool factoryAlive = true;
std::vector<int> order;
int fakeSystem(const char*) { return 0; }
void* fakeDlsym(void*, const char*) { return 0; }
int fakeDlclose(void*) { ++closes; return 0; }
int fakeUsleep(unsigned) { return 0; }
int name_close(int) { return 0; }
int screen_destroy_window(void*) { ++windows; order.push_back(1); return 0; }
int screen_destroy_context(void*) { ++contexts; order.push_back(2); return 0; }
namespace nbt { namespace mmr {
class Launcher {
public:
    int pid_; bool live;
    Launcher() : pid_(0), live(false) {}
    bool alive() { if (!live) pid_ = 0; return live; }
    bool owns() const { return pid_ > 0; }
    void forget() { pid_ = 0; live = false; }
    void stop();
};
} }
nbt::mmr::Launcher* owned;
int fakeKill(int pid, int sig) {
    assert(owned && pid == owned->pid_ && pid == 71 && sig == SIGTERM);
    ++signals; order.push_back(3); owned->live = false; return 0;
}
#define system fakeSystem
#define dlsym fakeDlsym
#define dlclose fakeDlclose
#define usleep fakeUsleep
#define kill fakeKill
namespace nbt { namespace mmr {
'''
stand += function('src/mmr_launch.cpp', 'void Launcher::stop()')
stand += r'''
} }
namespace nbt {
class VideoManager {
public:
    bool is_initialized_, accepting_, window_ready_, worker_running_, cp_detached_;
    int mdev_fd_;
    void *mmr_lib_, *mmr_ctxt_, *mmr_cnx_, *cp_ctx_;
    pthread_mutex_t queue_mutex_, decoder_mutex_;
    pthread_cond_t queue_cond_;
    pthread_t worker_thread_;
    std::vector<int> frame_queue_;
    struct { void *win, *ctx, *buf; } sink_;
    mmr::Launcher mmr_launch_;
    VideoManager() : is_initialized_(true), accepting_(false), window_ready_(false), worker_running_(false),
        cp_detached_(false), mdev_fd_(-1), mmr_lib_(0), mmr_ctxt_(0), mmr_cnx_(0), cp_ctx_(0), worker_thread_(0) {
        pthread_mutex_init(&queue_mutex_, 0); pthread_mutex_init(&decoder_mutex_, 0); pthread_cond_init(&queue_cond_, 0);
        sink_.win = sink_.ctx = sink_.buf = 0;
    }
    ~VideoManager() { stop(); pthread_mutex_destroy(&queue_mutex_); pthread_mutex_destroy(&decoder_mutex_); pthread_cond_destroy(&queue_cond_); }
    void setVisible(bool) {}
    bool reattachFactoryContext(const char*) { return true; }
    void stop();
};
'''
stand += function('src/video_manager.cpp', 'void VideoManager::stop()')
stand += r'''
}
int main() {
    // A context allocated before window creation failed is released exactly once.
    { nbt::VideoManager v; v.sink_.ctx = (void*)1; v.stop(); v.stop();
      assert(!v.is_initialized_ && !v.sink_.ctx && contexts == 1 && windows == 0 && signals == 0); }
    contexts = windows = closes = 0; order.clear();
    // Cancellation in the MMR wait closes partial resources before stopping only our own renderer.
    { nbt::VideoManager v; v.sink_.ctx = (void*)1; v.sink_.win = (void*)2; v.sink_.buf = (void*)3;
      v.mmr_lib_ = (void*)4; v.mmr_launch_.pid_ = 71; v.mmr_launch_.live = true; owned = &v.mmr_launch_;
      v.stop(); v.stop();
      assert(contexts == 1 && windows == 1 && closes == 1 && signals == 1);
      assert(order.size() == 3 && order[0] == 1 && order[1] == 2 && order[2] == 3);
      assert(!v.is_initialized_ && !v.sink_.ctx && !v.sink_.win && !v.sink_.buf && !v.mmr_launch_.owns()); }
    signals = 0; owned = 0;
    // The head unit's factory renderer is not owned by VideoManager and survives cleanup.
    { nbt::VideoManager v; v.mmr_lib_ = (void*)4; v.stop(); assert(signals == 0 && factoryAlive); }
    puts("partial startup cleanup: context/window idempotence, owned renderer stopped, factory renderer untouched PASS");
}
'''
with tempfile.TemporaryDirectory(prefix='nbt-video-stop-') as tmp:
    tmp = Path(tmp)
    cpp, binary = tmp / 'test.cpp', tmp / 'test'
    cpp.write_text(stand)
    subprocess.run([os.environ.get('HOST_CXX', 'c++'), '-std=c++11', '-Wall', '-Wextra',
                    str(cpp), '-pthread', '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
