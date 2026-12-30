#pragma once
#include "effects/Rack.h"
#include "midi/Input.h"
#include "sequencer/MotionEditor.h"
#include <cmath>

// The controls a MIDI controller can be assigned to. The first 16 are the gains,
// pans and effects that every project version saves in midiCC. The rest are the
// other Motion controls of each track.
namespace fb::targets {
inline constexpr int synthControls = motion::count - motion::delaySend;
inline constexpr int drumControls = motion::cutoff - motion::delaySend;
static_assert(midi::Mapping::saved == 8 + fx::count);
static_assert(midi::Mapping::targets == midi::Mapping::saved + 2 * synthControls + 2 * drumControls);

constexpr int firstSound(int track) noexcept {
    return midi::Mapping::saved
        + (track < 2 ? track * synthControls : 2 * synthControls + (track - 2) * drumControls);
}
// -1 if the track does not have the control.
constexpr int of(int track, int param) noexcept {
    if (track < 0 || track >= 4 || param < 0 || param >= motion::available(track)) return -1;
    return param == motion::gain ? track : param == motion::pan ? 4 + track
        : firstSound(track) + param - motion::delaySend;
}
// A track control, or a master effect with track -1.
struct Place { int track = -1, param = 0; };
constexpr Place place(int target) noexcept {
    if (target < 4) return {target, motion::gain};
    if (target < 8) return {target - 4, motion::pan};
    if (target < midi::Mapping::saved) return {-1, target - 8};
    int track = 3;
    while (target < firstSound(track)) --track;
    return {track, motion::delaySend + target - firstSound(track)};
}

// 0 to 127 covers the whole range. Cutoff and Decay move by equal ratios, like
// their step locks, so the knob feels even to the ear.
inline int scaled(int track, int param, int value) noexcept {
    const auto& range = motion::ranges[size_t(param)];
    if (track < 2 && (param == motion::cutoff || param == motion::decay))
        return int(std::lround(range.low * std::pow(double(range.high) / range.low, value / 127.0)));
    return range.low + ((range.high - range.low) * value + 63) / 127;
}

inline void apply(Engine& e, int target, int value) noexcept {
    if (target < 0 || target >= midi::Mapping::targets || value < 0 || value > 127) return;
    const auto at = place(target);
    if (at.track >= 0) {
        MotionEditor::setControl(e, at.track, at.param, scaled(at.track, at.param, value));
        return;
    }
    const auto& range = fx::ranges[size_t(at.param)];
    e.effects.values[size_t(at.param)].store(range.low + ((range.high - range.low) * value + 63) / 127);
}
}
