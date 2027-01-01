#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace fb::ui {
// On X11, JUCE learns that Shift, Ctrl or Alt was let go from the key release, which goes to
// another program after Alt+Tab. It then keeps the modifier until the mouse moves over the
// window, and every plain shortcut is refused. The table of held keys is right again as soon
// as the window has the focus, so compare the two.
class HeldModifiers final : private juce::Timer {
public:
    // `believed` is what JUCE reports, `down` what the key table says. Returns the modifiers to
    // drop: only ones whose key was seen held, because a remapped key never shows in the table.
    int released(int believed, int down) {
        seen = (seen | down) & believed;
        const int gone = seen & ~down;
        seen &= down;
        return gone;
    }

    void update() {
#if JUCE_LINUX || JUCE_BSD
        const auto held = [](int left, int right) {
            constexpr int extended = 0x10000000; // JUCE's mark for the 0xff.. X key symbols
            return juce::KeyPress::isKeyCurrentlyDown(extended | left)
                || juce::KeyPress::isKeyCurrentlyDown(extended | right);
        };
        using Keys = juce::ModifierKeys;
        const int believed = Keys::currentModifiers.getRawFlags()
                           & (Keys::shiftModifier | Keys::ctrlModifier | Keys::altModifier);
        if (believed == 0) { seen = 0; stopTimer(); return; }
        const int down = (held(0xe1, 0xe2) ? Keys::shiftModifier : 0)
                       | (held(0xe3, 0xe4) ? Keys::ctrlModifier : 0)
                       | (held(0xe9, 0xea) ? Keys::altModifier : 0);
        if (const int gone = released(believed, down))
            Keys::currentModifiers = Keys::currentModifiers.withoutFlags(gone);
        // A shortcut can open a modal window, so the main window may not
        // receive the next key event. Poll only while a known key is held.
        if (seen == 0) stopTimer();
        else if (!isTimerRunning()) startTimerHz(30);
#endif
    }

private:
    void timerCallback() override { update(); }
    int seen = 0;
};
}
