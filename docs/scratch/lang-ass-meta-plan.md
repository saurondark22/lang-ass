# Shared context across sessions

## Scope and general idea

`lang-ass` is the internal name for a standalone desktop language assistant. The intended workflow is to select text in another app, trigger a Mode with its hotkey, and choose a Prompt. Text-to-Text transforms the selection; Text-to-Audio reads or summarizes it. Start on the current KDE Plasma Wayland system. Keep Windows 11 in mind, but defer Windows and GNOME Wayland integration. Broad desktop coverage is a goal, not a guarantee for every app. English is the launch support promise, not an input restriction.

## Confirmed decisions

- A Mode is a developer-maintained capability, not a user-installable plugin. A Prompt is a saved instruction for one Mode. Text-to-Text bundles Proofread and Rewrite; Text-to-Audio bundles Normal Read and Summary Read. A one-off instruction belongs to the chosen Mode for that request only and creates neither a saved Prompt nor a conversation. Settings stay local and cover Mode hotkeys, Prompt customization, and compatible providers, models, and voices. Do not retain inputs, one-off instructions, or results as history.
- Give each Mode one configurable global hotkey and a keyboard-first picker. Attempt capture before the picker opens. If capture isn't safe or available, explain why and allow typed or pasted input. Never mistake stale clipboard content for the selection. Preserve the prior clipboard without overwriting anything newer, and skip automatic copy if safe handling is unavailable or sync exposure is known. Don't claim to erase clipboard history.
- In normal use, automatically replace only the verified original editable selection. Matching text, clipboard-only capture, or manual input isn't proof of a replacement target. Proofread and Rewrite default to replacement when safe; custom Text-to-Text Prompts can opt in. One-off results stay separate. If replacement isn't safe, leave the source untouched and show the result with a Copy action. Audio never edits the source and has play, pause, and stop controls.
- Both Modes must work offline after setup without requiring another app or a GPU. An explicit in-app model download is fine. Favor small, fast CPU defaults. A Provider supplies local text generation or speech synthesis; compatible model and voice choices aren't tied to a single provider. Load only the enabled provider and model selected for a request, with no startup inference preload. Separately installed providers are optional. No remote inference at launch, including via a local endpoint that forwards to the cloud. Any future remote processing requires explicit opt-in.

## Deferred open decisions

- Desktop and app coverage for shortcuts, capture, and replacement; KDE support and permission requirements; safe clipboard behavior on the current desktop. Assess these capabilities separately. Windows and GNOME integration are later work.
- Local providers, models, voices, runtimes, packaging, and settings storage. Public name, expanded language support, and any remote-provider or consent flow remain outside launch scope.

## Sources and references

- [Project handover](../handoff/handover.md) is the baseline for product behavior. This brief records the narrower KDE-first scope and controlled-workflow exception. No existing application code, related scratch plan, or ADR was found.
- [Global Shortcuts portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.GlobalShortcuts.html), [Clipboard portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.Clipboard.html), and [AT-SPI EditableText](https://docs.gtk.org/atspi2/iface.EditableText.html) are feasibility references, not integration selections or evidence of app coverage.
- [llama.cpp](https://github.com/ggml-org/llama.cpp) and [sherpa-onnx Kokoro](https://k2-fsa.github.io/sherpa/onnx/tts/pretrained_models/kokoro.html) are local-processing candidates, not selections or performance claims.

# Session-specific context

## Session 1

Plan the KDE Plasma Wayland text workflow: select text, trigger the hotkey, choose a Prompt, and receive the result in the editor without manual copy or paste on the supported path. Capture before the picker opens; on submission, close the picker before processing so focus can return to the editor. Use fixed output in place of real processing. Providers, models, and speech synthesis are out of scope.

The first milestone requires automatic capture and paste in a controlled editor. Focused-window paste is acceptable only in that controlled workflow, not as a normal-use fallback. Aim to reach apps where the desktop allows ordinary copy and paste, including chat drafts and browser editors such as Google Docs. Those examples are compatibility targets, not milestone blockers or guarantees.

## Session 2

Plan real processing through the established workflow. The first milestone covers all four bundled Prompts: Proofread and Rewrite transform text; Normal Read speaks the original text; Summary Read summarizes it before speaking. Both audio Prompts play their results in the app.

Use one working default for text generation and one for speech. All four Prompts must work offline after setup without requiring a separately installed app or a GPU. Carry forward the privacy and result-handling commitments above. User-facing provider, model, and voice selection remains a launch requirement, not a blocker for this milestone. Specific providers, models, voices, runtimes, and packaging remain open.

# Session dependencies

Both areas are scoped in this meta-plan. The user starts both sessions. Plan and implement each area in order rather than completing both detailed plans upfront. Session 1 comes first and has no upstream project dependency. Session 2 implementation depends on Session 1 establishing the input, Prompt selection, and result flow. Provider, model, and voice research can overlap with Session 1. Deferred desktop work isn't a prerequisite for either session.
