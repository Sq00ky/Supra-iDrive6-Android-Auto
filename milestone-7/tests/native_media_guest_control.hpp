// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_NATIVE_MEDIA_GUEST_CONTROL_HPP
#define NBT_NATIVE_MEDIA_GUEST_CONTROL_HPP

// Instrumented offline RHMI build only. Never included in the production SO.
namespace nbt { namespace native_media {
namespace guest {
struct Control {
    pthread_t reader;
    void* appTimer;
    unsigned sequence, window, audioMode;
    unsigned app, root, controller, controllerVptr, controllerType, controllerTypeName;
    char action[32];
    char fixture[16];
    volatile int pending;
    bool started;
    Control() : appTimer(0), sequence(0), window(0), audioMode(0), app(0), root(0), controller(0),
        controllerVptr(0), controllerType(0), controllerTypeName(0), pending(0), started(false) {
        action[0] = 0;
        fixture[0] = 0;
    }
};
static Control control;

inline void result(int ok) {
    using namespace detail;
    char text[640];
    void* owner = pointer(0x038302c0 + 0xd4);
    const unsigned vptr = owner ? word((uintptr_t)owner + 0x33c) : 0;
    const int size = snprintf(text, sizeof(text),
        "sequence=%u\naction=%s\nresult=%d\nrunning=%u\ninstalled=%d\npending=%d\n"
        "stopping=%d\nstopped=%d\ncontent_vptr=%08x\nwindow=%08x\naudio_mode=%u\n"
        "app=%08x\nroot=%08x\ncontroller=%08x\ncontroller_vptr=%08x\ncontroller_type=%08x\ncontroller_type_name=%08x\nend=%u\n",
        control.sequence, control.action, ok, state.running ? 1u : 0u,
        __sync_fetch_and_add(&state.installed, 0), __sync_fetch_and_add(&state.pending, 0),
        __sync_fetch_and_add(&state.stopping, 0), __sync_fetch_and_add(&state.stopped, 0), vptr, control.window, control.audioMode,
        control.app, control.root, control.controller, control.controllerVptr, control.controllerType, control.controllerTypeName,
        control.sequence);
    int fd = open("/dev/shmem/nbt-aad-native-test-result", O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd >= 0) { write(fd, text, size); close(fd); }
    __sync_lock_test_and_set(&control.pending, 0);
}

static void onPartial(void*, unsigned, unsigned, unsigned short) {
    using namespace detail;
    void* owner = context();
    int ok = 0;
    if (state.getUnit() == state.unit && owner && state.saved) {
        // Simulate one native label updating while our artist is still in row1.
        ((SetText)0x0235a558)((char*)owner + 0x33c, 0, &state.originalText[0]);
        ok = 1;
    }
    result(ok);
}

static void onObserve(void*, unsigned, unsigned, unsigned short) {
    using namespace detail;
    void* app = state.unit ? pointer((uintptr_t)state.unit + 0x3e8) : 0;
    if (state.getUnit() != state.unit || !app || word((uintptr_t)app) != 0x02c8e9d0) {
        result(0); return;
    }
    control.window = ((CurrentWindow)0x00f83334)(app);
    control.audioMode = word((uintptr_t)app + 0x6d8);
    void* handle = pointer((uintptr_t)app + 0x18);
    if (!handle) { result(0); return; }
    // Build66 F87524..F87544 obtains the C352 root through this native handle method.
    typedef void* (*GetWindow)(void*, unsigned);
    GetWindow getWindow = (GetWindow)word(word((uintptr_t)handle) + 0xe8);
    void* root = getWindow ? getWindow(handle, 0xc352) : 0;
    void* controller = root ? pointer((uintptr_t)root + 0x20) : 0;
    if (!controller) { result(0); return; }
    control.app = (unsigned)(uintptr_t)app;
    control.root = (unsigned)(uintptr_t)root;
    control.controller = (unsigned)(uintptr_t)controller;
    control.controllerVptr = word((uintptr_t)controller);
    control.controllerType = control.controllerVptr ? word(control.controllerVptr - 4) : 0;
    control.controllerTypeName = control.controllerType ? word(control.controllerType + 4) : 0;
    result(1);
}

static void onFixture(void*, unsigned, unsigned, unsigned short) {
    using namespace detail;
    void* app = state.unit ? pointer((uintptr_t)state.unit + 0x3e8) : 0;
    if (state.getUnit() != state.unit || !app || word((uintptr_t)app) != 0x02c8e9d0 ||
        word((uintptr_t)app + 0x69c) != 0x02c8f858) { result(0); return; }
    unsigned mode = 49, window = 0;
    bool priority = false;
    if (!strcmp(control.fixture,"cp")) { mode=44; window=0xc49d; }
    else if (!strcmp(control.fixture,"radio")) { mode=1; window=0xc364; }
    else if (!strcmp(control.fixture,"active")) { mode=20; window=0xc43d; }
    else if (!strcmp(control.fixture,"closed")) { mode=44; }
    else if (!strcmp(control.fixture,"noaudio")) { window=0xc495; }
    else if (!strcmp(control.fixture,"priority")) { mode=44; window=0xc48d; priority=true; }
    else if (!strcmp(control.fixture,"rear")) { mode=50; window=0xc442; }
    else if (strcmp(control.fixture,"reset")) { result(0); return; }
    // Fault fixtures only: exact Build66 IC state, without a real radio/CarPlay transport.
    *(uint32_t*)((uintptr_t)app + 0x6d8) = mode;
    for (unsigned i=0;i<4;++i) *((unsigned char*)app + 0x8e2 + i) = i==0 && priority;
    if (window) ((void(*)(void*,unsigned,unsigned))0x00f863f4)(app,window,4000);
    else ((void(*)(void*))0x00f83688)(app);
    onObserve(0,0,0,0);
}

static void onCommand(void*, unsigned, unsigned, unsigned short) {
    using namespace detail;
    int ok = 1;
    if (!strcmp(control.action, "stop")) stop();
    else if (!strcmp(control.action, "start")) ok = start(state.log) ? 1 : 0;
    else if (!strcmp(control.action, "queue-stop")) { wake(); stop(); }
    else if (!strcmp(control.action, "partial")) {
        if (state.timer && state.setTimer(state.timer, &control, (void*)&onPartial, 0, 10, 0, 0) > 0) return;
        ok = 0;
    } else if (!strcmp(control.action, "status")) {
        if (state.timer && state.setTimer(state.timer, &control, (void*)&onObserve, 0, 10, 0, 0) > 0) return;
        ok = 0;
    } else if (!strcmp(control.action, "fixture")) {
        if (state.timer && state.setTimer(state.timer, &control, (void*)&onFixture, 0, 10, 0, 0) > 0) return;
        ok = 0;
    } else ok = 0;
    result(ok);
}

static void* reader(void*) {
    unsigned last = 0;
    for (;;) {
        if (!__sync_fetch_and_add(&control.pending, 0)) {
            int fd = open("/dev/shmem/nbt-aad-native-test-command", O_RDONLY | O_NONBLOCK);
            if (fd >= 0) {
                char line[96]; const ssize_t size = read(fd, line, sizeof(line) - 1); close(fd);
                if (size > 0) {
                    line[size] = 0;
                    unsigned sequence = 0; char action[32], fixture[16] = "";
                    if (sscanf(line, "%u %31s %15s", &sequence, action, fixture) >= 2 && sequence && sequence != last) {
                        last = sequence;
                        control.sequence = sequence; strcpy(control.action, action);
                        strcpy(control.fixture, fixture);
                        __sync_lock_test_and_set(&control.pending, 1);
                        if (detail::state.setTimer(control.appTimer, &control, (void*)&onCommand, 0, 10, 0, 0) <= 0)
                            result(0);
                    }
                }
            }
        }
        usleep(20000);
    }
    return 0;
}
} // namespace guest

inline void guestStart(void* appUnit) {
    if (guest::control.started) return;
    guest::control.appTimer = ((detail::GetTimer)(*(void***)appUnit)[3])(appUnit);
    if (!guest::control.appTimer) return;
    guest::control.started = pthread_create(&guest::control.reader, 0, &guest::reader, 0) == 0;
}
} }
#endif
