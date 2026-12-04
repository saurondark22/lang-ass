# lang-ass Handover

## Product

Standalone desktop AI language assistant for Windows 11, KDE Plasma Wayland, and GNOME Wayland. Select text in another app, press a hotkey, then hear or transform the selection. OS-wide access is the goal, not a guarantee for every app. English is the launch support promise, not an input restriction. Compatible models and voices can support other languages without expanding that promise. `lang-ass` is the internal slug, not a public name.

## Modes and Prompts

- A **Mode** is a developer-maintained capability. Developers can add or remove Modes in source without reworking unrelated Modes. No installable plugins, marketplace, or user-added Modes.
- A **Prompt** is a saved, user-configurable instruction bound to one Mode. Text-to-Audio ships with **Normal Read** (read the original text) and **Summary Read** (summarize, then read). Text-to-Text ships with **Proofread** and **Rewrite**.
- A **one-off instruction** applies only to the current input, follows the Mode chosen by the hotkey, and does not create a saved Prompt or conversation. For example, select a recipe, open Text-to-Text, and send “correct this tea recipe” to get a separate result.
- Settings let users change each Mode's hotkey, add, edit, and delete custom Prompts, edit and reset bundled Prompts, and manage providers and compatible models or voices. Keep settings local. Do not save source text, one-off instructions, or results as history.

## Selection and Results

1. Register one configurable global hotkey per Mode. On trigger, attempt to capture the source selection **before** opening the picker. Opening it first can steal source focus and make capture fail. Try direct selection access first, then automatic copy where supported and safe. Do not treat a stale clipboard entry as the selection. Preserve the prior clipboard and clean up the temporary copy without overwriting anything newer. If safe preservation or cleanup isn't available, or there is known sync exposure, skip automatic copy. Do not claim to erase clipboard history.
2. Open the keyboard-first picker for that Mode. Let the user run a saved Prompt or enter and send a one-off instruction. If capture fails, explain the limitation and accept typed or pasted text. Do not promise access to content the source app doesn't let users select. Manual input or clipboard-only capture does not itself identify a verified replacement target.
3. Close the picker on submit so focus can return to the source. When processing finishes, automatically apply Proofread or Rewrite to the original selection only if the source is still editable and the original control and range can be verified. Matching text alone is not enough. Custom Text-to-Text Prompts show separate results by default; users can enable direct replacement per Prompt. One-off text results stay separate. If focus or selection changed, the source is read-only, or the edit cannot be safely targeted, leave the source untouched and show the result separately.
4. Show separate text results with an explicit **Copy** action. Play audio in the app with play, pause, and stop controls. Audio never edits the source. Distinguish shortcut availability, selection capture, and direct replacement when documenting compatibility; an app can support one without the others.

## Local Processing

- Both Modes must work without installing another app. An explicit in-app model download is fine. After setup, the default path works offline. Favor small, fast CPU defaults; no GPU requirement.
- A **Provider** supplies local text generation or speech synthesis. It manages its own CPU or GPU execution and may expose a library, CLI, or API. A provider that needs a separate install, such as Ollama, is optional. Offer compatible model choices rather than tying a Mode to one provider or model.
- Load a provider and model only when an enabled provider is selected for a request. No startup preload or inference memory use by inactive modules. `lang-ass` does not manage memory used by an external service the user started independently.
- No remote processing at launch. A local endpoint must not forward inference to the cloud. Keep provider behavior separate from Modes so a future remote provider can be added without rewriting them. Selected text may leave the device for remote processing only after explicit user opt-in.

## Deferred to the Dedicated Project

- Define concrete desktop versions and app coverage for shortcuts, capture, and replacement. Choose supported OS integration, permission, and clipboard handling approaches. Apply the safe fallback whenever a capability is unavailable; no per-desktop replacement target was committed.
- Choose launch providers, runtimes, models, voices, and packaging. CPU and GPU are provider capabilities, not separate launch commitments. Choose how settings and saved Prompts are stored; no format is prescribed.
- Public name, expanded language support, and any future remote provider or consent flow remain outside launch scope.

## Evidence and References

- [Windows UI Automation Text and TextRange](https://learn.microsoft.com/en-us/windows/win32/winauto/uiauto-about-text-and-textrange-patterns) and [Linux AT-SPI EditableText](https://docs.gtk.org/atspi2/iface.EditableText.html) illustrate why access to a selection does not imply a safe edit at that range.
- [Wayland clipboard protocol](https://wayland.freedesktop.org/docs/html/apa.html#protocol-spec-wl_data_device), [Global Shortcuts portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.GlobalShortcuts.html), and [Clipboard portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.Clipboard.html) document focus and session constraints. Desktop backend support varies.
- [Windows clipboard formats](https://learn.microsoft.com/en-us/windows/win32/dataxchg/clipboard-formats#cloud-clipboard-and-clipboard-history-formats) documents clipboard history and device sync. Restoring the active clipboard does not recall copies already saved elsewhere.
- [llama.cpp](https://github.com/ggml-org/llama.cpp) and [sherpa-onnx Kokoro](https://k2-fsa.github.io/sherpa/onnx/tts/pretrained_models/kokoro.html) are local inference candidates, not launch selections. Platform and model references are feasibility evidence, not proof of app coverage, output quality, or performance.

## Next Steps and Dependencies

One launch scope, with no upstream build dependency. The user starts work in the dedicated project. Start with the shared picker and manual-input flow through both Modes and their local results. Define what platform integrations return for capture and replacement separately; Windows and Wayland work can then proceed in parallel. Direct replacement depends on verified source identity, range, and editability, not just successful capture. Publish compatibility by capability rather than treating unsupported replacement as unsupported capture.
