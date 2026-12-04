# KDE Wayland debug text workflow

Session 1 keeps KDE's GlobalShortcuts portal and captures before opening the picker. For stock editors, copy and paste use the keyboard and clipboard portals or, with `LANG_ASS_LOCAL_TOOLS=1`, an existing `ydotool` setup and `wl-clipboard`. The local path waits for a fresh clipboard offer rather than comparing text, so identical text can be copied again.

Both bundled Prompts append the same fixed phrase in the stock-editor debug path. After the picker closes, paste follows keyboard focus without verifying the destination. This is a debug exception, not the normal-use safety policy; the app keeps no request history, but clipboard managers may retain content. The disposable fixture remains agent-only and verifies its replacement target independently.
