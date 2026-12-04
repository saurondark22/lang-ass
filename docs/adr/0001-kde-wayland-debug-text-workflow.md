# KDE Wayland debug text workflow

On KDE Wayland, Mode shortcuts attempt clipboard capture before opening the picker using an existing `ydotool` setup and `wl-clipboard`. The app does not request Remote Desktop permission or provision the helper. If capture is unavailable, the picker accepts manual input. Capture depends on a fresh clipboard offer, not on whether the text differs from the previous offer.

After the picker closes and local inference succeeds, captured Proofread and Rewrite results paste into the focused field without verifying the destination. This can overwrite newer clipboard contents; history and sync can retain them. The current KDE milestone uses this workflow until safe replacement adapters exist. Manual input yields a copyable text result; audio never pastes. The disposable fixture stays agent-only, verifies the replacement target independently, and is the only path for the fixed `--debug-append` result.
