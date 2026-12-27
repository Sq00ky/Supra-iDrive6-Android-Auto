// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef LM_CLIENT_HPP
#define LM_CLIENT_HPP

// LayerManager changes through BMW's libilmClient, the library LayerManagerControl itself is built on: no process to
// start, a real error code from every call, and all changes appear together with one commit.
//
// ilm_init()/ilm_destroy() act on the whole process, so the daemon has ONE LmClient. Main thread only.
// Use: begin(), the changes, commit(). After the first error the rest is skipped and nothing is committed; the caller
// then falls back to LayerManagerControl.
// A failed ilm_init() is final: when the service refuses the handshake, the library's two threads keep running, and a
// second ilm_init() would set up their queues again under them. ilm_destroy() is no way out: after a failure before the
// threads exist it cancels whatever thread ids it stored last (F30 firmware, disassembled 2026-12-29).
// Plain C++98, host-testable (tests/test_lm_client.cpp).

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>

namespace nbt {

class LmClient {
    typedef int (*NoArgs)();
    typedef int (*Visibility)(unsigned, unsigned);
    typedef int (*RenderOrder)(unsigned, const unsigned*, unsigned);
    typedef int (*Rectangle)(unsigned, int, int, int, int);
public:
    enum { kGiveUpAfter = 3, kNoSuchCall = -1000 };

    LmClient() : library_(NULL), init_(NULL), destroy_(NULL), commit_(NULL), visibility_(NULL), order_(NULL),
        source_(NULL), destination_(NULL), connected_(false), failures_(0), error_(0), what_("") {}
    ~LmClient() { disconnect(); }   // the library stays loaded: it has threads of its own

    // False: not available, use LayerManagerControl. what: for the log.
    bool begin(const char* what) {
        what_ = what;
        error_ = 0;
        if (failures_ >= kGiveUpAfter) return false;
        if (connected_) return true;
        if (!load()) {
            const char* why = dlerror();
            printf("[LayerManager] libilmClient not usable (%s): LayerManagerControl from now on\n", why ? why : "a call is missing");
            failures_ = kGiveUpAfter;
            return false;
        }
        const int rc = init_();
        if (rc) {
            failures_ = kGiveUpAfter;   // never a second try, see above
            fail("connect", 0, rc);
            return false;
        }
        connected_ = true;
        return true;
    }

    void visibility(unsigned surface, bool on) {
        if (!error_) check(on ? "show surface" : "hide surface", surface, visibility_(surface, on ? 1 : 0));
    }
    void source(unsigned surface, int x, int y, int w, int h) {
        if (!error_) check("source region of surface", surface, source_ ? source_(surface, x, y, w, h) : (int)kNoSuchCall);
    }
    void destination(unsigned surface, int x, int y, int w, int h) {
        if (!error_) check("destination region of surface", surface, destination_ ? destination_(surface, x, y, w, h) : (int)kNoSuchCall);
    }
    void renderOrder(unsigned layer, const unsigned* surfaces, unsigned n) {
        if (!error_) check("render order of layer", layer, order_(layer, surfaces, n));
    }
    // The order as LayerManagerControl takes it: "0x501,0x502".
    void renderOrder(unsigned layer, const char* list) {
        unsigned ids[8], n = 0;
        while (*list && n < 8) {
            char* end = NULL;
            ids[n] = (unsigned)strtoul(list, &end, 0);
            if (end == list) break;
            ++n;
            list = *end == ',' ? end + 1 : end;
        }
        // An incomplete list would drop surfaces from the layer.
        if (*list || !n) { if (!error_) check("render order text for layer", layer, kNoSuchCall); return; }
        renderOrder(layer, ids, n);
    }

    bool commit() {
        if (!error_) check("commit", 0, commit_());
        if (error_) return false;
        failures_ = 0;
        return true;
    }

private:
    bool load() {
        if (library_) return true;
        dlerror();
        void* l = dlopen("/opt/sys/lib/libilmClient.gpp.so.1", RTLD_NOW | RTLD_LOCAL);
        if (!l) return false;
        init_ = (NoArgs)dlsym(l, "ilm_init");
        destroy_ = (NoArgs)dlsym(l, "ilm_destroy");
        commit_ = (NoArgs)dlsym(l, "ilm_commitChanges");
        visibility_ = (Visibility)dlsym(l, "ilm_surfaceSetVisibility");
        order_ = (RenderOrder)dlsym(l, "ilm_layerSetRenderOrder");
        source_ = (Rectangle)dlsym(l, "ilm_surfaceSetSourceRectangle");             // may be missing: only show needs them
        destination_ = (Rectangle)dlsym(l, "ilm_surfaceSetDestinationRectangle");
        if (!init_ || !destroy_ || !commit_ || !visibility_ || !order_) { dlclose(l); return false; }
        library_ = l;
        return true;
    }
    void check(const char* step, unsigned id, int rc) { if (rc) fail(step, id, rc); }
    void fail(const char* step, unsigned id, int rc) {
        error_ = rc;
        ++failures_;
        printf("[LayerManager] %s through libilmClient failed at: %s 0x%x, error %d%s\n", what_, step, id, rc,
               failures_ >= kGiveUpAfter ? " (LayerManagerControl from now on)" : "");
        disconnect();   // also throws away what was set but not committed
    }
    void disconnect() {
        if (connected_) destroy_();
        connected_ = false;
    }

    void* library_;
    NoArgs init_, destroy_, commit_;
    Visibility visibility_;
    RenderOrder order_;
    Rectangle source_, destination_;
    bool connected_;
    int failures_;      // in a row
    int error_;         // first error since begin()
    const char* what_;

    LmClient(const LmClient&);
    LmClient& operator=(const LmClient&);
};

} // namespace nbt

#endif // LM_CLIENT_HPP
