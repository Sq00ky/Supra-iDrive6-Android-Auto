// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// slide_square: pads non-square DAB slideshow JPEGs to a square with their edge colours.
#include "radio/slide_square.hpp"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>

using namespace nbt;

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

static void testPadsLandscape() {
    std::vector<uint8_t> px = makeRgb(320, 240, 20, 40, 200);
    fillRows(px, 320, 0, 2, 255, 255, 255);
    fillRows(px, 320, 238, 240, 255, 183, 26);
    const std::vector<uint8_t> rgb = padAndDecode(encodeRgb95(px, 320, 240), 320, 240);
    assert(nearColor(rgb, 320, 160, 10, 255, 255, 255));
    assert(nearColor(rgb, 320, 160, 310, 255, 183, 26));
    assert(nearColor(rgb, 320, 160, 160, 20, 40, 200));
    assert(nearColor(rgb, 320, 160, 45, 20, 40, 200));
}

static void testPadsPortrait() {
    std::vector<uint8_t> px = makeRgb(240, 320, 20, 40, 200);
    fillCols(px, 240, 320, 0, 2, 220, 20, 20);
    fillCols(px, 240, 320, 238, 240, 20, 200, 40);
    const std::vector<uint8_t> rgb = padAndDecode(encodeRgb95(px, 240, 320), 240, 320);
    assert(nearColor(rgb, 320, 10, 160, 220, 20, 20));
    assert(nearColor(rgb, 320, 310, 160, 20, 200, 40));
    assert(nearColor(rgb, 320, 160, 160, 20, 40, 200));
}

static void testOddDifference() {
    std::vector<uint8_t> px = makeRgb(320, 239, 20, 40, 200);
    fillRows(px, 320, 0, 2, 255, 255, 255);
    fillRows(px, 320, 237, 239, 255, 183, 26);
    const std::vector<uint8_t> rgb = padAndDecode(encodeRgb95(px, 320, 239), 320, 239);
    assert(nearColor(rgb, 320, 160, 0, 255, 255, 255));
    assert(nearColor(rgb, 320, 160, 319, 255, 183, 26));
    assert(nearColor(rgb, 320, 160, 45, 20, 40, 200));
    assert(nearColor(rgb, 320, 160, 285, 255, 183, 26));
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
    std::vector<uint8_t> px(320 * 240, 120);
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 320; ++x) px[y * 320 + x] = 200;
    for (int y = 238; y < 240; ++y)
        for (int x = 0; x < 320; ++x) px[y * 320 + x] = 40;
    std::vector<uint8_t> src;
    assert(encodeJpeg(px, 320, 240, 1, 95, src));
    const std::vector<uint8_t> rgb = padAndDecode(src, 320, 240);
    assert(nearColor(rgb, 320, 160, 10, 200, 200, 200));
    assert(nearColor(rgb, 320, 160, 310, 40, 40, 40));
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
    testPadsLandscape();
    testPadsPortrait();
    testOddDifference();
    testTinyImage();
    testMedianIgnoresEdgeText();
    testGrayscaleInput();
    testSquareUnchanged();
    testUndecodable();
    testTooLarge();
    testSmallerThanSource();
    testDeterministic();
    printf("test_slide_square ok\n");
    return 0;
}
