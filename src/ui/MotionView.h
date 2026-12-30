#pragma once
#include "UiStyle.h"
#include "sequencer/MotionEditor.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace fb {
class Panel;

// The value of a motion control as text, "380 Hz" or "15700 Hz" for a rate.
juce::String motionText(int param, int value);
// The same for the narrow control buttons, "15.7k" for a rate.
juce::String motionShortText(int param, int value);

// Draws one control's motion across the pattern. The mouse draws, the keyboard
// moves a cursor and adjusts the step under it.
class MotionGraph final : public ui::CursorSurface {
public:
    explicit MotionGraph(MotionEditor&);
    void show(int track, int slot, int param, int length);
    void setPlayhead(int step);
    void setKnob(int value);
    void refresh();
    void paint(juce::Graphics&) override;
    bool keyPressed(const juce::KeyPress&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    int cursor() const { return step; }
    // Pixels used by one step and one value, for tests as well as drawing.
    juce::Rectangle<int> column(int index) const;
    int valueAt(int y) const;
    int yOf(int value) const;
    static double position(int param, int value);
    static int valueOf(int param, double position);
    std::function<void()> onChange;
private:
    juce::String cursorValue() const override;
    juce::Rectangle<int> plot() const { return getLocalBounds().withTrimmedTop(20).reduced(6, 4); }
    int stepAt(int x) const;
    void draw(const juce::MouseEvent&);
    void moveTo(int);
    void edited();
    MotionEditor& editor;
    int track = 0, slot = 0, param = 0, length = 16;
    int step = 0, playhead = -1, knob = 0;
    int lastStep = -1, lastValue = 0;
    bool erasing = false, drawing = false;
    motion::Lane shown = motion::emptyLane();
};

class MotionView final : public ui::Group {
public:
    explicit MotionView(Panel&);
    void paint(juce::Graphics&) override;
    void sync();
    void poll();
    void history(bool redo);
    juce::Component& anchor() { return record; }
    MotionGraph& laneEditor() { return lane; }
    int shownParam() const { return param; }
    void showParam(int);
    void stopLearning();
private:
    void updateHint();
    Panel& panel;
    Engine& engine;
    MotionEditor& editor;
    std::array<ui::Button, motion::count> names;
    std::array<ui::Slider, motion::count> knobs;
    ui::Button record{"Record"}, undo{"Undo"}, redo{"Redo"}, clearLane{"Clear lane"}, clearAll{"Clear all"}, learn{"Learn"}, back{"Back"};
    MotionGraph lane;
    int param = motion::gain;
    juce::String readout, status;
    bool waiting = false;
};
}
