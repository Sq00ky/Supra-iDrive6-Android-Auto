// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_USB_OFFER_PILL_HPP
#define NBT_USB_OFFER_PILL_HPP

// The "switch to USB?" popup's picture, free of QNX (tests/test_usb_offer.cpp): Wi-Fi symbol, three chevrons, and a
// light button holding the USB symbol and the iDrive controller seen from above, with a countdown bar along the bottom.
// No text.
//
// Same box as the volume pill: its layout comes from pillLayoutFor() (volume_pill.hpp, used read-only), so the popup
// always sits exactly where the volume pill does and scales with it; the panel colours are the pill's. The symbols are
// drawn from the 400x96 reference design with anti-aliased shapes (distance to each stroke), once per layout.

#include "volume_pill.hpp"

#include <stdint.h>
#include <vector>

namespace nbt {

class UsbOfferArt {
public:
    UsbOfferArt() : built_(false) {}

    // Draws everything but the countdown into a pill-sized image. Once per layout.
    void build(const PillLayout& L);

    // The whole canvas: transparent outside the popup, the popup with secondsLeft of totalSeconds on the bar. The knob
    // is raised on even seconds left and pressed in on odd ones, so it is pushed once every two seconds.
    void paint(PillCanvas& cv, int secondsLeft, int totalSeconds) const;

    bool built() const { return built_; }
    const PillLayout& layout() const { return L_; }

private:
    void knob(std::vector<uint32_t>& img, bool pressed) const;

    PillLayout L_;
    std::vector<uint32_t> img_;   // L_.w x L_.h, pillRgba words: the popup with the knob raised
    std::vector<uint32_t> inv_;   // the same with the knob pressed in
    bool built_;
};

} // namespace nbt

#endif // NBT_USB_OFFER_PILL_HPP
