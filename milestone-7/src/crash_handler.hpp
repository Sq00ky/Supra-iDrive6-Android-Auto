// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CRASH_HANDLER_HPP
#define CRASH_HANDLER_HPP

#include <stddef.h>

namespace nbt {

// Last-known-position breadcrumbs, written with plain stores from any thread and
// printed by the fatal-signal handler (so a crash log says where we were).
extern volatile int g_crumb_stage;     // coarse stage id (see aa_session.cpp)
extern volatile int g_crumb_channel;   // last AA channel number received
extern volatile int g_crumb_msg;       // last AA message id received

// Line-buffer stdout (logs survive a crash), ignore SIGPIPE (a send() to a phone that
// just closed would otherwise kill the process silently) and install fatal-signal
// reporting. Call first thing in main().
void installProcessGuards();

// Optional: called from the fatal-signal handler before the report, so a feature can undo an outside effect (kombi_nav
// clears a cluster/HUD arrow). Must be async-signal-safe.
extern void (*volatile g_fatal_hook)();

// Optional: the async log (async_log.hpp). When set, the fatal-signal handler hands its report to this instead of
// write(1): queued lines first, then the report, then the USB copy. Must be async-signal-safe.
extern void (*volatile g_crash_log)(const char* report, size_t n);

} // namespace nbt

#endif
