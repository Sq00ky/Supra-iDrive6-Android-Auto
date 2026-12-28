// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// slide_square: pads non-square DAB slideshow JPEGs to a square with their edge colours, landscape ones only at the top.
#include "radio/slide_square.hpp"

#include <assert.h>
#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <vector>

using namespace nbt;

static size_t gFailNewAt = 0;

__attribute__((noinline)) void* operator new(size_t n) {
    if (gFailNewAt && n >= gFailNewAt) throw std::bad_alloc();
    void* p = malloc(n ? n : 1);
    if (!p) throw std::bad_alloc();
    return p;
}

__attribute__((noinline)) void operator delete(void* p) throw() { free(p); }

static std::vector<uint8_t> makeRgb(int w, int h, uint8_t r, uint8_t g, uint8_t b) {
    std::vector<uint8_t> px((size_t)w * (size_t)h * 3);
    for (int i = 0; i < w * h; ++i) {
        px[i * 3 + 0] = r;
        px[i * 3 + 1] = g;
        px[i * 3 + 2] = b;
    }
    return px;
}

static void setPixel(std::vector<uint8_t>& px, int w, int x, int y, uint8_t r, uint8_t g, uint8_t b) {
    const size_t i = ((size_t)y * (size_t)w + (size_t)x) * 3;
    px[i + 0] = r;
    px[i + 1] = g;
    px[i + 2] = b;
}

static void fillRows(std::vector<uint8_t>& px, int w, int y0, int y1, uint8_t r, uint8_t g, uint8_t b) {
    for (int y = y0; y < y1; ++y)
        for (int x = 0; x < w; ++x) setPixel(px, w, x, y, r, g, b);
}

static void fillCols(std::vector<uint8_t>& px, int w, int h, int x0, int x1, uint8_t r, uint8_t g, uint8_t b) {
    for (int y = 0; y < h; ++y)
        for (int x = x0; x < x1; ++x) setPixel(px, w, x, y, r, g, b);
}

static bool nearColor(const std::vector<uint8_t>& rgb, int w, int x, int y, int r, int g, int b) {
    const size_t i = ((size_t)y * (size_t)w + (size_t)x) * 3;
    const int dr = abs((int)rgb[i + 0] - r);
    const int dg = abs((int)rgb[i + 1] - g);
    const int db = abs((int)rgb[i + 2] - b);
    return dr <= 16 && dg <= 16 && db <= 16;
}

static std::vector<uint8_t> encodeRgb95(const std::vector<uint8_t>& px, int w, int h) {
    std::vector<uint8_t> out;
    assert(encodeJpeg(px, w, h, 3, 95, out));
    assert(!out.empty());
    return out;
}

static std::vector<uint8_t> padAndDecode(const std::vector<uint8_t>& src, int expectW, int expectH) {
    const SquareSlide s = squareSlide(&src[0], src.size());
    assert(s.result == SquareSlide::kPadded && s.srcW == expectW && s.srcH == expectH && !s.jpeg.empty());
    std::vector<uint8_t> rgb;
    int w = 0, h = 0;
    assert(decodeRgb(&s.jpeg[0], s.jpeg.size(), rgb, w, h));
    const int side = expectW > expectH ? expectW : expectH;
    assert(w == side && h == side);
    return rgb;
}

static int jpegComponents(const std::vector<uint8_t>& jpeg) {
    if (jpeg.size() < 4 || jpeg[0] != 0xFF || jpeg[1] != 0xD8) return 0;
    size_t i = 2;
    while (i + 4 <= jpeg.size()) {
        if (jpeg[i] != 0xFF) return 0;
        while (i < jpeg.size() && jpeg[i] == 0xFF) ++i;
        if (i >= jpeg.size()) return 0;
        const uint8_t marker = jpeg[i++];
        if (marker == 0xD9 || marker == 0xDA) break;
        if (i + 2 > jpeg.size()) return 0;
        const size_t segLen = ((size_t)jpeg[i] << 8) | jpeg[i + 1];
        if (segLen < 2 || i + segLen > jpeg.size()) return 0;
        if (marker == 0xC0 || marker == 0xC2) return segLen >= 8 ? (int)jpeg[i + 7] : 0;
        i += segLen;
    }
    return 0;
}

// Minimal baseline 1-component (SOF0 Nf=1) greyscale JPEG: top 8 rows = top, bottom 8 = bot, middle = mid.
static std::vector<uint8_t> makeGrayscaleJpeg(int w, int h, uint8_t top, uint8_t mid, uint8_t bot) {
    assert(w % 8 == 0 && h % 8 == 0 && h >= 24);
    std::vector<uint8_t> out;
    out.push_back(0xFF); out.push_back(0xD8);
    // DQT: precision 0, id 0, all 1s.
    out.push_back(0xFF); out.push_back(0xDB); out.push_back(0x00); out.push_back(0x43); out.push_back(0x00);
    for (int i = 0; i < 64; ++i) out.push_back(1);
    // SOF0: Nf = 1.
    out.push_back(0xFF); out.push_back(0xC0); out.push_back(0x00); out.push_back(0x0B); out.push_back(8);
    out.push_back((uint8_t)(h >> 8)); out.push_back((uint8_t)h);
    out.push_back((uint8_t)(w >> 8)); out.push_back((uint8_t)w);
    out.push_back(1); out.push_back(1); out.push_back(0x11); out.push_back(0);
    // DHT DC table 0: standard luminance DC codes (categories 0..11).
    static const uint8_t kDcBits[16] = {0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0};
    static const uint8_t kDcVals[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    static const uint16_t kDcCode[12] = {0x00, 0x02, 0x03, 0x04, 0x05, 0x06, 0x0E, 0x1E, 0x3E, 0x7E, 0xFE, 0x1FE};
    static const uint8_t kDcLen[12] = {2, 3, 3, 3, 3, 3, 4, 5, 6, 7, 8, 9};
    out.push_back(0xFF); out.push_back(0xC4); out.push_back(0x00); out.push_back(31); out.push_back(0x00);
    out.insert(out.end(), kDcBits, kDcBits + 16);
    out.insert(out.end(), kDcVals, kDcVals + 12);
    // DHT AC table 0: EOB (0x00) as 1-bit code 0.
    out.push_back(0xFF); out.push_back(0xC4); out.push_back(0x00); out.push_back(20); out.push_back(0x10);
    out.push_back(1);
    for (int i = 1; i < 16; ++i) out.push_back(0);
    out.push_back(0x00);
    // SOS: 1 component.
    out.push_back(0xFF); out.push_back(0xDA); out.push_back(0x00); out.push_back(0x08);
    out.push_back(1); out.push_back(1); out.push_back(0x00);
    out.push_back(0); out.push_back(63); out.push_back(0);

    uint32_t bitBuf = 0;
    int bitCount = 0;
    int prevDc = 0;
    const int bxCount = w / 8, byCount = h / 8;
    for (int by = 0; by < byCount; ++by) {
        const uint8_t level = by == 0 ? top : (by == byCount - 1 ? bot : mid);
        for (int bx = 0; bx < bxCount; ++bx) {
            const int dc = ((int)level - 128) * 8;
            const int diff = dc - prevDc;
            prevDc = dc;
            int mag = diff < 0 ? -diff : diff;
            int cat = 0;
            while (mag > 0) { ++cat; mag >>= 1; }
            bitBuf = (bitBuf << kDcLen[cat]) | kDcCode[cat];
            bitCount += kDcLen[cat];
            if (cat > 0) {
                const uint32_t extra = diff < 0 ? (uint32_t)(diff + (1 << cat) - 1) : (uint32_t)diff;
                bitBuf = (bitBuf << cat) | extra;
                bitCount += cat;
            }
            bitBuf <<= 1;  // AC EOB (1 bit = 0)
            bitCount += 1;
            while (bitCount >= 8) {
                bitCount -= 8;
                const uint8_t b = (uint8_t)((bitBuf >> bitCount) & 0xFF);
                out.push_back(b);
                if (b == 0xFF) out.push_back(0x00);
            }
        }
    }
    if (bitCount > 0) {
        const uint8_t b = (uint8_t)(((bitBuf << (8 - bitCount)) | ((1u << (8 - bitCount)) - 1u)) & 0xFF);
        out.push_back(b);
        if (b == 0xFF) out.push_back(0x00);
    }
    out.push_back(0xFF); out.push_back(0xD9);
    return out;
}

static void testPadsLandscapeAtTopOnly() {
    std::vector<uint8_t> px = makeRgb(320, 240, 20, 40, 200);
    fillRows(px, 320, 0, 2, 255, 255, 255);
    fillRows(px, 320, 224, 240, 255, 183, 26);
    const std::vector<uint8_t> rgb = padAndDecode(encodeRgb95(px, 320, 240), 320, 240);
    // Source row y lands on y + 80.
    assert(nearColor(rgb, 320, 160, 0, 255, 255, 255));
    assert(nearColor(rgb, 320, 160, 70, 255, 255, 255));
    assert(nearColor(rgb, 320, 160, 100, 20, 40, 200));
    assert(nearColor(rgb, 320, 160, 295, 20, 40, 200));
    assert(nearColor(rgb, 320, 160, 312, 255, 183, 26));
    assert(nearColor(rgb, 320, 160, 319, 255, 183, 26));
}

static void testTextReachesBottomEdge() {
    std::vector<uint8_t> px = makeRgb(320, 240, 255, 183, 26);
    for (int y = 224; y < 240; ++y)
        for (int x = 32; x < 96; ++x) setPixel(px, 320, x, y, 0, 0, 0);
    const std::vector<uint8_t> rgb = padAndDecode(encodeRgb95(px, 320, 240), 320, 240);
    assert(nearColor(rgb, 320, 64, 306, 0, 0, 0));
    assert(nearColor(rgb, 320, 64, 319, 0, 0, 0));
    assert(nearColor(rgb, 320, 160, 319, 255, 183, 26));
}

static void testPadsPortraitOnBothSides() {
    std::vector<uint8_t> px = makeRgb(240, 320, 20, 40, 200);
    fillCols(px, 240, 320, 0, 2, 220, 20, 20);
    fillCols(px, 240, 320, 238, 240, 20, 200, 40);
    const std::vector<uint8_t> rgb = padAndDecode(encodeRgb95(px, 240, 320), 240, 320);
    assert(nearColor(rgb, 320, 10, 160, 220, 20, 20));
    assert(nearColor(rgb, 320, 310, 160, 20, 200, 40));
    assert(nearColor(rgb, 320, 160, 160, 20, 40, 200));
}

static void testOddDifference() {
    std::vector<uint8_t> px = makeRgb(320, 239, 0, 0, 0);
    fillRows(px, 320, 0, 2, 255, 255, 255);
    fillRows(px, 320, 237, 239, 255, 183, 26);
    const std::vector<uint8_t> rgb = padAndDecode(encodeRgb95(px, 320, 239), 320, 239);
    assert(nearColor(rgb, 320, 160, 0, 255, 255, 255));
    // Bar of 81 rows: source rows 2..236 land on y = 83..317 (y = 82 is white, y = 318 is yellow).
    assert(rgb[(82 * 320 + 160) * 3] > 180);
    assert(rgb[(83 * 320 + 160) * 3] < 80);
    assert(rgb[(317 * 320 + 160) * 3] < 80);
    assert(rgb[(318 * 320 + 160) * 3] > 180);
    assert(rgb[(319 * 320 + 160) * 3] > 180);
}

static void testTinyImage() {
    std::vector<uint8_t> px = makeRgb(4, 2, 255, 255, 255);
    fillRows(px, 4, 1, 2, 255, 183, 26);
    padAndDecode(encodeRgb95(px, 4, 2), 4, 2);
    padAndDecode(encodeRgb95(makeRgb(2, 1, 20, 40, 200), 2, 1), 2, 1);
}

static void testMedianIgnoresEdgeText() {
    std::vector<uint8_t> px = makeRgb(320, 240, 20, 40, 200);
    fillRows(px, 320, 0, 2, 255, 255, 255);
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 64; ++x) setPixel(px, 320, x, y, 0, 0, 0);
    const std::vector<uint8_t> rgb = padAndDecode(encodeRgb95(px, 320, 240), 320, 240);
    assert(nearColor(rgb, 320, 160, 10, 255, 255, 255));
}

static void testGrayscaleInput() {
    const std::vector<uint8_t> src = makeGrayscaleJpeg(320, 240, 200, 120, 40);
    assert(jpegComponents(src) == 1);
    const SquareSlide s = squareSlide(&src[0], src.size());
    assert(s.result == SquareSlide::kPadded && s.srcW == 320 && s.srcH == 240 && !s.jpeg.empty());
    assert(jpegComponents(s.jpeg) == 3);
    std::vector<uint8_t> rgb;
    int w = 0, h = 0;
    assert(decodeRgb(&s.jpeg[0], s.jpeg.size(), rgb, w, h));
    assert(w == 320 && h == 320);
    assert(nearColor(rgb, 320, 160, 10, 200, 200, 200));
    assert(nearColor(rgb, 320, 160, 300, 120, 120, 120));
    assert(nearColor(rgb, 320, 160, 316, 40, 40, 40));
}

static void testSquareUnchanged() {
    const std::vector<uint8_t> src = encodeRgb95(makeRgb(128, 128, 40, 80, 120), 128, 128);
    const SquareSlide s = squareSlide(&src[0], src.size());
    assert(s.result == SquareSlide::kAlreadySquare && s.srcW == 128 && s.srcH == 128 && s.jpeg.empty());
}

static void testUndecodable() {
    std::vector<uint8_t> junk(104, 0x5A);
    junk[0] = 0xFF;
    junk[1] = 0xD8;
    junk[2] = 0xFF;
    junk[3] = 0xE0;
    const SquareSlide r1 = squareSlide(&junk[0], junk.size());
    assert(r1.result == SquareSlide::kUndecodable && r1.srcW == 0 && r1.srcH == 0 && r1.jpeg.empty());

    const std::vector<uint8_t> valid = encodeRgb95(makeRgb(320, 240, 30, 60, 90), 320, 240);
    assert(valid.size() > 200);
    const SquareSlide r2 = squareSlide(&valid[0], 200);
    assert(r2.result == SquareSlide::kUndecodable && r2.srcW == 0 && r2.srcH == 0 && r2.jpeg.empty());

    const SquareSlide r3 = squareSlide(NULL, 0);
    assert(r3.result == SquareSlide::kUndecodable && r3.srcW == 0 && r3.srcH == 0 && r3.jpeg.empty());
}

static void testTooLarge() {
    const std::vector<uint8_t> src = encodeRgb95(makeRgb(2100, 100, 50, 100, 150), 2100, 100);
    const SquareSlide s = squareSlide(&src[0], src.size());
    assert(s.result == SquareSlide::kTooLarge && s.srcW == 2100 && s.srcH == 100 && s.jpeg.empty());
}

static void testOomFallsBack() {
    const std::vector<uint8_t> src = encodeRgb95(makeRgb(320, 240, 20, 40, 200), 320, 240);
    gFailNewAt = 250000;
    const SquareSlide s = squareSlide(&src[0], src.size());
    gFailNewAt = 0;
    assert(s.result == SquareSlide::kEncodeFailed && s.srcW == 320 && s.srcH == 240 && s.jpeg.empty());
}

static void testSmallerThanSource() {
    std::vector<uint8_t> px(320 * 240 * 3);
    uint32_t seed = 0x12345678u;
    for (int y = 0; y < 240; ++y) {
        for (int x = 0; x < 320; ++x) {
            seed = seed * 1664525u + 1013904223u;
            const int n = (int)((seed >> 24) & 0x3F) - 32;
            int r = (x * 255) / 319 + n;
            int g = (y * 255) / 239 + n;
            int b = ((x + y) * 255) / 558 + n;
            if (r < 0) r = 0; else if (r > 255) r = 255;
            if (g < 0) g = 0; else if (g > 255) g = 255;
            if (b < 0) b = 0; else if (b > 255) b = 255;
            setPixel(px, 320, x, y, (uint8_t)r, (uint8_t)g, (uint8_t)b);
        }
    }
    const std::vector<uint8_t> src = encodeRgb95(px, 320, 240);
    const SquareSlide s = squareSlide(&src[0], src.size());
    assert(s.result == SquareSlide::kPadded && s.jpeg.size() < src.size());
}

static void testDeterministic() {
    std::vector<uint8_t> px = makeRgb(320, 240, 20, 40, 200);
    fillRows(px, 320, 0, 2, 255, 255, 255);
    fillRows(px, 320, 238, 240, 255, 183, 26);
    const std::vector<uint8_t> src = encodeRgb95(px, 320, 240);
    const SquareSlide a = squareSlide(&src[0], src.size());
    const SquareSlide b = squareSlide(&src[0], src.size());
    assert(a.result == SquareSlide::kPadded && b.result == SquareSlide::kPadded);
    assert(a.jpeg == b.jpeg);
}

int main() {
    testPadsLandscapeAtTopOnly();
    testTextReachesBottomEdge();
    testPadsPortraitOnBothSides();
    testOddDifference();
    testTinyImage();
    testMedianIgnoresEdgeText();
    testGrayscaleInput();
    testSquareUnchanged();
    testUndecodable();
    testTooLarge();
    testOomFallsBack();
    testSmallerThanSource();
    testDeterministic();
    printf("test_slide_square ok\n");
    return 0;
}
