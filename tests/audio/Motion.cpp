#include "audio/Engine.h"
#include "project/Project.h"
#include "sequencer/MotionEditor.h"
#include "sequencer/Session.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <random>
#include <vector>
#include <doctest/doctest.h>

using namespace fb;

namespace {
struct Audio {
    std::vector<float> left, right;
    explicit Audio(int frames) : left(size_t(frames)), right(size_t(frames)) {}
    int size() const { return int(left.size()); }
    bool operator==(const Audio&) const = default;
};

// First frame where two renders differ, or -1.
int difference(const Audio& a, const Audio& b) {
    for (int i = 0; i < a.size(); ++i)
        if (a.left[size_t(i)] != b.left[size_t(i)] || a.right[size_t(i)] != b.right[size_t(i)]) return i;
    return -1;
}

double energy(const Audio& audio, int from, int to) {
    double sum = 0;
    for (int i = from; i < to; ++i)
        sum += double(audio.left[size_t(i)]) * audio.left[size_t(i)] + double(audio.right[size_t(i)]) * audio.right[size_t(i)];
    return sum;
}

const std::vector<int> fixed{512}, uneven{37, 511, 128, 1024, 97, 239, 64, 333};

Audio run(Engine& engine, int frames, const std::vector<int>& blocks = fixed, int stem = -1) {
    Audio audio(frames);
    for (int at = 0, k = 0; at < frames; ++k) {
        const int count = std::min(blocks[size_t(k) % blocks.size()], frames - at);
        float* planes[]{audio.left.data() + at, audio.right.data() + at};
        engine.render(planes, 2, count, stem);
        at += count;
    }
    return audio;
}

Audio play(const Project& project, int rate, int frames, const std::vector<int>& blocks = fixed, int stem = -1) {
    auto engine = std::make_unique<Engine>();
    project.apply(*engine);
    engine->prepare(rate);
    engine->play();
    return run(*engine, frames, blocks, stem);
}

// A busy project on which every control can be heard.
Project busy() {
    auto engine = std::make_unique<Engine>();
    loadLaunchBanks(*engine);
    auto p = Project::capture(*engine);
    p.master = -18;
    p.tempo = 150;
    p.effects.values[fx::feedback] = 40;
    for (int t = 0; t < 4; ++t) {
        auto& track = p.tracks[size_t(t)];
        track.gain = -6 - t;
        track.pan = 20 * t - 30;
        track.delaySend = 15 + 5 * t;
        track.reverbSend = 10 + 5 * t;
        track.crunch.values = {1, 5, 6, 2, -2, 1, 40};
    }
    return p;
}

void fill(Project& p, int track, int bank, int param, int value) {
    motion::Lane lane;
    lane.fill(motion::Value(value));
    auto& lanes = p.tracks[size_t(track)].banks[size_t(bank)].motion;
    lanes.push_back({param, lane});
    std::sort(lanes.begin(), lanes.end(), [](const auto& a, const auto& b) { return a.param < b.param; });
}

void setKnob(Project& p, int track, int param, int value) {
    auto engine = std::make_unique<Engine>();
    p.apply(*engine);
    MotionEditor::setControl(*engine, track, param, value);
    CHECK(MotionEditor::control(*engine, track, param) == value);
    p = Project::capture(*engine);
}

int somewhere(int param) {
    const auto& range = motion::ranges[size_t(param)];
    return range.low + (range.high - range.low) * 2 / 3;
}

struct Folder {
    std::filesystem::path dir = std::filesystem::temp_directory_path()
        / ("natterjack-motion-" + std::to_string(std::random_device{}()));
    Folder() { REQUIRE(std::filesystem::create_directory(dir)); }
    ~Folder() { std::error_code ec; std::filesystem::remove_all(dir, ec); }
};

std::string text(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

// Plays like the app: the message thread polls once per 1/30 s of audio.
struct Session30 {
    std::unique_ptr<Engine> engine = std::make_unique<Engine>();
    MotionEditor editor{*engine};
    bool held = false;
    Session30() {
        engine->setTempo(120);
        engine->prepare(48000);
    }
    void poll(int times = 1) {
        for (int i = 0; i < times; ++i) {
            run(*engine, 1600);
            editor.poll(held);
        }
    }
    int position(int track) const { return engine->tracks[size_t(track)].position.load(); }
    void playTo(int track, int step) {
        for (int i = 0; i < 2000 && position(track) != step; ++i) poll();
        REQUIRE(position(track) == step);
    }
};
}

TEST_CASE("Motion with one value on every step sounds exactly like the knob") {
    const auto base = busy();
    const int rate = 48000, frames = rate;
    for (int track = 0; track < 4; ++track)
        for (int param = 0; param < motion::available(track); ++param) {
            CAPTURE(track);
            CAPTURE(motion::ranges[size_t(param)].name);
            auto moved = base, turned = base;
            fill(moved, track, 0, param, somewhere(param));
            setKnob(turned, track, param, somewhere(param));
            const auto expected = play(turned, rate, frames);
            CHECK(difference(play(moved, rate, frames), expected) == -1);
            CHECK(difference(play(base, rate, frames), expected) >= 0); // the control is audible
        }
}

TEST_CASE("All motion together equals the knobs on the mix, every stem and the tail") {
    const auto base = busy();
    auto moved = base, turned = base;
    for (int track = 0; track < 4; ++track)
        for (int param = 0; param < motion::available(track); ++param) {
            fill(moved, track, 0, param, somewhere(param));
            setKnob(turned, track, param, somewhere(param));
        }
    for (int stem = -1; stem < 4; ++stem) {
        CAPTURE(stem);
        CHECK(play(moved, 44100, 44100, uneven, stem) == play(turned, 44100, 44100, uneven, stem));
    }
    const auto tail = [](const Project& p) {
        auto engine = std::make_unique<Engine>();
        p.apply(*engine);
        engine->prepare(48000);
        engine->play();
        run(*engine, 30000);
        engine->ringOut();
        return run(*engine, 48000, uneven);
    };
    CHECK(tail(moved) == tail(turned));
}

TEST_CASE("Projects without motion render as before motion was ever set") {
    const auto base = busy();
    auto engine = std::make_unique<Engine>();
    base.apply(*engine);
    for (int track = 0; track < 4; ++track) {
        motion::Slot slot;
        for (int param = 0; param < motion::available(track); ++param) {
            motion::Lane lane;
            lane.fill(motion::Value(somewhere(param)));
            slot.set(param, lane);
        }
        engine->tracks[size_t(track)].moves.setSlot(0, slot);
        engine->tracks[size_t(track)].moves.setSlot(0, {});
    }
    CHECK(Project::capture(*engine) == base);
    engine->prepare(48000);
    engine->play();
    CHECK(run(*engine, 48000) == play(base, 48000, 48000));
}

TEST_CASE("A motion value starts on its step and the knob returns on the next one") {
    auto p = busy();
    for (auto& track : p.tracks) {
        track.delaySend = track.reverbSend = 0;
        track.crunch = {};
    }
    p.swing = 50;
    p.tempo = 120;
    for (int t = 1; t < 4; ++t) p.tracks[size_t(t)].mute = true;
    // Long steady notes, so a level change can be heard anywhere.
    for (auto& step : p.tracks[0].banks[0].lanes[0]) step = {48, 100, 100, true};
    p.synths[0][acid::depth] = 0;
    auto moved = p;
    motion::Lane lane = motion::emptyLane();
    lane[5] = -60;
    moved.tracks[0].banks[0].motion = {{motion::gain, lane}};
    const int step = 6000; // a sixteenth at 120 BPM and 48 kHz
    const auto plain = play(p, 48000, 16 * step), quiet = play(moved, 48000, 16 * step);
    const int first = difference(plain, quiet);
    CHECK(first >= 5 * step);
    CHECK(first <= 5 * step + 1);
    CHECK(energy(quiet, 5 * step + 480, 6 * step) < 1e-4 * energy(plain, 5 * step + 480, 6 * step));
    // Back at the knob 5 ms into the next step, and identical from there on.
    for (int i = 6 * step + 300; i < 16 * step; ++i)
        if (quiet.left[size_t(i)] != doctest::Approx(plain.left[size_t(i)]).epsilon(1e-4)) {
            FAIL_CHECK("still different at " << i);
            break;
        }
}

TEST_CASE("Moving motion renders the same for every block size, rate and restart") {
    auto p = busy();
    std::mt19937 random(7);
    for (int track = 0; track < 4; ++track) {
        p.tracks[size_t(track)].resolution = track;
        p.tracks[size_t(track)].banks[0].length = 16 - track;
        for (int param = 0; param < motion::available(track); ++param) {
            const auto& range = motion::ranges[size_t(param)];
            motion::Lane lane = motion::emptyLane();
            for (int i = 0; i < 16; ++i)
                if (random() % 4) lane[size_t(i)] = motion::Value(range.low + int(random() % unsigned(range.high - range.low + 1)));
            lane[0] = motion::Value(range.high);
            p.tracks[size_t(track)].banks[0].motion.push_back({param, lane});
        }
    }
    p.swing = 63;
    for (int rate : {44100, 48000, 96000}) {
        CAPTURE(rate);
        const int frames = rate * 5 / 2;
        const auto expected = play(p, rate, frames);
        CHECK(play(p, rate, frames, uneven) == expected);
        CHECK(play(p, rate, frames, {1024}) == expected);
        auto engine = std::make_unique<Engine>();
        p.apply(*engine);
        engine->prepare(rate);
        engine->play();
        run(*engine, frames / 3, uneven);
        engine->prepare(rate);
        engine->play();
        CHECK(run(*engine, frames, uneven) == expected);
        bool sane = true;
        for (float x : expected.left) sane &= std::isfinite(x) && std::abs(x) <= 1.f;
        CHECK(sane);
    }
    for (int stem = 0; stem < 4; ++stem)
        CHECK(play(p, 48000, 96000, uneven, stem) == play(p, 48000, 96000, fixed, stem));
}

TEST_CASE("A step lock wins over motion, and motion over the knob") {
    auto p = busy();
    for (auto& step : p.tracks[0].banks[0].lanes[0]) {
        step.enabled = true;
        step.accent = true;
        step.lockA = 40;
        step.lockB = 55;
        step.lockC = 30;
        step.lockD = 70;
        step.lockE = 20;
    }
    auto moved = p, turned = p;
    for (int param : {motion::cutoff, motion::resonance, motion::envMod, motion::decay, motion::accent}) {
        fill(moved, 0, 0, param, somewhere(param));
        setKnob(turned, 0, param, somewhere(param));
    }
    // Locks win over motion exactly as they win over the knobs. The knobs only
    // decide where the filter starts from, which is gone after the first notes.
    CHECK(play(moved, 48000, 96000) == play(turned, 48000, 96000));
    const auto locked = play(moved, 48000, 96000, fixed, 0), plain = play(p, 48000, 96000, fixed, 0);
    float late = 0;
    for (size_t i = 24000; i < 96000; ++i) late = std::max(late, std::abs(locked.left[i] - plain.left[i]));
    CHECK(late < 1e-5f);
    // Without the lock on one step, motion is heard there.
    p.tracks[0].banks[0].lanes[0][3].lockA = -1;
    moved.tracks[0].banks[0].lanes[0][3].lockA = -1;
    CHECK(difference(play(moved, 48000, 96000), play(p, 48000, 96000)) > 0);
}

TEST_CASE("Motion follows the pattern through launches, songs and rests") {
    auto p = busy();
    p.tempo = 300;
    p.song.enabled = true;
    p.song.length = 3;
    for (int i = 0; i < 3; ++i) {
        p.song.scenes[size_t(i)] = Scene{};
        p.song.scenes[size_t(i)].bars = 1;
        for (auto& clip : p.song.scenes[size_t(i)].clips) clip = i == 1 ? 1 : 0;
    }
    p.song.scenes[2].clips[0] = Scene::rest;
    const int bar = 48000 * 60 / 300 * 4;
    auto moved = p;
    fill(moved, 0, 1, motion::pan, 100);
    fill(moved, 2, 1, motion::crunchMix, 90);
    const auto plain = play(p, 48000, 3 * bar), other = play(moved, 48000, 3 * bar);
    // Nothing changes until the scene that plays pattern B.
    const int first = difference(plain, other);
    CHECK(first >= bar);
    CHECK(first < bar + 2400);
    // In a rest the track is back on its knobs.
    auto engine = std::make_unique<Engine>();
    moved.apply(*engine);
    engine->prepare(48000);
    engine->play();
    run(*engine, 2 * bar + 9600);
    CHECK(engine->tracks[0].position.load() == -1);
    engine->tracks[0].moves.setSlot(1, {});
    CHECK(engine->tracks[0].moves.slot(1) == motion::Slot{});
}

TEST_CASE("A motion edit is heard within the step that is playing") {
    const auto p = busy();
    auto engine = std::make_unique<Engine>(), same = std::make_unique<Engine>();
    for (auto* e : {engine.get(), same.get()}) {
        p.apply(*e);
        e->prepare(48000);
        e->play();
    }
    CHECK(run(*engine, 2048) == run(*same, 2048));
    motion::Lane lane = motion::emptyLane();
    lane[size_t(engine->tracks[2].position.load())] = -60;
    engine->tracks[2].moves.setLane(0, motion::gain, lane);
    CHECK_FALSE(run(*engine, 512) == run(*same, 512));
}

TEST_CASE("Motion saves as schema 10 and reopens exactly") {
    Folder folder;
    const auto file = folder.dir / "motion.fbproj";
    auto p = busy();
    p.save(file);
    const auto before = text(file);
    CHECK(before.find("\"motion\"") == std::string::npos);
    CHECK(before.find("\"schemaVersion\":9") != std::string::npos);
    std::mt19937 random(3);
    for (int track = 0; track < 4; ++track)
        for (int bank : {0, 5, 15})
            for (int param = track; param < motion::available(track); param += 2) {
                const auto& range = motion::ranges[size_t(param)];
                motion::Lane lane = motion::emptyLane();
                lane[size_t(random() % 64)] = motion::Value(range.low);
                lane[size_t(random() % 64)] = motion::Value(range.high);
                p.tracks[size_t(track)].banks[size_t(bank)].motion.push_back({param, lane});
            }
    p.save(file);
    CHECK(text(file).find("\"schemaVersion\":10") != std::string::npos);
    const auto loaded = Project::load(file);
    CHECK(loaded == p);
    auto engine = std::make_unique<Engine>();
    loaded.apply(*engine);
    CHECK(Project::capture(*engine) == p);
    // Opening a project without motion clears it everywhere.
    busy().apply(*engine);
    CHECK(Project::capture(*engine) == busy());
    Project::capture(*engine).save(file);
    CHECK(text(file) == before);
}

TEST_CASE("Project refuses motion it cannot play") {
    Folder folder;
    const auto file = folder.dir / "bad.fbproj";
    auto p = busy();
    p.save(file);
    const auto good = text(file);
    const auto refuse = [&](std::vector<MotionLane> lanes, int track) {
        auto bad = p;
        bad.tracks[size_t(track)].banks[2].motion = std::move(lanes);
        CHECK_THROWS(bad.save(file));
        auto engine = std::make_unique<Engine>();
        CHECK_THROWS(bad.apply(*engine));
        CHECK(text(file) == good);
    };
    motion::Lane lane = motion::emptyLane(), wrong = lane;
    lane[7] = 5;
    wrong[7] = 7;
    refuse({{motion::cutoff, lane}}, 2);                          // synth control on a drum track
    refuse({{motion::cutoff, lane}}, 0);                          // below 40 Hz
    refuse({{motion::gain, wrong}}, 0);                           // above +6 dB
    refuse({{motion::gain, motion::emptyLane()}}, 0);             // nothing in it
    refuse({{motion::pan, lane}, {motion::gain, lane}}, 0);       // out of order
    refuse({{motion::pan, lane}, {motion::pan, lane}}, 0);        // twice
    refuse({{motion::count, lane}}, 0);
    refuse({{-1, lane}}, 0);
}

TEST_CASE("Moving a control while recording writes the steps that play") {
    Session30 app;
    auto& cutoff = app.engine->bass[0].synth;
    app.editor.arm(true);
    CHECK(app.editor.recording());
    CHECK_FALSE(app.editor.ready()); // stopped
    cutoff.set(acid::cutoff, 500);
    app.editor.poll(false);
    CHECK(app.editor.slot(0, 0).used == 0);

    app.engine->play();
    app.playTo(0, 2);
    CHECK(app.editor.ready());
    CHECK(app.editor.slot(0, 0).used == 0); // a still control records nothing
    app.held = true;
    while (app.position(0) != 9) {
        cutoff.set(acid::cutoff, 1000 + 100 * app.position(0));
        app.poll();
    }
    app.held = false;
    app.poll(12);
    CHECK_FALSE(app.editor.touching());
    const auto taken = app.editor.slot(0, 0);
    CHECK(taken.used == 1u << motion::cutoff);
    const auto& lane = taken.lanes[motion::cutoff];
    CHECK(lane[0] == motion::off);
    CHECK(lane[1] == motion::off);
    for (int i = 3; i <= 8; ++i) {
        CAPTURE(i);
        REQUIRE(lane[size_t(i)] != motion::off);
        CHECK(lane[size_t(i)] >= 1000 + 100 * (i - 1));
        CHECK(lane[size_t(i)] <= 1000 + 100 * i);
    }
    for (int t = 1; t < 4; ++t) CHECK(app.editor.slot(t, 0).used == 0);
    // It plays back without being recorded again.
    app.poll(120);
    CHECK(app.editor.slot(0, 0) == taken);
    // The whole gesture is one undo entry.
    CHECK(app.editor.canUndo());
    const auto place = app.editor.undo();
    CHECK(place.track == 0);
    CHECK(place.param == motion::cutoff);
    CHECK(app.editor.slot(0, 0).used == 0);
    CHECK_FALSE(app.editor.canUndo());
    app.editor.redo();
    CHECK(app.editor.slot(0, 0) == taken);
}

TEST_CASE("Releasing a mouse gesture leaves the following steps untouched") {
    Session30 app;
    auto& track = app.engine->tracks[0];
    app.editor.set(0, 0, motion::gain, 1, -24);
    app.editor.arm(true);
    app.engine->play();
    app.poll();
    app.held = true;
    track.gain.store(-6);
    app.poll();
    REQUIRE(app.editor.touching());
    app.held = false;
    app.poll();
    CHECK_FALSE(app.editor.touching());
    app.poll(10);
    CHECK(app.editor.get(0, 0, motion::gain, 0) == -6);
    CHECK(app.editor.get(0, 0, motion::gain, 1) == -24);
    CHECK(app.editor.get(0, 0, motion::gain, 2) == motion::off);
    track.gain.store(-8); // MIDI or keyboard, no mouse button
    app.poll(2);
    CHECK(app.editor.touching());
    app.poll(10);
    CHECK_FALSE(app.editor.touching());
}

TEST_CASE("Recording leaves no gaps when the window is slow, and wraps with the pattern") {
    for (int late : {1, 4, 9}) {
        CAPTURE(late);
        Session30 app;
        app.engine->setTempo(300);
        app.engine->tracks[2].setLength(7);
        app.editor.arm(true);
        app.engine->play();
        app.poll(5);
        app.held = true;
        for (int i = 0; i < 40; ++i) {
            app.engine->tracks[2].pan.store(i % 2 ? 40 : -40);
            run(*app.engine, 1600 * late);
            app.editor.poll(true);
        }
        app.editor.arm(false);
        const auto& lane = app.editor.slot(2, 0).lanes[motion::pan];
        for (int i = 0; i < 7; ++i) CHECK(lane[size_t(i)] != motion::off);
        for (int i = 7; i < 64; ++i) CHECK(lane[size_t(i)] == motion::off);
        app.editor.undo();
        CHECK(app.editor.slot(2, 0).used == 0);
    }
}

TEST_CASE("Recording waits in Song mode and during count-in, and stops cleanly") {
    Session30 app;
    app.editor.arm(true);
    auto song = app.engine->timeline.read();
    song.enabled = true;
    app.engine->timeline.apply(song);
    app.engine->play();
    app.poll(6);
    app.engine->tracks[1].gain.store(-20);
    app.poll(3);
    CHECK_FALSE(app.editor.ready());
    CHECK(app.editor.slot(1, 0).used == 0);
    app.engine->stop();
    song.enabled = false;
    app.engine->timeline.apply(song);
    app.engine->play();
    app.poll(4);
    app.engine->tracks[1].gain.store(-10);
    app.held = true;
    app.poll(3);
    CHECK(app.editor.touching());
    app.engine->stop(); // while the control is still held
    app.poll(2);
    CHECK_FALSE(app.editor.touching());
    CHECK(app.editor.slot(1, 0).used == 1u << motion::gain);
    CHECK(app.editor.canUndo());
    app.engine->tracks[1].gain.store(-3);
    app.poll(3);
    app.editor.undo();
    CHECK(app.editor.slot(1, 0).used == 0);
}

TEST_CASE("Motion records only dispatched steps, including the first after a launch") {
    Session30 app;
    auto& track = app.engine->tracks[0];
    app.editor.arm(true);
    app.engine->play();
    track.pan.store(17);
    app.editor.poll(false); // Play requested, no audio yet
    CHECK(app.editor.slot(0, 0).used == 0);
    app.playTo(0, 5);
    app.engine->selectSlot(0, 15);
    app.playTo(0, 0);
    REQUIRE(track.moves.cursor().slot == 15);
    CHECK(track.moves.cursor().step == 0);
    track.pan.store(33);
    app.editor.poll(false);
    CHECK(app.editor.get(0, 15, motion::pan, 0) == 33);
    CHECK(app.editor.get(0, 15, motion::pan, 5) == motion::off);
    CHECK(app.editor.slot(0, 0).used == 0);
    app.engine->stop();
    app.poll();
    CHECK(track.moves.cursor().slot == -1);
}

TEST_CASE("A launch while a control moves continues in the new pattern") {
    Session30 app;
    app.editor.arm(true);
    app.engine->play();
    app.poll(4);
    app.held = true;
    app.engine->tracks[3].reverbSend.store(33);
    app.poll(2);
    app.engine->selectSlot(3, 2);
    app.poll(12);
    app.held = false;
    app.poll(12);
    CHECK(app.editor.slot(3, 0).used == 1u << motion::reverbSend);
    CHECK(app.editor.slot(3, 2).used == 1u << motion::reverbSend);
    app.editor.undo();
    CHECK(app.editor.slot(3, 2).used == 0);
    CHECK(app.editor.slot(3, 0).used == 1u << motion::reverbSend);
    app.editor.undo();
    CHECK(app.editor.slot(3, 0).used == 0);
}

TEST_CASE("Changes the user did not play are not recorded") {
    Session30 app;
    app.editor.arm(true);
    app.engine->play();
    app.poll(4);
    preset(*app.engine, 0, 3); // sets several synth controls at once
    app.editor.sync();
    app.poll(4);
    for (int t = 0; t < 4; ++t) CHECK(app.editor.slot(t, 0).used == 0);
    app.editor.reset();
    CHECK_FALSE(app.editor.recording());
    app.engine->tracks[0].pan.store(9);
    app.poll(4);
    CHECK(app.editor.slot(0, 0).used == 0);
}

TEST_CASE("Drawing, clearing, pasting and doubling motion undo as one step each") {
    auto engine = std::make_unique<Engine>();
    MotionEditor editor(*engine);
    editor.beginDrag();
    for (int i = 0; i < 8; ++i) editor.set(0, 0, motion::cutoff, i, 100 * i);
    editor.endDrag();
    CHECK(editor.get(0, 0, motion::cutoff, 0) == 40); // clamped to the control
    CHECK(editor.get(0, 0, motion::cutoff, 7) == 700);
    editor.set(0, 0, motion::cutoff, 3, motion::off);
    CHECK(editor.get(0, 0, motion::cutoff, 3) == motion::off);
    editor.undo();
    CHECK(editor.get(0, 0, motion::cutoff, 3) == 300);
    const auto drawn = editor.slot(0, 0);

    editor.set(0, 0, motion::pan, 1, -20);
    editor.clear(0, 0, motion::cutoff);
    CHECK(editor.slot(0, 0).used == 1u << motion::pan);
    editor.undo();
    editor.undo();
    CHECK(editor.slot(0, 0) == drawn);

    editor.repeat(0, 0, 8);
    CHECK(editor.get(0, 0, motion::cutoff, 15) == 700);
    CHECK(editor.get(0, 0, motion::cutoff, 16) == motion::off);
    editor.undo();
    CHECK(editor.slot(0, 0) == drawn);

    // Pasting synth motion on a drum track keeps only what a drum track has.
    editor.set(0, 0, motion::gain, 0, -7);
    editor.replace(2, 4, editor.slot(0, 0));
    CHECK(editor.slot(2, 4).used == 1u << motion::gain);
    editor.undo();
    CHECK(editor.slot(2, 4).used == 0);
    editor.clearAll(0, 0);
    CHECK(editor.slot(0, 0).used == 0);
    editor.undo();
    CHECK(editor.slot(0, 0).used == (1u << motion::gain | 1u << motion::cutoff));
    editor.undo(); // the gain point
    editor.undo(); // the drawing
    CHECK(editor.slot(0, 0).used == 0);
    CHECK_FALSE(editor.canUndo());

    // Out of range requests are ignored.
    editor.set(2, 0, motion::cutoff, 0, 500);
    editor.set(4, 0, motion::gain, 0, 0);
    editor.set(0, 16, motion::gain, 0, 0);
    editor.set(0, 0, motion::gain, 64, 0);
    CHECK_FALSE(editor.canUndo());
}
