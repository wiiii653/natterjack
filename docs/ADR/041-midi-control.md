# ADR 041 — MIDI controllers for every track control

A MIDI controller could move 16 controls: four gains, four pans and eight master effects. The controls people turn while a pattern plays, above all the synth filter, were missing. A controller can now move all 54: the old 16 and the other controls that [Motion](040-motion.md) covers, twelve on each synth and seven on each drum track.

## Numbers and names

`midi::Mapping` is still one flat list with a key for each control. The first 16 places keep their meaning, because every project since schema 3 stores them as the `midiCC` array. The new places follow, track by track. [Targets.h](../../src/sequencer/Targets.h) translates between a place, its track and its control, and both directions are checked against each other in a test.

In a project the new assignments are stored by name in `midiCCSound`, not by number. A control added later then needs no new schema rule and cannot shift the others. The field is written only when it is needed, so all other projects keep their bytes. It belongs to schema 10, which stays open until 1.3 is published. See the [project format](../PROJECT_SCHEMA.md#schema-10--motion-and-midi-controllers).

## Scaling

The values 0 to 127 cover the whole range of a control. Most move in equal steps. Cutoff and Decay move by equal ratios, 40 × 250^(v/127) Hz and 20 × 60^(v/127) ms, the same curves as their step locks. With equal steps, three quarters of the knob would sit above 2500 Hz, where little happens. One of the 127 steps changes Cutoff by 4.4%, about three quarters of a semitone, so a slow sweep at high resonance can be heard as steps. 14-bit controllers, which would avoid that, are not supported.

## Learning

There is one assignment at a time waiting for a controller, held by the Song view as before. The Motion view asks for it on behalf of the control it shows. While it waits, showing another control or track moves the request there. Closing the view cancels it. This keeps one list, one undo history and one place that reads the MIDI input.

A learned controller moves the real control, 30 times a second, and nothing else knows where the change came from. Motion recording therefore works with a controller without any code of its own.

## Alternatives

- **A new list beside the old one.** Two lists would need their own duplicate checks, learning and undo.
- **Making `midiCC` 54 long.** Every project would change, and older versions could not open any of them.
- **Learning with a right click on any knob.** Quick to use, but hidden, and it needs a second way for the keyboard. It can still be added on top.
- **Relative and 14-bit controllers.** Useful, but each maker sends them differently. Left for later.
