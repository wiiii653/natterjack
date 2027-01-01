#include "MotionView.h"
#include "Panel.h"
#include <cmath>

namespace fb {
using namespace juce;
namespace {
constexpr int columns = 7, cellX = 14, cellStride = 128, cellWidth = 125, cellY = 46, rowStride = 60;
const char* rates[]{"Full", "50066 Hz", "25033 Hz", "15700 Hz", "12517 Hz", "6258 Hz"};
// Frequencies and times cover several octaves, so equal distances on screen are
// equal ratios, as they are heard.
bool logarithmic(int param) { return param == motion::cutoff || param == motion::decay; }
}

String motionText(int param, int value) {
    if (param == motion::crunchRate) return rates[size_t(jlimit(0, 5, value))];
    return String(value) + motion::ranges[size_t(param)].unit;
}

String motionShortText(int param, int value) {
    static const char* brief[]{"Full", "50k", "25k", "15.7k", "12.5k", "6.3k"};
    return param == motion::crunchRate ? String(brief[jlimit(0, 5, value)]) : motionText(param, value);
}

MotionGraph::MotionGraph(MotionEditor& e) : editor(e) {
    setWantsKeyboardFocus(true);
    setMouseCursor(MouseCursor::CrosshairCursor);
}

double MotionGraph::position(int param, int value) {
    const auto& range = motion::ranges[size_t(param)];
    if (logarithmic(param))
        return std::log(double(value) / range.low) / std::log(double(range.high) / range.low);
    return double(value - range.low) / (range.high - range.low);
}

int MotionGraph::valueOf(int param, double at) {
    const auto& range = motion::ranges[size_t(param)];
    at = jlimit(0.0, 1.0, at);
    const double value = logarithmic(param) ? range.low * std::pow(double(range.high) / range.low, at)
                                            : range.low + at * (range.high - range.low);
    return jlimit(range.low, range.high, roundToInt(value));
}

Rectangle<int> MotionGraph::column(int index) const {
    const auto area = plot();
    const int left = area.getX() + index * area.getWidth() / length;
    const int right = area.getX() + (index + 1) * area.getWidth() / length;
    return {left, area.getY(), right - left, area.getHeight()};
}

int MotionGraph::stepAt(int x) const {
    const auto area = plot();
    int found = jlimit(0, length - 1, (x - area.getX()) * length / jmax(1, area.getWidth()));
    // Columns are rounded to whole pixels, so check the neighbours.
    while (found > 0 && x < column(found).getX()) --found;
    while (found < length - 1 && x >= column(found).getRight()) ++found;
    return found;
}

int MotionGraph::valueAt(int y) const {
    const auto area = plot();
    return valueOf(param, 1.0 - double(y - area.getY()) / jmax(1, area.getHeight() - 1));
}

int MotionGraph::yOf(int value) const {
    const auto area = plot();
    return area.getY() + roundToInt((1.0 - position(param, value)) * (area.getHeight() - 1));
}

void MotionGraph::show(int newTrack, int newSlot, int newParam, int newLength) {
    if (newTrack == track && newSlot == slot && newParam == param && newLength == length) return;
    if (drawing) { editor.endDrag(); drawing = false; }
    track = newTrack;
    slot = newSlot;
    param = newParam;
    length = jlimit(1, Pattern::capacity, newLength);
    step = jmin(step, length - 1);
    refresh();
    repaint();
    cursorChanged();
}

void MotionGraph::refresh() {
    const auto& now = editor.slot(track, slot).lanes[size_t(param)];
    if (now == shown) return;
    shown = now;
    repaint();
    cursorChanged();
}

void MotionGraph::setPlayhead(int next) {
    if (next == playhead) return;
    for (const int at : {playhead, next})
        if (at >= 0 && at < length) repaint(column(at).withTop(0).withBottom(getHeight()));
    playhead = next;
}

void MotionGraph::setKnob(int value) {
    if (value == knob) return;
    knob = value;
    repaint();
}

void MotionGraph::paint(Graphics& g) {
    ui::box(g, getLocalBounds().toFloat(), ui::ink, ui::rim, 8);
    const auto area = plot();
    const auto& range = motion::ranges[size_t(param)];
    const int width = column(0).getWidth();
    const int every = width >= 24 ? 1 : 4;
    const int rest = range.low < 0 && range.high > 0 && param != motion::gain ? yOf(0) : area.getBottom() - 1;
    for (int i = 0; i < length; ++i) {
        const auto cell = column(i);
        if (i / 4 % 2 == 0) {
            g.setColour(ui::surface);
            g.fillRect(cell);
        }
        if (i == playhead) {
            g.setColour(ui::amber.withAlpha(0.28f));
            g.fillRect(cell);
        }
        if (i % every == 0)
            ui::label(g, String(i + 1), cell.getX(), 3, jmax(cell.getWidth(), 24), 18, 12,
                      i == playhead ? ui::amber : i % 4 ? ui::dim : ui::bright,
                      every == 1 ? Justification::centred : Justification::centredLeft);
        const auto body = cell.reduced(cell.getWidth() > 6 ? 2 : 0, 0);
        const int value = shown[size_t(i)];
        if (value == motion::off) { // the knob applies here
            g.setColour(ui::dim.withAlpha(0.55f));
            g.fillRect(body.getX(), yOf(knob), body.getWidth(), 1);
            continue;
        }
        const int y = yOf(value);
        g.setColour(ui::mint.withAlpha(0.32f));
        g.fillRect(body.getX(), jmin(y, rest), body.getWidth(), std::abs(rest - y) + 1);
        g.setColour(ui::mint);
        g.fillRect(body.getX(), jmax(area.getY(), y - 1), body.getWidth(), 3);
    }
    if (rest != area.getBottom() - 1) {
        g.setColour(ui::rim);
        g.drawHorizontalLine(rest, float(area.getX()), float(area.getRight()));
    }
    g.setColour(hasKeyboardFocus(false) ? ui::bright : ui::dim);
    g.drawRect(column(step), 1);
}

String MotionGraph::cursorValue() const {
    const int value = shown[size_t(step)];
    return String(motion::ranges[size_t(param)].name) + " step " + String(step + 1) + ", "
        + (value == motion::off ? "follows the knob, " + motionText(param, knob) : motionText(param, value));
}

void MotionGraph::moveTo(int next) {
    step = jlimit(0, length - 1, next);
    repaint();
    cursorChanged();
    if (onChange) onChange();
}

void MotionGraph::edited() {
    refresh();
    repaint();
    if (onChange) onChange();
}

bool MotionGraph::keyPressed(const KeyPress& key) {
    const auto mods = key.getModifiers();
    if (mods.isCommandDown() || mods.isAltDown()) return false;
    const auto is = [&](int code) { return key.isKeyCode(code); };
    if (is(KeyPress::leftKey) || is(KeyPress::rightKey))
        moveTo((step + (is(KeyPress::leftKey) ? length - 1 : 1)) % length);
    else if (is(KeyPress::homeKey)) moveTo(0);
    else if (is(KeyPress::endKey)) moveTo(length - 1);
    else if (is(KeyPress::upKey) || is(KeyPress::downKey)) {
        const auto& range = motion::ranges[size_t(param)];
        const int now = shown[size_t(step)] == motion::off ? knob : int(shown[size_t(step)]);
        const int way = is(KeyPress::upKey) ? 1 : -1;
        int next = now + way * (mods.isShiftDown() ? jmax(1, (range.high - range.low) / 10) : 1);
        // One press is about a semitone for cutoff and decay.
        if (logarithmic(param)) {
            next = valueOf(param, position(param, now) + way * (mods.isShiftDown() ? 0.1 : 0.0104));
            if (next == now) next += way;
        }
        editor.set(track, slot, param, step, jlimit(range.low, range.high, next));
        edited();
    }
    else if (is(KeyPress::returnKey)) { editor.set(track, slot, param, step, knob); edited(); }
    else if (is(KeyPress::deleteKey) || is(KeyPress::backspaceKey)) {
        editor.set(track, slot, param, step, motion::off);
        edited();
    }
    else return false;
    return true;
}

void MotionGraph::mouseDown(const MouseEvent& e) {
    if (!isEnabled()) return;
    if (drawing) editor.endDrag();
    erasing = e.mods.isPopupMenu() || e.mods.isRightButtonDown();
    drawing = true;
    editor.beginDrag();
    lastStep = -1;
    draw(e);
}

void MotionGraph::mouseDrag(const MouseEvent& e) { if (drawing) draw(e); }

void MotionGraph::mouseUp(const MouseEvent&) {
    if (!drawing) return;
    drawing = false;
    editor.endDrag();
}

void MotionGraph::draw(const MouseEvent& e) {
    const int at = stepAt(e.x), value = valueAt(e.y);
    // A fast drag skips columns. Fill them on a straight line on screen.
    const int from = lastStep < 0 ? at : lastStep;
    const double start = lastStep < 0 ? position(param, value) : position(param, lastValue);
    const double finish = position(param, value);
    const int count = std::abs(at - from);
    for (int i = count == 0 ? 0 : 1; i <= count; ++i) {
        const int index = from + (at > from ? i : -i);
        const int drawn = i == count ? value : valueOf(param, start + (finish - start) * i / count);
        editor.set(track, slot, param, index, erasing ? int(motion::off) : drawn);
    }
    lastStep = at;
    lastValue = value;
    step = at;
    edited();
}

MotionView::MotionView(Panel& parent)
    : panel(parent), engine(parent.engine()), editor(parent.motionEditor()), lane(parent.motionEditor()) {
    setTitle("Motion");
    setOpaque(true);
    const auto button = [&](ui::Button& b, int x, int w, Colour on, const String& title, const String& hint) {
        ui::addButton(panel.style(), *this, b, {x, 8, w, 28}, on);
        b.setTitle(title);
        b.setTooltip(hint);
    };
    button(record, 252, 96, ui::amber, "Record motion",
           "Turn a control while the pattern plays and each step takes its value (Shift + O).");
    record.setToggleable(true);
    record.onClick = [this] { panel.recordMotion(!editor.recording()); };
    button(undo, 364, 72, ui::mint, "Undo motion", "Undo the last motion edit or recorded movement (Ctrl/Cmd + Z).");
    button(redo, 440, 72, ui::mint, "Redo motion", "Redo a motion edit (Ctrl/Cmd + Shift + Z).");
    button(clearLane, 528, 104, ui::mint, "Clear lane", "Remove the shown control's motion from this pattern.");
    button(clearAll, 636, 92, ui::mint, "Clear all motion", "Remove all motion from this pattern. Notes stay.");
    button(learn, 738, 88, ui::violet, "Learn MIDI controller", "");
    learn.onClick = [this] {
        auto& midi = panel.timelinePanel();
        const int target = targets::of(panel.trackIndex(), param);
        if (midi.learning() >= 0) midi.learnFor(-1);
        else if (engine.mapping.keys[size_t(target)] >= 0) midi.unassign(target);
        else if (midi.inputOpen()) midi.learnFor(target);
        else panel.showError("Choose a MIDI input first: press T and select it under MIDI in.");
        sync();
    };
    button(back, 836, 68, ui::amber, "Motion Back", "Return to the step editor (Esc or O).");
    undo.onClick = [this] { history(false); };
    redo.onClick = [this] { history(true); };
    clearLane.onClick = [this] {
        editor.clear(panel.trackIndex(), engine.tracks[size_t(panel.trackIndex())].selected(), param);
        panel.announce(String(motion::ranges[size_t(param)].name) + " motion cleared");
        sync();
    };
    clearAll.onClick = [this] {
        editor.clearAll(panel.trackIndex(), engine.tracks[size_t(panel.trackIndex())].selected());
        panel.announce("Motion cleared");
        sync();
    };
    back.onClick = [this] { panel.showMotion(false); };
    for (int p = 0; p < motion::count; ++p) {
        const auto& range = motion::ranges[size_t(p)];
        const int x = cellX + p % columns * cellStride, y = cellY + p / columns * rowStride;
        auto& name = names[size_t(p)];
        ui::addButton(panel.style(), *this, name, {x, y, cellWidth, 25}, ui::mint);
        name.setButtonText(range.name);
        name.setChoice();
        name.setName("Motion control");
        name.onClick = [this, p] { showParam(p); };
        auto& knob = knobs[size_t(p)];
        ui::addSlider(panel.style(), *this, knob, {x, y + 27, cellWidth, 28}, range.name, range.low, range.high,
                      range.low, range.unit);
        // The value stands beside the name, so the slider gets the whole width
        // and is long enough to play.
        knob.setTextBoxStyle(Slider::NoTextBox, false, 0, 0);
        if (p == motion::crunchRate) knob.textFromValueFunction = [p](double value) { return motionText(p, roundToInt(value)); };
        knob.setTooltip(String(range.name) + "   " + motionText(p, range.low) + " to " + motionText(p, range.high)
                        + ". Double-click to reset.");
        if (logarithmic(p)) knob.setSkewFactorFromMidPoint(std::sqrt(double(range.low) * range.high));
        if (p == motion::gain) knob.setSkewFactorFromMidPoint(-12);
        knob.onValueChange = [this, p] {
            MotionEditor::setControl(engine, panel.trackIndex(), p, roundToInt(knobs[size_t(p)].getValue()));
            showParam(p);
        };
    }
    addAndMakeVisible(lane);
    lane.setBounds(cellX, 172, 892, 254);
    lane.setTitle("Motion steps");
    lane.setHelpText("Left and Right choose a step, Up and Down change it, Enter takes the knob, Delete clears it.");
    lane.onChange = [this] { updateHint(); };
    sync();
}

void MotionView::showParam(int next) {
    if (next < 0 || next >= motion::available(panel.trackIndex()) || next == param) return;
    param = next;
    sync();
}

void MotionView::stopLearning() {
    if (panel.timelinePanel().learning() >= 0) panel.timelinePanel().learnFor(-1);
}

void MotionView::sync() {
    const int track = panel.trackIndex();
    if (param >= motion::available(track)) param = motion::gain;
    // A waiting Learn follows the control on screen.
    if (isVisible() && panel.timelinePanel().learning() >= 0
        && panel.timelinePanel().learning() != targets::of(track, param))
        panel.timelinePanel().learnFor(targets::of(track, param));
    for (int p = 0; p < motion::count; ++p) {
        const bool visible = p < motion::available(track);
        auto& name = names[size_t(p)];
        auto& knob = knobs[size_t(p)];
        name.setVisible(visible);
        knob.setVisible(visible);
        const auto prefix = ui::trackName(track) + " " + motion::ranges[size_t(p)].name;
        name.setTitle(prefix + " motion");
        name.setTooltip("Show the motion of " + prefix + ". An amber dot marks a control with motion in this pattern.");
        name.setToggleState(p == param, dontSendNotification);
        knob.setTitle(prefix);
        knob.setDoubleClickReturnValue(true, p >= motion::cutoff
            ? acid::ranges[size_t(p - motion::cutoff)].initial : p == motion::crunchRate ? 2 : 0);
    }
    poll();
    repaint();
}

void MotionView::poll() {
    const int track = panel.trackIndex();
    const auto& source = engine.tracks[size_t(track)];
    const int slot = source.selected();
    const auto& moves = editor.slot(track, slot);
    for (int p = 0; p < motion::available(track); ++p) {
        auto& knob = knobs[size_t(p)];
        const int value = MotionEditor::control(engine, track, p);
        ui::follow(knob, value);
        auto& name = names[size_t(p)];
        ui::markMotion(name, (moves.used >> p & 1u) != 0);
        const auto text = motionShortText(p, value);
        if (name.getProperties()["valueText"].toString() != text) {
            name.getProperties().set("valueText", text);
            name.repaint();
        }
    }
    lane.setKnob(MotionEditor::control(engine, track, param));
    lane.show(track, slot, param, source.steps());
    lane.refresh();
    const auto playing = source.moves.cursor();
    lane.setPlayhead(engine.playing() && playing.slot == slot ? playing.step : -1);
    record.setToggleState(editor.recording(), dontSendNotification);
    undo.setEnabled(editor.canUndo());
    redo.setEnabled(editor.canRedo());
    clearLane.setEnabled((moves.used >> param & 1u) != 0);
    clearAll.setEnabled(moves.used != 0);
    const bool learning = panel.timelinePanel().learning() >= 0;
    const int key = engine.mapping.keys[size_t(targets::of(track, param))];
    const auto text = learning ? "Cancel" : key >= 0 ? "Clear CC" : "Learn";
    if (learn.getButtonText() != text || learn.getTooltip().isEmpty()) {
        learn.setButtonText(text);
        learn.setTitle(learning ? "Cancel MIDI learn" : key >= 0 ? "Clear MIDI controller" : "Learn MIDI controller");
        learn.setToggleState(learning, dontSendNotification);
        learn.setTooltip(learning ? "Stop waiting for a MIDI controller."
            : key >= 0 ? "Stop this MIDI controller from moving the shown control."
                       : "Move a knob on your MIDI controller to assign it to the shown control.");
    }
    updateHint();
}

void MotionView::history(bool forward) {
    if (forward ? !editor.canRedo() : !editor.canUndo()) return;
    const auto place = forward ? editor.redo() : editor.undo();
    if (place.track < 0) return;
    if (place.track != panel.trackIndex()) panel.selectTrack(place.track);
    param = place.param;
    panel.announce(String(forward ? "Redid " : "Undid ") + motion::ranges[size_t(place.param)].name + " motion, "
                   + ui::trackName(place.track) + " pattern " + String(Pattern::label(place.slot)));
    sync();
}

void MotionView::updateHint() {
    const int track = panel.trackIndex();
    const int slot = engine.tracks[size_t(track)].selected(), step = lane.cursor();
    const int value = editor.get(track, slot, param, step);
    const int key = engine.mapping.keys[size_t(targets::of(track, param))];
    const auto text = "Pattern " + String(Pattern::label(slot)) + "   /   Step " + String(step + 1) + "   /   "
        + motion::ranges[size_t(param)].name + "   "
        + (value == motion::off ? "knob, " + motionText(param, MotionEditor::control(engine, track, param))
                                : motionText(param, value))
        + (key < 0 ? String() : "   /   " + TimelineView::controller(key));
    String now;
    if (panel.timelinePanel().learning() >= 0) now = "Move a MIDI controller...";
    else if (editor.recording())
        now = editor.touching() ? "Recording"
            : editor.ready() ? "Armed. Move a control."
            : engine.timeline.read().enabled ? "Switch to Pattern mode to record."
            : engine.playing() ? "Wait for the count-in." : "Armed. Press Play.";
    const bool idle = !editor.touching() && panel.timelinePanel().learning() < 0;
    if (text == readout && now == status && idle == waiting) return;
    readout = text;
    status = now;
    waiting = idle;
    repaint(0, 428, getWidth(), 30);
}

void MotionView::paint(Graphics& g) {
    g.fillAll(ui::base);
    ui::label(g, "MOTION  /  " + ui::trackName(panel.trackIndex()), 18, 8, 230, 28, 18, ui::mint);
    ui::label(g, readout, 18, 430, 520, 24, 15, ui::bright);
    ui::label(g, status, 544, 430, 360, 24, 15, waiting ? ui::dim : ui::amber, Justification::centredRight);
    ui::label(g, "Draw with the mouse, right-drag to clear. Arrows move and adjust, Enter takes the knob, Delete clears.",
              18, 456, 886, 22, 13, ui::dim);
}

void Panel::recordMotion(bool on) {
    if (on == motionEdits.recording()) return;
    motionEdits.arm(on);
    announce(on ? "Motion recording on. Play a pattern and move a control." : "Motion recording off");
    if (motionView->isVisible()) motionView->poll();
    trackControlsUi->updateMotion(on);
}

void Panel::showMotion(bool visible) {
    if (!motionView || visible == motionView->isVisible()) return;
    if (visible) {
        showEffects(false); // closes every other view
        showChip(false);
        startView(*motionView);
    }
    coverEditor(visible);
    if (!visible) {
        motionView->stopLearning();
        endView(*motionView, trackControlsUi->motionOpener());
    }
    motionView->setVisible(visible);
    if (visible) {
        motionView->sync();
        motionView->toFront(false);
        raiseSidePanel();
    } else {
        syncVoice();
        refreshEditor();
    }
    footerPanel().setHint(visible ? "Motion moves a control step by step in this pattern. O or Esc returns to steps." : String());
    viewChanged(*motionView, visible, &trackControlsUi->motionOpener());
    repaint();
}
}
