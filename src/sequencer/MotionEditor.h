#pragma once
#include "audio/Engine.h"
#include <array>
#include <deque>
#include <utility>
#include <vector>

namespace fb {
// Edits, records and undoes motion. Message thread only.
//
// Recording watches the controls themselves, so every way of moving one works:
// mouse, keyboard or a mapped MIDI controller. From the first change until the
// control is let go, each step that plays takes the control's value.
class MotionEditor {
public:
    explicit MotionEditor(Engine& e) : engine(e) { sync(); }

    static int control(const Engine& e, int track, int param) noexcept {
        using fx::Crunch;
        const auto& t = e.tracks[size_t(track)];
        const auto crunch = [&](Crunch::Param p) { return t.crunch.read().values[size_t(p)]; };
        const auto synth = [&](acid::Param p) { return track < 2 ? int(e.bass[size_t(track)].synth.read()[p]) : 0; };
        switch (param) {
            case motion::gain: return t.gain.load();
            case motion::pan: return t.pan.load();
            case motion::delaySend: return t.delaySend.load();
            case motion::reverbSend: return t.reverbSend.load();
            case motion::crunchMix: return crunch(Crunch::mix);
            case motion::crunchRate: return crunch(Crunch::rate);
            case motion::crunchPush: return crunch(Crunch::push);
            case motion::crunchLow: return crunch(Crunch::low);
            case motion::crunchHigh: return crunch(Crunch::high);
            case motion::cutoff: return synth(acid::cutoff);
            case motion::resonance: return synth(acid::resonance);
            case motion::envMod: return synth(acid::depth);
            case motion::decay: return synth(acid::decay);
            case motion::accent: return synth(acid::accent);
            default: return 0;
        }
    }
    static void setControl(Engine& e, int track, int param, int value) noexcept {
        using fx::Crunch;
        if (track < 0 || track >= 4 || param < 0 || param >= motion::available(track)) return;
        auto& t = e.tracks[size_t(track)];
        value = std::clamp(value, motion::ranges[size_t(param)].low, motion::ranges[size_t(param)].high);
        const auto synth = [&](acid::Param p) { e.bass[size_t(track)].synth.set(p, value); };
        switch (param) {
            case motion::gain: t.gain.store(value); break;
            case motion::pan: t.pan.store(value); break;
            case motion::delaySend: t.delaySend.store(value); break;
            case motion::reverbSend: t.reverbSend.store(value); break;
            case motion::crunchMix: t.crunch.set(Crunch::mix, value); break;
            case motion::crunchRate: t.crunch.set(Crunch::rate, value); break;
            case motion::crunchPush: t.crunch.set(Crunch::push, value); break;
            case motion::crunchLow: t.crunch.set(Crunch::low, value); break;
            case motion::crunchHigh: t.crunch.set(Crunch::high, value); break;
            case motion::cutoff: synth(acid::cutoff); break;
            case motion::resonance: synth(acid::resonance); break;
            case motion::envMod: synth(acid::depth); break;
            case motion::decay: synth(acid::decay); break;
            case motion::accent: synth(acid::accent); break;
            default: break;
        }
    }

    const motion::Slot& slot(int track, int index) const noexcept {
        return engine.tracks[size_t(track)].moves.slot(index);
    }
    int get(int track, int index, int param, int step) const noexcept {
        return slot(track, index).lanes[size_t(param)][size_t(step)];
    }

    // Drawing across several steps between begin and end is one undo entry.
    void beginDrag() { finish(); dragging = true; grouped = false; }
    void endDrag() noexcept { dragging = grouped = false; }
    void set(int track, int index, int param, int step, int value) {
        if (track < 0 || track >= 4 || param < 0 || param >= motion::available(track)
            || index < 0 || index >= Pattern::slots || step < 0 || step >= Pattern::capacity) return;
        const auto& range = motion::ranges[size_t(param)];
        auto lane = slot(track, index).lanes[size_t(param)];
        const auto next = motion::Value(value == motion::off ? value : std::clamp(value, range.low, range.high));
        if (lane[size_t(step)] == next) return;
        finish();
        lane[size_t(step)] = next;
        if (!grouped) remember({edit(track, index, param)});
        grouped = dragging;
        store(track, index, param, lane);
    }
    void clear(int track, int index, int param) {
        if (!(slot(track, index).used >> param & 1u)) return;
        finish();
        endDrag();
        remember({edit(track, index, param)});
        store(track, index, param, motion::emptyLane());
    }
    void clearAll(int track, int index) { replace(track, index, motion::Slot{}); }
    // Used by pattern Paste. Lanes a track does not have are dropped.
    void replace(int track, int index, const motion::Slot& next) {
        finish();
        endDrag();
        Entry entry;
        for (int p = 0; p < motion::available(track); ++p)
            if (slot(track, index).lanes[size_t(p)] != next.lanes[size_t(p)]) entry.push_back(edit(track, index, p));
        if (entry.empty()) return;
        remember(entry);
        auto result = slot(track, index);
        for (const auto& each : entry) result.set(each.param, next.lanes[size_t(each.param)]);
        engine.tracks[size_t(track)].moves.setSlot(index, result);
    }
    // Repeats the first n steps in the next n, as pattern Double does.
    void repeat(int track, int index, int n) {
        if (n < 1 || n > Pattern::capacity / 2) return;
        auto next = slot(track, index);
        for (int p = 0; p < motion::count; ++p) {
            auto lane = next.lanes[size_t(p)];
            for (int i = 0; i < n; ++i) lane[size_t(i + n)] = lane[size_t(i)];
            next.set(p, lane);
        }
        replace(track, index, next);
    }

    bool canUndo() const noexcept { return !past.empty() || touching(); }
    bool canRedo() const noexcept { return !future.empty(); }
    // What the last undo or redo changed, for the view to show.
    struct Place { int track = -1, slot = 0, param = 0; };
    Place undo() { finish(); return move(past, future); }
    Place redo() { finish(); return move(future, past); }

    void arm(bool value) { finish(); armed = value; sync(); }
    bool recording() const noexcept { return armed; }
    bool touching() const noexcept {
        for (const auto& track : touches)
            for (const auto& touch : track) if (touch.active) return true;
        return false;
    }
    // True when a control can be recorded right now. Song mode plays patterns
    // the user is not looking at, so recording waits for Pattern mode, as note
    // recording does.
    bool ready() const noexcept {
        return armed && engine.playing() && !engine.timeline.read().enabled && engine.player.counting.load() == 0;
    }
    // Take the current control values without recording them: after opening a
    // project, loading a preset or undoing a mixer change.
    void sync() noexcept {
        for (int t = 0; t < 4; ++t)
            for (int p = 0; p < motion::available(t); ++p) last[size_t(t)][size_t(p)] = control(engine, t, p);
    }
    void reset() noexcept {
        armed = dragging = grouped = false;
        touches = {};
        past.clear();
        future.clear();
        sync();
    }
    // Call about 30 times a second. held is true while a mouse button is down,
    // which keeps a resting control recording.
    void poll(bool held) {
        const bool live = ready();
        if (!live) finish();
        for (int t = 0; t < 4; ++t) {
            const auto& track = engine.tracks[size_t(t)];
            const auto [index, position] = track.moves.cursor();
            const bool playable = live && position >= 0 && index >= 0 && index < Pattern::slots;
            for (int p = 0; p < motion::available(t); ++p) {
                const int value = control(engine, t, p);
                const bool changed = value != last[size_t(t)][size_t(p)];
                last[size_t(t)][size_t(p)] = value;
                auto& touch = touches[size_t(t)][size_t(p)];
                // Mouse gestures stop on release. The quiet period is for
                // keyboard and MIDI changes, which have no mouse-up event.
                if (touch.active && touch.mouse && !held && !changed) close(touch);
                if (touch.active && (!playable || touch.before.slot != index)) {
                    close(touch);
                    // A launched pattern takes over a control that is still moving.
                    if (playable) {
                        const bool mouse = touch.mouse;
                        open(touch, t, index, p, position);
                        touch.mouse = mouse;
                    }
                } else if (!touch.active && changed && playable) {
                    open(touch, t, index, p, position);
                }
                if (!touch.active) continue;
                write(touch, position, value);
                if (changed && held) touch.mouse = true;
                if (touch.mouse && !held) close(touch);
                else if (changed || (touch.mouse && held)) touch.quiet = 0;
                else if (++touch.quiet >= releasePolls) close(touch);
            }
        }
    }
    // Ends every running touch and files its undo entry.
    void finish() {
        for (auto& track : touches)
            for (auto& touch : track) if (touch.active) close(touch);
    }

private:
    static constexpr int releasePolls = 10; // a third of a second
    static constexpr size_t historyLimit = 128;
    struct Edit {
        int track = 0, slot = 0, param = 0;
        motion::Lane lane = motion::emptyLane();
    };
    using Entry = std::vector<Edit>;
    struct Touch {
        bool active = false, mouse = false;
        int step = 0, quiet = 0;
        Edit before;
    };

    Edit edit(int track, int index, int param) const {
        return {track, index, param, slot(track, index).lanes[size_t(param)]};
    }
    void store(int track, int index, int param, const motion::Lane& lane) noexcept {
        engine.tracks[size_t(track)].moves.setLane(index, param, lane);
    }
    void remember(Entry entry) {
        if (past.size() == historyLimit) past.pop_front();
        past.push_back(std::move(entry));
        future.clear();
    }
    Place move(std::deque<Entry>& from, std::deque<Entry>& to) {
        endDrag();
        if (from.empty()) return {};
        const Entry entry = std::move(from.back());
        from.pop_back();
        Entry reverse;
        // Each entry affects one slot. Publish it only after every lane is ready.
        const auto& first = entry.front();
        auto result = slot(first.track, first.slot);
        for (const auto& each : entry) {
            reverse.push_back(edit(each.track, each.slot, each.param));
            result.set(each.param, each.lane);
        }
        engine.tracks[size_t(first.track)].moves.setSlot(first.slot, result);
        to.push_back(std::move(reverse));
        return {entry.front().track, entry.front().slot, entry.front().param};
    }
    void open(Touch& touch, int track, int index, int param, int position) {
        touch.active = true;
        touch.mouse = false;
        touch.quiet = 0;
        touch.step = position;
        touch.before = edit(track, index, param);
    }
    void write(Touch& touch, int position, int value) noexcept {
        const auto& place = touch.before;
        auto lane = slot(place.track, place.slot).lanes[size_t(place.param)];
        const int length = std::max(1, engine.tracks[size_t(place.track)].lengths[size_t(place.slot)].load());
        // Steps that passed since the last call take the value as well. The step
        // of the last call keeps what it had when it ended.
        if (position != touch.step && position < length && touch.step < length)
            for (int left = length, at = (touch.step + 1) % length; at != position && left > 0; --left) {
                lane[size_t(at)] = motion::Value(value);
                at = (at + 1) % length;
            }
        lane[size_t(position)] = motion::Value(value);
        touch.step = position;
        store(place.track, place.slot, place.param, lane);
    }
    void close(Touch& touch) {
        touch.active = false;
        const auto& before = touch.before;
        if (slot(before.track, before.slot).lanes[size_t(before.param)] != before.lane) remember({before});
    }

    Engine& engine;
    bool armed = false, dragging = false, grouped = false;
    std::array<std::array<int, motion::count>, 4> last{};
    std::array<std::array<Touch, motion::count>, 4> touches{};
    std::deque<Entry> past, future;
};
}
