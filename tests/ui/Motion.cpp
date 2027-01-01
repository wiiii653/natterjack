#include "TestSupport.h"
#include "ui/Panel.h"

using namespace fb;
using namespace fb::test;

namespace {
struct Window {
    TempDir folder{"motion"};
    std::unique_ptr<Device> device = std::make_unique<Device>(false);
    std::unique_ptr<Panel> panel;
    Window() {
        panel = std::make_unique<Panel>(*device, juce::File(juce::String(folder.path.string())));
        panel->setVisible(true);
    }
    Panel* operator->() { return panel.get(); }
    int value(int param, int step) {
        const int track = panel->trackIndex();
        return panel->motionEditor().get(track, panel->engine().tracks[size_t(track)].selected(), param, step);
    }
    MotionView& open() {
        panel->showMotion(true);
        return panel->motionPanel();
    }
    void press(int key, int mods = 0) { panel->keyPressed(juce::KeyPress(key, juce::ModifierKeys(mods), 0)); }
};

bool key(MotionGraph& graph, int code, int mods = 0) {
    return graph.keyPressed(juce::KeyPress(code, juce::ModifierKeys(mods), 0));
}

juce::MouseEvent mouse(juce::Component& target, juce::Point<int> at, int buttons) {
    const auto now = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(), juce::ModifierKeys(buttons),
            juce::MouseInputSource::defaultPressure, juce::MouseInputSource::defaultOrientation,
            juce::MouseInputSource::defaultRotation, juce::MouseInputSource::defaultTiltX,
            juce::MouseInputSource::defaultTiltY, &target, &target, now, at.toFloat(), now, 1, false};
}

constexpr int left = juce::ModifierKeys::leftButtonModifier, right = juce::ModifierKeys::rightButtonModifier;
}

TEST_CASE("The Motion graph draws, fills fast drags, erases and undoes one stroke at a time") {
    Window w;
    auto& view = w.open();
    auto& graph = view.laneEditor();
    view.showParam(motion::pan);
    REQUIRE(graph.getWidth() > 800);
    const auto point = [&](int step, int value) {
        return juce::Point<int>(graph.column(step).getCentreX(), graph.yOf(value));
    };
    graph.mouseDown(mouse(graph, point(2, -100), left));
    graph.mouseDrag(mouse(graph, point(6, 100), left));
    graph.mouseUp(mouse(graph, point(6, 100), left));
    CHECK(w.value(motion::pan, 1) == motion::off);
    CHECK(w.value(motion::pan, 2) == -100);
    CHECK(w.value(motion::pan, 3) == -50);
    CHECK(w.value(motion::pan, 4) == 0);
    CHECK(w.value(motion::pan, 5) == 50);
    CHECK(w.value(motion::pan, 6) == 100);
    CHECK(w.value(motion::pan, 7) == motion::off);
    // Drawing never touches the knob itself.
    CHECK(w->engine().tracks[0].pan.load() == 0);
    // A drag that leaves the graph stays at its edge.
    graph.mouseDown(mouse(graph, point(15, 0), left));
    graph.mouseDrag(mouse(graph, {graph.getWidth() + 500, -500}, left));
    graph.mouseUp(mouse(graph, {graph.getWidth() + 500, -500}, left));
    CHECK(w.value(motion::pan, 15) == 100);
    graph.mouseDown(mouse(graph, point(6, 0), right));
    graph.mouseDrag(mouse(graph, point(3, 0), right));
    graph.mouseUp(mouse(graph, point(3, 0), right));
    CHECK(w.value(motion::pan, 2) == -100);
    for (int step = 3; step < 7; ++step) CHECK(w.value(motion::pan, step) == motion::off);
    w.press('Z', juce::ModifierKeys::commandModifier);
    CHECK(w.value(motion::pan, 4) == 0);
    w.press('Z', juce::ModifierKeys::commandModifier);
    CHECK(w.value(motion::pan, 15) == motion::off);
    w.press('Z', juce::ModifierKeys::commandModifier);
    CHECK(w.value(motion::pan, 2) == motion::off);
    w.press('Z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier);
    CHECK(w.value(motion::pan, 5) == 50);
}

TEST_CASE("Every motion value has its own place and comes back from it") {
    for (int param = 0; param < motion::count; ++param) {
        const auto& range = motion::ranges[size_t(param)];
        CAPTURE(range.name);
        double before = -1;
        for (int value = range.low; value <= range.high; ++value) {
            const double at = MotionGraph::position(param, value);
            REQUIRE(at > before);
            REQUIRE(MotionGraph::valueOf(param, at) == value);
            before = at;
        }
        CHECK(MotionGraph::position(param, range.low) == 0);
        CHECK(MotionGraph::position(param, range.high) == doctest::Approx(1));
        CHECK(MotionGraph::valueOf(param, -3) == range.low);
        CHECK(MotionGraph::valueOf(param, 3) == range.high);
    }
}

TEST_CASE("A control's name and value never touch in its button") {
    Window w;
    auto& view = w.open();
    const juce::Font font(juce::FontOptions(12.f, juce::Font::bold));
    const auto width = [&](const juce::String& text) { return juce::GlyphArrangement::getStringWidth(font, text); };
    for (int param = 0; param < motion::count; ++param) {
        const auto& range = motion::ranges[size_t(param)];
        auto* button = textButton(view, juce::String("Acid A ") + range.name + " motion");
        REQUIRE(button != nullptr);
        float widest = 0;
        for (int value = range.low; value <= range.high; ++value)
            widest = std::max(widest, width(motionShortText(param, value)));
        CAPTURE(range.name);
        CHECK(11 + width(range.name) + 2 <= float(button->getWidth()) - 4 - widest);
    }
}

TEST_CASE("The Motion graph works from the keyboard and reads out each step") {
    Window w;
    auto& view = w.open();
    auto& graph = view.laneEditor();
    view.showParam(motion::cutoff);
    const auto handler = graph.createAccessibilityHandler(); // a hidden window has none of its own
    REQUIRE(handler != nullptr);
    REQUIRE(handler->getValueInterface() != nullptr);
    const auto spoken = [&] { return handler->getValueInterface()->getCurrentValueAsString(); };
    CHECK(graph.getTitle().isNotEmpty());
    CHECK(spoken() == "Cutoff step 1, follows the knob, 380 Hz");
    CHECK(key(graph, juce::KeyPress::rightKey));
    CHECK(key(graph, juce::KeyPress::upKey));
    const int first = w.value(motion::cutoff, 1);
    CHECK(first > 380);
    CHECK(first < 420); // about a semitone
    CHECK(spoken() == "Cutoff step 2, " + juce::String(first) + " Hz");
    CHECK(key(graph, juce::KeyPress::downKey));
    CHECK(std::abs(w.value(motion::cutoff, 1) - 380) <= 1);
    CHECK(key(graph, juce::KeyPress::deleteKey));
    CHECK(w.value(motion::cutoff, 1) == motion::off);
    CHECK(key(graph, juce::KeyPress::endKey));
    CHECK(key(graph, juce::KeyPress::returnKey));
    CHECK(w.value(motion::cutoff, 15) == 380);
    CHECK(key(graph, juce::KeyPress::rightKey)); // wraps
    CHECK(graph.cursor() == 0);
    // The ends hold, one press at a time.
    for (int i = 0; i < 900; ++i) key(graph, juce::KeyPress::downKey);
    CHECK(w.value(motion::cutoff, 0) == 40);
    for (int i = 0; i < 40; ++i) key(graph, juce::KeyPress::upKey, juce::ModifierKeys::shiftModifier);
    CHECK(w.value(motion::cutoff, 0) == 10000);
    // Letters go on to the window.
    CHECK_FALSE(key(graph, 'C'));
    CHECK_FALSE(key(graph, 'Z', juce::ModifierKeys::commandModifier));
}

TEST_CASE("The Motion view follows the track, the pattern and its length") {
    Window w;
    auto& view = w.open();
    auto& graph = view.laneEditor();
    view.showParam(motion::decay);
    CHECK(view.shownParam() == motion::decay);
    CHECK(findVisible<juce::Slider>(view, "Acid A Decay") != nullptr);
    w.press('3');
    // Drums have no synth controls, so the view falls back to the first one.
    CHECK(view.shownParam() == motion::gain);
    CHECK(findVisible<juce::Slider>(view, "Drum 08 Decay") == nullptr);
    CHECK(findVisible<juce::Slider>(view, "Drum 08 Crunch high") != nullptr);
    view.showParam(motion::decay);
    CHECK(view.shownParam() == motion::gain);
    w->engine().tracks[2].setLength(64);
    w->pollUi();
    int covered = 0;
    for (int step = 0; step < 64; ++step) {
        CHECK(graph.column(step).getX() == (step ? graph.column(step - 1).getRight() : graph.column(0).getX()));
        CHECK(graph.column(step).getWidth() >= 13);
        covered += graph.column(step).getWidth();
    }
    CHECK(covered <= graph.getWidth());
    key(graph, juce::KeyPress::endKey);
    key(graph, juce::KeyPress::returnKey);
    CHECK(w.value(motion::gain, 63) == 0);
    w->engine().tracks[2].setLength(8);
    w->pollUi();
    CHECK(graph.cursor() == 7);
    CHECK(w.value(motion::gain, 63) == 0); // hidden, not lost
    w->engine().selectSlot(2, 5);
    w->pollUi();
    CHECK(w.value(motion::gain, 63) == motion::off);
}

TEST_CASE("Controls in the Motion view move the real ones, and marks show where motion applies") {
    Window w;
    auto& view = w.open();
    auto* cutoff = findVisible<juce::Slider>(view, "Acid A Cutoff");
    REQUIRE(cutoff != nullptr);
    setValue(*cutoff, 1500);
    CHECK(int(w->engine().bass[0].synth.read()[acid::cutoff]) == 1500);
    CHECK(view.shownParam() == motion::cutoff);
    w->engine().tracks[0].delaySend.store(35); // as a MIDI controller does
    w->pollUi();
    CHECK(findVisible<juce::Slider>(view, "Acid A Delay send")->getValue() == 35);
    // The mixer beside the view shows the same control and has to agree.
    setValue(*findVisible<juce::Slider>(view, "Acid A Gain"), -21);
    setValue(*findVisible<juce::Slider>(view, "Acid A Pan"), 40);
    w->pollUi();
    CHECK(find<juce::Slider>(w->mixerPanel(), "Acid A gain")->getValue() == -21);
    CHECK(find<juce::Slider>(w->mixerPanel(), "Acid A pan")->getValue() == 40);
    CHECK(find<juce::Slider>(w->mixerPanel(), "Acid A delay send")->getValue() == 35);
    view.showParam(motion::cutoff);
    auto* rate = findVisible<juce::Slider>(view, "Acid A Crunch rate");
    REQUIRE(rate != nullptr);
    CHECK(rate->getTextFromValue(3) == "15700 Hz");

    const auto marked = [](juce::Component* c) { REQUIRE(c != nullptr); return bool(c->getProperties()["motionDot"]); };
    auto* opener = textButton(w->trackControls(), "Motion");
    auto* knob = find<juce::Slider>(w->synthVoice(), "Cutoff");
    CHECK_FALSE(marked(opener));
    auto& graph = view.laneEditor();
    key(graph, juce::KeyPress::returnKey);
    w->pollUi();
    CHECK(marked(opener));
    CHECK(marked(knob));
    CHECK(knob->getDescription().isNotEmpty());
    CHECK_FALSE(marked(find<juce::Slider>(w->mixerPanel(), "Acid A gain")));
    view.showParam(motion::gain);
    key(graph, juce::KeyPress::returnKey);
    w->pollUi();
    CHECK(marked(find<juce::Slider>(w->mixerPanel(), "Acid A gain")));
    view.showParam(motion::crunchRate);
    key(graph, juce::KeyPress::returnKey);
    w.press('c');
    w->pollUi();
    auto* crunchRate = findVisible<juce::ComboBox>(*w.panel, "Acid A Crunch rate");
    CHECK(marked(crunchRate));
    CHECK_FALSE(marked(findVisible<juce::ComboBox>(*w.panel, "Acid B Crunch rate")));
    w.press('o');
    view.showParam(motion::gain);
    w.press('2');
    w->pollUi();
    CHECK_FALSE(marked(opener));
    CHECK_FALSE(marked(knob));
    w.press('1');
    click(*textButton(view, "Clear lane"));
    CHECK(w.value(motion::gain, 0) == motion::off);
    CHECK(w.value(motion::cutoff, 0) == 1500);
    view.showParam(motion::crunchRate);
    click(*textButton(view, "Clear lane"));
    click(*textButton(view, "Clear all"));
    CHECK(w.value(motion::cutoff, 0) == motion::off);
    w->pollUi();
    CHECK_FALSE(marked(opener));
    CHECK(knob->getDescription().isEmpty());
    click(*textButton(view, "Undo"));
    CHECK(w.value(motion::cutoff, 0) == 1500);
    CHECK(view.shownParam() == motion::cutoff);
}

TEST_CASE("Record is armed by its button or Shift and O, and undo returns to the right track") {
    Window w;
    auto& view = w.open();
    auto* record = find<juce::TextButton>(view, "Record motion");
    REQUIRE(record != nullptr);
    click(*record);
    CHECK(w->motionEditor().recording());
    CHECK(record->getToggleState());
    auto* opener = &w->trackControls().motionOpener();
    CHECK(opener->getButtonText() == "Rec");
    w.press('O', juce::ModifierKeys::shiftModifier);
    CHECK_FALSE(w->motionEditor().recording());
    CHECK_FALSE(record->getToggleState());
    CHECK(opener->getButtonText() == "Motion");
    // Shift + O works without opening the view.
    w->showMotion(false);
    w.press('O', juce::ModifierKeys::shiftModifier);
    CHECK(w->motionEditor().recording());
    CHECK_FALSE(view.isVisible());
    // Stopped transport records nothing.
    w->engine().tracks[1].pan.store(40);
    w->pollUi();
    CHECK_FALSE(w->motionEditor().touching());
    CHECK_FALSE(w->motionEditor().canUndo());

    w->motionEditor().set(1, 0, motion::pan, 3, 25);
    w.press('4');
    w.open();
    w.press('Z', juce::ModifierKeys::commandModifier);
    CHECK(w->trackIndex() == 1);
    CHECK(view.isVisible());
    CHECK(view.shownParam() == motion::pan);
    CHECK(w->motionEditor().get(1, 0, motion::pan, 3) == motion::off);
}

TEST_CASE("Copy, paste, double, new and reopen carry motion with its pattern") {
    Window w;
    auto& moves = w->motionEditor();
    auto* bank = &w->patternBank();
    moves.set(0, 0, motion::cutoff, 2, 900);
    click(*textButton(*bank, "Copy"));
    w->engine().selectSlot(0, 1);
    w->pollUi();
    CHECK(moves.get(0, 1, motion::cutoff, 2) == motion::off);
    click(*textButton(*bank, "Paste"));
    CHECK(moves.get(0, 1, motion::cutoff, 2) == 900);
    w->engine().tracks[0].setLength(8);
    click(*textButton(*bank, "Double"));
    CHECK(w->engine().tracks[0].steps() == 16);
    CHECK(moves.get(0, 1, motion::cutoff, 10) == 900);
    CHECK(moves.get(0, 0, motion::cutoff, 10) == motion::off);

    const juce::File file(juce::String((w.folder.path / "moved.fbproj").string()));
    w->saveProject(file);
    moves.arm(true);
    moves.clearAll(0, 1);
    w->openProject(file);
    CHECK(moves.get(0, 1, motion::cutoff, 10) == 900);
    CHECK_FALSE(moves.recording()); // a project never opens recording
    CHECK_FALSE(moves.canUndo());
}

TEST_CASE("A MIDI controller is assigned in the Motion view, moves the control and records it") {
    Window w;
    auto& view = w.open();
    auto& midi = w->timelinePanel();
    auto& engine = w->engine();
    auto* learn = textButton(view, "Learn");
    REQUIRE(learn != nullptr);
    CHECK(learn->getTooltip().isNotEmpty());
    view.showParam(motion::cutoff);
    click(*learn); // no input is open in this test, so nothing starts waiting
    CHECK(midi.learning() == -1);

    midi.learnFor(targets::of(0, motion::cutoff));
    w->pollUi();
    CHECK(learn->getButtonText() == "Cancel");
    // Choosing another control or track moves the waiting assignment with it.
    view.showParam(motion::crunchMix);
    CHECK(midi.learning() == targets::of(0, motion::crunchMix));
    w->selectTrack(2);
    CHECK(midi.learning() == targets::of(2, motion::crunchMix));
    w->selectTrack(0);
    view.showParam(motion::cutoff);
    engine.midiIn.receive(0xb2, 74, 127); // channel 3
    w->pollUi();
    CHECK(midi.learning() == -1);
    CHECK(engine.mapping.keys[size_t(targets::of(0, motion::cutoff))] == 2 * 128 + 74);
    CHECK(int(engine.bass[0].synth.read()[acid::cutoff]) == 10000);
    w->pollUi();
    CHECK(learn->getButtonText() == "Clear CC");
    CHECK(learn->getTitle() == "Clear MIDI controller");
    CHECK(TimelineView::controller(2 * 128 + 74) == "CC 74 ch 3");

    // The knob in the step editor follows, and Undo in Song view takes it back.
    w->showMotion(false);
    auto* knob = find<juce::Slider>(w->synthVoice(), "Cutoff");
    engine.midiIn.receive(0xb2, 74, 0);
    w->pollUi();
    CHECK(knob->getValue() == 40);

    // The same knob is recorded as motion.
    w->recordMotion(true);
    engine.prepare(48000);
    engine.play();
    std::vector<float> leftBuffer(1600), rightBuffer(1600);
    float* planes[]{leftBuffer.data(), rightBuffer.data()};
    for (int i = 0; i < 20; ++i) {
        engine.midiIn.receive(0xb2, 74, 60 + i);
        for (int at = 0; at < 1600; at += 400) {
            float* part[]{planes[0] + at, planes[1] + at};
            engine.render(part, 2, 400);
        }
        w->pollUi();
    }
    engine.stop();
    w->recordMotion(false);
    const auto& moves = w->motionEditor().slot(0, 0);
    CHECK((moves.used >> motion::cutoff & 1u) != 0);

    w->showMotion(true);
    CHECK(view.shownParam() == motion::cutoff);
    click(*learn); // Clear CC
    CHECK(engine.mapping.keys[size_t(targets::of(0, motion::cutoff))] == -1);
    CHECK(learn->getButtonText() == "Learn");
    midi.learnFor(targets::of(0, motion::cutoff));
    w->showMotion(false);
    CHECK(midi.learning() == -1);
}

TEST_CASE("Song view lists every control that a MIDI controller can move") {
    Window w;
    w.press('t');
    auto* list = findVisible<juce::ComboBox>(*w.panel, "Map a MIDI controller to this parameter");
    if (!list) list = findVisible<juce::ComboBox>(*w.panel, "MIDI mapping target");
    REQUIRE(list != nullptr);
    CHECK(list->getNumItems() == midi::Mapping::targets);
    std::set<juce::String> names;
    for (int i = 0; i < midi::Mapping::targets; ++i) {
        list->setSelectedId(i + 1, juce::dontSendNotification);
        CHECK(list->getText().isNotEmpty());
        names.insert(list->getText());
    }
    CHECK(int(names.size()) == midi::Mapping::targets);
    list->setSelectedId(targets::of(1, motion::envMod) + 1, juce::dontSendNotification);
    CHECK(list->getText() == "Acid B env mod");
}
