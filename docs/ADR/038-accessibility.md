# ADR 038 — Accessibility and keyboard focus

Keep keyboard traversal in the assembled UI. The same ordered sections drive Tab and F6. Traversal skips disabled or hidden controls and uses the applied layout to skip controls covered by the side panel. Synth rows keep one Tab stop each and the drum grid uses one moving cursor component. Existing mouse controls and project state remain in place. F6 and opening a view share one anchor per section: the control in use, or the first one available while that is covered or disabled. A view's anchor is a button or a grid, so arrow keys pressed right after opening it do not change a setting.

Small button and group handlers extend the JUCE controls. Drawn surfaces expose a read-only cursor value on request. The message thread posts status announcements at transitions. Normal playback and meters need no accessibility announcements. The engine is independent of these changes.

We considered individual focusable cells for every step and drum. That made common edits require too many Tab presses and added accessibility objects for information the cursor can provide. The pinned JUCE bridge is available on Windows and macOS. Testing on both platforms with a screen reader remains a separate manual check.

## Lost modifier releases on X11

When another window receives a key release, JUCE 8.0.6 can keep reporting Alt, Ctrl or Shift until the pointer moves. Its key table refreshes on focus return. The main window observes modifier changes and checks the table before JUCE constructs the next shortcut. A message-thread timer also checks while a known modifier is held, since a modal dialog can receive the next event. Only clear a flag when its key was observed down and both left and right keys are now up. Clearing every flag on focus gain would break held shortcuts and remapped modifiers. The X11 key codes are specific to the pinned JUCE implementation.
