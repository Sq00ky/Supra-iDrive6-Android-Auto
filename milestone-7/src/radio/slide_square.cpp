// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "radio/slide_square.hpp"

#include <limits.h>
#include <new>
#include <string.h>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_NO_SIMD
#define STBI_NO_THREAD_LOCALS

#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO

#if defined(__GNUC__)
#if __GNUC__ > 4 || (__GNUC__ == 4 && __GNUC_MINOR__ >= 6)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#include "../../third_party/stb/stb_image.h"
#include "../../third_party/stb/stb_image_write.h"
#if defined(__GNUC__) && (__GNUC__ > 4 || (__GNUC__ == 4 && __GNUC_MINOR__ >= 6))
#pragma GCC diagnostic pop
#endif

namespace nbt {

namespace {

struct StbiImage {
    unsigned char* px;
    explicit StbiImage(unsigned char* p) : px(p) {}
    ~StbiImage() { reset(); }
    void reset() {
        if (px) {
            stbi_image_free(px);
            px = NULL;
        }
    }
private:
    StbiImage(const StbiImage&);
    StbiImage& operator=(const StbiImage&);
};

void appendJpegBytes(void* ctx, void* data, int size) {
    if (!data || size <= 0) return;
    std::vector<uint8_t>* out = static_cast<std::vector<uint8_t>*>(ctx);
    const uint8_t* p = static_cast<const uint8_t*>(data);
    if (size == 1) {
        out->push_back(*p);
        return;
    }
    out->insert(out->end(), p, p + size);
}

void edgeMedianRgb(const uint8_t* rgb, int w, int x0, int x1, int y0, int y1, uint8_t out[3]) {
    unsigned hist[3][256];
    memset(hist, 0, sizeof(hist));
    for (int y = y0; y < y1; ++y) {
        const uint8_t* row = rgb + (size_t)y * (size_t)w * 3;
        for (int x = x0; x < x1; ++x) {
            const uint8_t* p = row + (size_t)x * 3;
            ++hist[0][p[0]];
            ++hist[1][p[1]];
            ++hist[2][p[2]];
        }
    }
    const unsigned mid = (unsigned)(x1 - x0) * (unsigned)(y1 - y0) / 2;
    for (int c = 0; c < 3; ++c) {
        unsigned seen = 0;
        uint8_t val = 0;
        for (int v = 0; v < 256; ++v) {
            seen += hist[c][v];
            if (seen > mid) {
                val = (uint8_t)v;
                break;
            }
        }
        out[c] = val;
    }
}

void fillSpan(uint8_t* dst, int pixels, const uint8_t rgb[3]) {
    const uint8_t r = rgb[0], g = rgb[1], b = rgb[2];
    if (r == g && g == b) {
        memset(dst, r, (size_t)pixels * 3);
        return;
    }
    for (int i = 0; i < pixels; ++i) {
        dst[0] = r;
        dst[1] = g;
        dst[2] = b;
        dst += 3;
    }
}

}  // namespace

bool decodeRgb(const uint8_t* data, size_t len, std::vector<uint8_t>& rgb, int& w, int& h) {
    rgb.clear();
    w = 0;
    h = 0;
    if (!data || len == 0 || len > (size_t)INT_MAX) return false;
    int iw = 0, ih = 0, comp = 0;
    if (!stbi_info_from_memory(data, (int)len, &iw, &ih, &comp) || iw <= 0 || ih <= 0) return false;
    if (iw > kSlideMaxSide || ih > kSlideMaxSide) return false;
    int dw = 0, dh = 0;
    StbiImage img(stbi_load_from_memory(data, (int)len, &dw, &dh, &comp, 3));
    if (!img.px || dw <= 0 || dh <= 0) return false;
    rgb.assign(img.px, img.px + (size_t)dw * (size_t)dh * 3);
    w = dw;
    h = dh;
    return true;
}

bool encodeJpeg(const std::vector<uint8_t>& px, int w, int h, int comp, int quality, std::vector<uint8_t>& out) {
    out.clear();
    if (w <= 0 || h <= 0 || (comp != 1 && comp != 3)) return false;
    if (px.size() < (size_t)w * (size_t)h * (size_t)comp) return false;
    if (!stbi_write_jpg_to_func(&appendJpegBytes, &out, w, h, comp, &px[0], quality) || out.empty()) {
        out.clear();
        return false;
    }
    return true;
}

SquareSlide squareSlide(const uint8_t* jpeg, size_t len) {
    SquareSlide out;
    if (!jpeg || len == 0 || len > (size_t)INT_MAX) return out;

    int w = 0, h = 0, comp = 0;
    if (!stbi_info_from_memory(jpeg, (int)len, &w, &h, &comp) || w <= 0 || h <= 0) return out;
    if (w > kSlideMaxSide || h > kSlideMaxSide) {
        out.result = SquareSlide::kTooLarge;
        out.srcW = w;
        out.srcH = h;
        return out;
    }
    if (w == h) {
        out.result = SquareSlide::kAlreadySquare;
        out.srcW = w;
        out.srcH = h;
        return out;
    }

    int dw = 0, dh = 0;
    StbiImage img(stbi_load_from_memory(jpeg, (int)len, &dw, &dh, &comp, 3));
    if (!img.px || dw <= 0 || dh <= 0) return out;
    w = dw;
    h = dh;

    const int side = w > h ? w : h;
    out.srcW = w;
    out.srcH = h;
    try {
        std::vector<uint8_t> canvas((size_t)side * (size_t)side * 3);
        if (w > h) {
            const int rows = h >= 2 ? 2 : 1;
            uint8_t topColor[3], bottomColor[3];
            edgeMedianRgb(img.px, w, 0, w, 0, rows, topColor);
            edgeMedianRgb(img.px, w, 0, w, h - rows, h, bottomColor);
            const int top = (side - h) / 2;
            const int bottom = side - top - h;
            fillSpan(&canvas[0], top * side, topColor);
            memcpy(&canvas[(size_t)top * (size_t)side * 3], img.px, (size_t)w * (size_t)h * 3);
            fillSpan(&canvas[(size_t)(top + h) * (size_t)side * 3], bottom * side, bottomColor);
        } else {
            const int cols = w >= 2 ? 2 : 1;
            uint8_t leftColor[3], rightColor[3];
            edgeMedianRgb(img.px, w, 0, cols, 0, h, leftColor);
            edgeMedianRgb(img.px, w, w - cols, w, 0, h, rightColor);
            const int left = (side - w) / 2;
            const int right = side - left - w;
            for (int y = 0; y < h; ++y) {
                uint8_t* dst = &canvas[(size_t)y * (size_t)side * 3];
                fillSpan(dst, left, leftColor);
                memcpy(dst + (size_t)left * 3, img.px + (size_t)y * (size_t)w * 3, (size_t)w * 3);
                fillSpan(dst + (size_t)(left + w) * 3, right, rightColor);
            }
        }
        img.reset();

        out.jpeg.reserve(len);
        if (!encodeJpeg(canvas, side, side, 3, kSlideJpegQuality, out.jpeg)) {
            out.result = SquareSlide::kEncodeFailed;
            return out;
        }
    } catch (const std::bad_alloc&) {
        out.jpeg.clear();
        out.result = SquareSlide::kEncodeFailed;
        return out;
    }
    out.result = SquareSlide::kPadded;
    return out;
}

}  // namespace nbt
