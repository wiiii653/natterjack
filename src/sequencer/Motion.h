#pragma once
#include "effects/Crunch.h"
#include "instruments/acid/Acid.h"
#include "sequencer/Pattern.h"
#include "sequencer/TripleBuffer.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>

// Motion is control movement stored with a pattern: one optional value per step
// for each track control. A step with a value overrides the knob while that
// step plays, and a step lock overrides motion.
namespace fb::motion {
enum Param {
    gain, pan, delaySend, reverbSend,
    crunchMix, crunchRate, crunchPush, crunchLow, crunchHigh,
    cutoff, resonance, envMod, decay, accent, count
};
struct Range {
    const char* name; // shown
    const char* key;  // stored in projects, never changes
    int low, high;
    const char* unit;
};
inline constexpr std::array<Range, count> ranges{{
    {"Gain", "gain", -60, 6, " dB"},
    {"Pan", "pan", -100, 100, ""},
    {"Delay send", "delaySend", 0, 100, "%"},
    {"Reverb send", "reverbSend", 0, 100, "%"},
    {"Crunch mix", "crunchMix", 0, 100, "%"},
    {"Crunch rate", "crunchRate", 0, 5, ""},
    {"Crunch push", "crunchPush", 0, 24, " dB"},
    {"Crunch low", "crunchLow", -12, 12, " dB"},
    {"Crunch high", "crunchHigh", -12, 12, " dB"},
    {"Cutoff", "cutoff", 40, 10000, " Hz"},
    {"Resonance", "resonance", 0, 100, "%"},
    {"Env mod", "envMod", 0, 100, "%"},
    {"Decay", "decay", 20, 1200, " ms"},
    {"Accent", "accent", 0, 100, "%"},
}};
// Drum tracks have the mixer, send and Crunch controls only.
constexpr int available(int track) noexcept { return track < 2 ? count : cutoff; }

using Value = std::int16_t;
inline constexpr Value off = -32768;
using Lane = std::array<Value, Pattern::capacity>;
constexpr Lane emptyLane() noexcept {
    Lane lane{};
    lane.fill(off);
    return lane;
}
constexpr bool empty(const Lane& lane) noexcept {
    return std::all_of(lane.begin(), lane.end(), [](Value v) { return v == off; });
}

struct Slot {
    std::array<Lane, count> lanes{};
    unsigned used = 0; // one bit per lane with at least one value
    constexpr Slot() noexcept { lanes.fill(emptyLane()); }
    constexpr void set(int param, const Lane& lane) noexcept {
        lanes[size_t(param)] = lane;
        const unsigned bit = 1u << param;
        used = empty(lane) ? used & ~bit : used | bit;
    }
    bool operator==(const Slot&) const = default;
};

// The values one step overrides.
struct Values {
    unsigned used = 0;
    std::array<int, count> value{};
    bool has(int param) const noexcept { return used >> param & 1u; }
    int pick(int param, int knob) const noexcept { return has(param) ? value[size_t(param)] : knob; }
    bool operator==(const Values&) const = default;
};

// All sixteen patterns of one track. Edits belong to the message thread and
// publish the whole pattern; the audio thread reads the version it latched.
class Bank {
public:
    Bank() : shared(std::make_unique<std::array<TripleBuffer<Slot>, Pattern::slots>>()) {}
    const Slot& slot(int index) const noexcept { return edits[size_t(index)]; }
    void setLane(int index, int param, const Lane& lane) noexcept {
        if (!valid(index) || param < 0 || param >= count || lane == edits[size_t(index)].lanes[size_t(param)]) return;
        edits[size_t(index)].set(param, lane);
        publish(index);
    }
    void setSlot(int index, const Slot& value) noexcept {
        if (!valid(index) || value == edits[size_t(index)]) return;
        edits[size_t(index)] = value;
        publish(index);
    }

    // A pattern launch must never pair a new slot with the previous step.
    struct Cursor { int slot = -1, step = -1; };
    Cursor cursor() const noexcept {
        const int address = playing.load(std::memory_order_relaxed);
        return address < 0 ? Cursor{} : Cursor{address / Pattern::capacity, address % Pattern::capacity};
    }

    // Audio thread.
    void advance(int index, int step) noexcept {
        playing.store(index * Pattern::capacity + step, std::memory_order_relaxed);
    }
    void stop() noexcept { playing.store(-1, std::memory_order_relaxed); }
    void latch() noexcept { for (auto& each : *shared) each.latch(); }
    Values at(int index, int step) const noexcept {
        Values result;
        if (!valid(index) || step < 0 || step >= Pattern::capacity) return result;
        const auto& source = (*shared)[size_t(index)].read();
        for (unsigned left = source.used, param = 0; left; left >>= 1, ++param) {
            if (!(left & 1u)) continue;
            const Value value = source.lanes[param][size_t(step)];
            if (value == off) continue;
            result.used |= 1u << param;
            result.value[param] = std::clamp<int>(value, ranges[param].low, ranges[param].high);
        }
        return result;
    }
private:
    static_assert(std::atomic<int>::is_always_lock_free);
    std::atomic<int> playing{-1};
    static constexpr bool valid(int index) noexcept { return index >= 0 && index < Pattern::slots; }
    void publish(int index) noexcept { (*shared)[size_t(index)].publish(edits[size_t(index)]); }
    std::array<Slot, Pattern::slots> edits{};
    std::unique_ptr<std::array<TripleBuffer<Slot>, Pattern::slots>> shared;
};

inline fx::Crunch::Settings apply(fx::Crunch::Settings settings, const Values& moved) noexcept {
    using Crunch = fx::Crunch;
    constexpr std::array<std::pair<Param, Crunch::Param>, 5> map{{
        {crunchMix, Crunch::mix}, {crunchRate, Crunch::rate}, {crunchPush, Crunch::push},
        {crunchLow, Crunch::low}, {crunchHigh, Crunch::high}}};
    for (const auto& [from, to] : map)
        settings.values[size_t(to)] = moved.pick(from, settings.values[size_t(to)]);
    return settings;
}

inline acid::Patch apply(acid::Patch patch, const Values& moved) noexcept {
    constexpr std::array<std::pair<Param, acid::Param>, 5> map{{
        {cutoff, acid::cutoff}, {resonance, acid::resonance}, {envMod, acid::depth},
        {decay, acid::decay}, {accent, acid::accent}}};
    for (const auto& [from, to] : map)
        if (moved.has(from)) patch[size_t(to)] = moved.value[size_t(from)];
    return patch;
}
}
