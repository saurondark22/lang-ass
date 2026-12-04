# KDE Wayland text workflow: remaining work

## Open work

- Before normal use, verify the original editable target or present a copyable result. Preserve the clipboard without overwriting newer content and account for clipboard history and sync.
- Check both shortcuts, selection capture, picker focus, and paste separately on the live KDE session. Verify empty capture, repeated identical copies, permission denial, portal restart, and fixture fallback without focused-window paste. The [clipboard ADR](../adr/0001-kde-wayland-debug-text-workflow.md) defines the controlled workflow.
- Start from the installed KDE menu entry with no launch flags. Both shortcuts should attempt capture before the picker opens; tray actions should remain manual.
