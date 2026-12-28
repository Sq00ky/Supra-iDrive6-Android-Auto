// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
// Pads non-square DAB slideshow JPEGs to a square with their edge colours: a landscape slide sits at the bottom (bar
// only above it), a portrait one in the centre.
#include <stddef.h>
#include <stdint.h>
#include <vector>

namespace nbt {

enum { kSlideJpegQuality = 85, kSlideMaxSide = 2048 };

struct SquareSlide {
    enum Result { kPadded, kAlreadySquare, kUndecodable, kTooLarge, kEncodeFailed };
    Result result;
    int srcW, srcH;              // 0 when undecodable
    std::vector<uint8_t> jpeg;   // the padded JPEG; empty unless kPadded
    SquareSlide() : result(kUndecodable), srcW(0), srcH(0) {}
};

SquareSlide squareSlide(const uint8_t* jpeg, size_t len);

// Rows top to bottom; decodeRgb always gives 3 bytes per pixel, encodeJpeg takes comp 1 (grey) or 3 (RGB).
bool decodeRgb(const uint8_t* data, size_t len, std::vector<uint8_t>& rgb, int& w, int& h);
bool encodeJpeg(const std::vector<uint8_t>& px, int w, int h, int comp, int quality, std::vector<uint8_t>& out);

}  // namespace nbt
