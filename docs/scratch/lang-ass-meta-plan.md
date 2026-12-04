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

- [Project handover](../handoff/handover.md) is the baseline for product behavior. The [clipboard ADR](../adr/0001-kde-wayland-debug-text-workflow.md) and [offline processing ADR](../adr/0002-local-cpu-processing.md) record the implemented KDE-first decisions.
- [Global Shortcuts portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.GlobalShortcuts.html), [Clipboard portal](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.Clipboard.html), and [AT-SPI EditableText](https://docs.gtk.org/atspi2/iface.EditableText.html) are feasibility references, not integration selections or evidence of app coverage.

## Remaining work

- [KDE Wayland shortcut tap](kde-wayland-shortcut-tap-implementation-plan.md): recognize complete, uninterrupted taps before capture.
- KDE Wayland normal-use workflow: preserve the clipboard without overwriting newer content, account for clipboard history and sync, and verify the original editable target or show a copyable result. Track selection capture, picker focus, and replacement as separate capabilities.
- [Offline processing](offline-processing-implementation-plan.md): model setup, runtime verification, and deferred provider work.
