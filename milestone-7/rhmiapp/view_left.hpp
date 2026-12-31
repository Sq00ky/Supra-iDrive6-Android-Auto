// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// The driver left the reverse / camera / park-assist view with BACK. iDrive then goes back to our page, but the sensors
// stay active, so Android Auto kept waiting for them behind an empty page (car 2026-12-28, three times). iDrive giving
// our page the focus back after a view had it means the view is no longer on screen: Android Auto comes to the front.
// Our own page keeping or getting the focus before any view came up (gear in reverse, camera picture 0.2 s later) does not
// count. Pure, host-tested in tests/test_view_left.cpp.
#ifndef NBT_AAD_VIEW_LEFT_HPP
#define NBT_AAD_VIEW_LEFT_HPP

namespace nbt {

class ViewLeft {
public:
    ViewLeft() : seen_(false) {}
    // After every change of gear, park assist or camera view. blocked: one of them keeps Android Auto off the screen.
    void onState(bool blocked, bool cameraUp) {
        if (!blocked) seen_ = false;
        else if (cameraUp) seen_ = true;
    }
    // Our page lost or got the focus. True: the driver left the view for our page.
    bool onFocus(bool focused, bool blocked) {
        if (!blocked) { seen_ = false; return false; }
        if (!focused) { seen_ = true; return false; }
        const bool left = seen_;
        seen_ = false;
        return left;
    }
private:
    bool seen_;          // a view had the screen since it started to block
};

}  // namespace nbt

#endif
