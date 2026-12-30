#include "TestSupport.h"
#include "ui/HeldModifiers.h"

TEST_CASE("shared style carries the panel palette") {
    using namespace fb::ui;
    CHECK(mint == juce::Colour{0xff63ebc1});
    CHECK(amber == juce::Colour{0xffffb24f});
    CHECK(trackName(2) == "Drum 08");
    CHECK(columnX(0) == 116);
    CHECK(columnX(4) == 322);
}

TEST_CASE("A modifier let go in another window is dropped, a held or remapped one is kept") {
    constexpr int shift = juce::ModifierKeys::shiftModifier, ctrl = juce::ModifierKeys::ctrlModifier,
                  alt = juce::ModifierKeys::altModifier;
    fb::ui::HeldModifiers held;
    // Nothing held, then Alt while its key is down.
    CHECK(held.released(0, 0) == 0);
    CHECK(held.released(alt, alt) == 0);
    CHECK(held.released(alt, alt) == 0);
    // Back from another window: JUCE still reports Alt, the key is up. It is dropped once.
    CHECK(held.released(alt, 0) == alt);
    CHECK(held.released(0, 0) == 0);
    // Only the ones that were let go are dropped.
    CHECK(held.released(shift | ctrl | alt, shift | ctrl | alt) == 0);
    CHECK(held.released(shift | ctrl | alt, ctrl) == (shift | alt));
    CHECK(held.released(ctrl, ctrl) == 0);
    CHECK(held.released(0, 0) == 0);
    // Caps Lock used as Ctrl never shows as a Ctrl key, so it must stay for as long as JUCE says.
    for (int i = 0; i < 5; ++i) CHECK(held.released(ctrl, 0) == 0);
    // An ordinary release, where JUCE heard it as well, leaves nothing behind for that key.
    CHECK(held.released(alt, alt) == 0);
    CHECK(held.released(0, 0) == 0);
    CHECK(held.released(alt, 0) == 0);
}
