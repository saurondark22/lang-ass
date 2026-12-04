# KDE Wayland text workflow: remaining work

## Session 2 handoff

Reuse the tray, request flow, and Proofread and Rewrite picker for offline processing. Replace fixed output with the selected provider and model; load them on demand. Keep the disposable editor agent-only. See the [meta-plan](lang-ass-meta-plan.md) for provider and audio scope and the [debug workflow decision](../adr/0001-kde-wayland-debug-text-workflow.md) for desktop constraints.

## Open work

- Before normal use, verify the original editable target or present a copyable result. Preserve the clipboard without overwriting newer content and account for clipboard history and sync.
- Check app coverage separately for shortcut delivery, selection capture, picker focus, and paste. Verify empty capture, repeated identical copies, permission denial, and portal restart. Measure tray and active PSS against the 100 MB target.
- Validate CMake configuration when CMake is available. Direct GCC/Qt builds passed. Focused Qt checks covered the fixture and shortcut client before stock-editor support. Live KDE testing confirmed the fixed append workflow with the local helper path; it did not establish broad compatibility.
