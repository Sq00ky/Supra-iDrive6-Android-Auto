// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include <algorithm>
#include <cmath>
#include <stddef.h>
#include <string>
#include <vector>

namespace nbt {

// A window over valid UTF-8, measured in UTF-16 units or estimated display width.
// Окно для корректного UTF-8. Ширина измеряется в единицах UTF-16 или оценивается по символам.
class TextWindow {
public:
    typedef size_t (*Advance)(unsigned codePoint, size_t utf16Units);

    TextWindow(size_t width, double pauseSeconds, double stepSeconds, Advance advance = NULL)
        : width_(width), pause_(pauseSeconds), interval_(stepSeconds), advance_(advance),
          last_(0), start_(0), scroll_(false) {}

    void reset() { text_.clear(); }
    void setWidth(size_t width) {
        if (width_ == width) return;
        width_ = width;
        reset();
    }

    std::string view(const std::string& text, bool scroll, double now, size_t* used = NULL) {
        if (text.empty() || !width_) {
            reset();
            if (used) *used = 0;
            return std::string();
        }
        if (text != text_) {
            setText(text);
            start_ = now;
        }
        if (scroll != scroll_) {
            scroll_ = scroll;
            start_ = now;
        }
        if (!last_) {
            if (used) *used = positions_.back().units;
            return text_;
        }

        size_t first = 0;
        if (scroll_ && interval_ > 0) {
            const double cycle = 2*pause_ + (last_-1)*interval_;
            const double elapsed = cycle > 0 ? std::fmod(std::max(0.0, now - start_), cycle) : 0;
            if (elapsed >= pause_) first = std::min(last_, 1 + (size_t)((elapsed - pause_) / interval_));
        }
        const size_t limit = positions_[first].units + width_;
        size_t end = first;
        while (end + 1 < positions_.size() && positions_[end + 1].units <= limit) ++end;
        if (used) *used = positions_[end].units - positions_[first].units;
        return text_.substr(positions_[first].bytes, positions_[end].bytes - positions_[first].bytes);
    }

private:
    struct Position { size_t bytes, units; };

    void setText(const std::string& text) {
        text_ = text;
        positions_.clear();
        Position pos = {0, 0};
        positions_.push_back(pos);
        while (pos.bytes < text_.size()) {
            const unsigned char lead = (unsigned char)text_[pos.bytes];
            const size_t bytes = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
            pos.bytes += bytes;
            const size_t units = bytes == 4 ? 2 : 1;
            if (advance_) {
                unsigned code = bytes == 1 ? lead : lead & (0x7Fu >> bytes);
                for (size_t i = pos.bytes - bytes + 1; i < pos.bytes; ++i)
                    code = (code << 6) | ((unsigned char)text_[i] & 0x3Fu);
                pos.units += advance_(code, units);
            } else {
                pos.units += units;
            }
            positions_.push_back(pos);
        }
        last_ = positions_.size() - 1;
        while (last_ > 0 && pos.units - positions_[last_-1].units <= width_) --last_;
    }

    size_t width_;
    const double pause_, interval_;
    Advance advance_;
    std::string text_;
    std::vector<Position> positions_;
    size_t last_;
    double start_;
    bool scroll_;
};

}
