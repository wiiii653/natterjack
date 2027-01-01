# ADR 040 — Motion

Motion is control movement stored in a pattern. Turn a knob while the pattern plays and each step remembers where the knob was. The same values can be drawn by hand.

## What it covers

Fourteen controls on each synth: gain, pan, both sends, five Crunch controls and the filter controls Cutoff, Resonance, Env mod, Decay and Accent. Drum tracks have the first nine. Each of the 16 patterns of a track has its own motion, 64 optional values for each control.

A step has either a value or nothing. A value replaces the knob while that step plays. Without one, the knob applies. A step lock comes before motion, because it belongs to one note and motion belongs to the track.

Values are the same whole numbers the knobs use. That gives one rule to test: motion with the same value on every step must sound exactly like the knob at that value, bit for bit.

## Playing it

The engine looks up values on the nominal step edge. An early note can start before that edge. The existing 5 ms smoothing of each control turns the step into a short glide, so nothing new has to be smoothed. The first step after a start begins on its own values. Otherwise every start would glide from the knobs.

Motion follows the pattern that sounds, not the one on screen, so launches, songs and rests need no special cases. A rest returns the track to its knobs. An export tail keeps the values of the last step.

Stems contain motion of gain, pan, Crunch and the synth. Sends stay out of stems, as before.

## Sharing it between threads

The window edits a private copy of a pattern's motion and publishes the whole pattern through `TripleBuffer` ([source](../../src/sequencer/TripleBuffer.h)), the protocol that [ADR 032](032-whole-pattern-publication.md) uses for notes. The audio thread takes the newest version at the start of each block. It never waits and can never read half an edit. The buffers live on the heap, about 115 KB a track.

Paste, Double, Clear all, Undo and Redo assemble all changed lanes before publishing one slot. In the other direction, the audio thread publishes the slot and step together as one lock-free integer at the nominal step edge. The recorder reads this integer once per poll. The value −1 means there is no dispatched step yet, the track is at rest or playback has stopped. A newer step replaces the earlier one. Separate reads could write the previous step into a newly launched pattern.

Notes and motion are published separately. Pasting a pattern can therefore change its notes one audio block before its motion. A block is a few milliseconds, and joining the two would have meant changing the note protocol.

## Recording

`MotionEditor` watches the controls themselves, 30 times a second. It does not care what moved them, so the mouse, the keyboard and a mapped MIDI controller all record. After the first change, each step takes the control’s value. A mouse gesture ends on release. Keyboard and MIDI gestures end after ten quiet polls, about a third of a second. One such touch is one undo step. Steps that pass between two looks are filled in.

A preset, an undone mixer change or an opened project moves controls without anybody playing them. Those jumps are not recorded. Recording waits in Song mode, because songs play patterns that are not on screen, and during a count-in.

## Saving it

Motion needs project schema 10. A project without motion or extended MIDI assignments still saves the lowest schema that fits, with the same bytes as before. See the [project format](../PROJECT_SCHEMA.md#schema-10--motion-and-midi-controllers).

## Alternatives

- **Free automation curves.** Smoother, but hard to read and edit on a step grid, and a second timing system beside the steps.
- **Recording knob events with their time.** Exact, but editing one step would mean finding events, and changing the pattern length would cut curves in the middle.
- **More step locks.** Locks belong to notes. They cannot move gain or a send where no note plays, and the packed step format is full.
- **Moving the knobs on screen during playback.** Rejected for now: a moving knob cannot be grabbed, and it would hide the manual value that the empty steps use. An amber dot marks a control that motion overrides.
