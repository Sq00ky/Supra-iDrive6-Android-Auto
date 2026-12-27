// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: LayerManager changes through a fake libilmClient (src/lm_client.hpp).
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
#include <string>
static std::string calls;       // since the last take()
static const char* failAt = ""; // name of the call that returns 5
static bool noLibrary = false, noRects = false;
static int note(const char* name, const std::string& args) { calls += name + args + ";"; return strcmp(name, failAt) ? 0 : 5; }
static std::string num(long v) { char b[24]; snprintf(b, sizeof(b), " %ld", v); return b; }
static int fakeInit() { return note("init", ""); }
static int fakeDestroy() { return note("destroy", ""); }
static int fakeCommit() { return note("commit", ""); }
static int fakeVis(unsigned s, unsigned v) { return note("vis", num(s) + num(v)); }
static int fakeOrder(unsigned l, const unsigned* p, unsigned n) {
    std::string a = num(l);
    for (unsigned i = 0; i < n; ++i) a += num(p[i]);
    return note("order", a);
}
static int fakeSrc(unsigned s, int x, int y, int w, int h) { return note("src", num(s) + num(x) + num(y) + num(w) + num(h)); }
static int fakeDst(unsigned s, int x, int y, int w, int h) { return note("dst", num(s) + num(x) + num(y) + num(w) + num(h)); }
static void* fakeOpen(const char*, int) { return noLibrary ? NULL : (void*)1; }
static int fakeClose(void*) { return note("close", ""); }
static char* fakeError() { return NULL; }
static void* fakeSym(void*, const char* n) {
    if (!strcmp(n, "ilm_init")) return (void*)fakeInit;
    if (!strcmp(n, "ilm_destroy")) return (void*)fakeDestroy;
    if (!strcmp(n, "ilm_commitChanges")) return (void*)fakeCommit;
    if (!strcmp(n, "ilm_surfaceSetVisibility")) return (void*)fakeVis;
    if (!strcmp(n, "ilm_layerSetRenderOrder")) return (void*)fakeOrder;
    if (!noRects && !strcmp(n, "ilm_surfaceSetSourceRectangle")) return (void*)fakeSrc;
    if (!noRects && !strcmp(n, "ilm_surfaceSetDestinationRectangle")) return (void*)fakeDst;
    return NULL;
}
#define dlopen fakeOpen
#define dlsym fakeSym
#define dlclose fakeClose
#define dlerror fakeError
#include "lm_client.hpp"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
static std::string take() { std::string s = calls; calls.clear(); return s; }

static bool hide(nbt::LmClient& c) {
    if (!c.begin("hide")) return false;
    c.renderOrder(0x80000000u, "0x100");
    c.visibility(256, true);
    c.visibility(1282, false);
    return c.commit();
}
static bool show(nbt::LmClient& c) {
    if (!c.begin("show")) return false;
    c.renderOrder(0x80000000u, "0x501,0x502");
    c.source(1282, 0, 0, 1280, 480);
    c.destination(1282, 1, 2, 3, 4);
    c.visibility(256, false);
    c.visibility(1282, true);
    return c.commit();
}

int main() {
    const std::string hidden = "order 2147483648 256;vis 256 1;vis 1282 0;commit;";
    {
        nbt::LmClient c;
        CHECK(hide(c)); CHECK(take() == "init;" + hidden);
        CHECK(show(c));   // same connection
        CHECK(take() == "order 2147483648 1281 1282;src 1282 0 0 1280 480;dst 1282 1 2 3 4;vis 256 0;vis 1282 1;commit;");
        failAt = "vis";   // nothing after the error, never committed, connection dropped
        CHECK(!hide(c)); CHECK(take() == "order 2147483648 256;vis 256 1;destroy;");
        failAt = "commit";
        CHECK(!hide(c)); CHECK(take() == "init;" + hidden + "destroy;");
        failAt = "";      // a success clears the count
        CHECK(hide(c)); CHECK(take() == "init;" + hidden);
        CHECK(c.begin("bad order")); c.renderOrder(1, "0x501,oops"); CHECK(!c.commit()); CHECK(take() == "destroy;");
    }
    CHECK(take().empty());   // not connected any more: nothing to destroy
    {
        nbt::LmClient c;
        failAt = "init";
        for (int i = 0; i < 5; ++i) CHECK(!hide(c));
        CHECK(take() == "init;");   // never a second ilm_init, and no ilm_destroy
        failAt = "";
        CHECK(!hide(c)); CHECK(take().empty());
    }
    {
        nbt::LmClient c;
        failAt = "commit";
        for (int i = 0; i < 5; ++i) CHECK(!hide(c));
        const std::string once = "init;" + hidden + "destroy;";
        CHECK(take() == once + once + once);   // gives up after three in a row
        failAt = "";
        CHECK(!hide(c)); CHECK(take().empty());
    }
    {
        noRects = true;
        nbt::LmClient c;
        CHECK(!show(c)); take();
        CHECK(hide(c));
        noRects = false;
    }
    CHECK(take() == "init;" + hidden + "destroy;");
    {
        noLibrary = true;
        nbt::LmClient c;
        CHECK(!hide(c)); CHECK(take().empty());
        noLibrary = false;
    }
    if (fails) return 1;
    printf("test_lm_client OK\n");
    return 0;
}
