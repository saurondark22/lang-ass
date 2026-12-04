# Project memory

## Techniques

### KDE Wayland smoke

1. **Registration.** Run on the live KDE Wayland session bus, not under `dbus-run-session`. If tray access works but the hotkey does not, check the user-local desktop entry under `${XDG_DATA_HOME:-$HOME/.local/share}/applications`. It must match the app ID and have a resolvable `Exec`. The checked-in `Exec=lang-ass` assumes the binary is on `PATH`; a repo-local launch needed an absolute binary path in the local entry. Check portal journal or scoped D-Bus traffic for Host Registry `Register`, then `CreateSession` and `BindShortcuts`, before changing the chord. A conflict-free chord is not a registered binding. Check with the user before changing their desktop entry or binding.
2. **Capture.** Observe shortcut delivery, copy injection, and a fresh text offer separately. First-use Remote Desktop approval is for keyboard and clipboard automation, not GlobalShortcuts. After granting it, refocus and reselect in the test editor before retrying. `LANG_ASS_TRACE_CAPTURE=1` logs stages and booleans; a temporary `wl-paste --type text --watch` probe can report offer events without printing text. A successful injection call is not proof the editor handled Ctrl+C. Check that an empty selection cannot reuse old clipboard text and that copying identical text again can succeed on a new offer. An offer is not proof the intended field supplied it.
3. **Picker and paste.** Start with disposable text in a regular editor such as Kate; test VS Code chat separately. Verify the picker accepts keyboard input without a click, then verify the exact text and destination after submit. Press Escape if the picker shows unexpected text: the [debug workflow](docs/adr/0001-kde-wayland-debug-text-workflow.md) pastes into the focused field. KWin can show the active window, not which editor control has focus. In VS Code, compare physical Ctrl+C and the global shortcut on the same selection with **Developer: Toggle Keyboard Shortcuts Troubleshooting** before changing timers. Immediate capture on `Activated` regressed the Kate/Discord checks; the current code uses shortcut release plus a short delay. A copied path or line is a clue, not proof of which command ran.

### Build and isolated tests

- **Preflight.** This is C++20/Qt 6, not Unity. There is no `playtest-recipes.md`, Unity Editor, or Edit/Play Mode suite. Check `command -v cmake` and `pkg-config --modversion Qt6Widgets Qt6DBus Qt6Network` before chaining configure, build, and tests. Check `Qt6Test` separately when using a test harness. With CMake, run `cmake -S . -B build`, then `cmake --build build --target lang-ass lang-ass-fixture` if both targets are needed.
- **Compiler only.** Use `c++ -std=c++20 -fPIC -Wall -Wextra -Wpedantic -fsyntax-only $(pkg-config --cflags Qt6Widgets Qt6DBus Qt6Network) main.cpp shortcut.cpp fixture/editor.cpp`. Check generated Qt code separately: `set -o pipefail; /usr/lib/qt6/moc shortcut.h | c++ -std=c++20 -fPIC -fsyntax-only $(pkg-config --cflags Qt6Widgets Qt6DBus) -I. -x c++ -`. These checks do not link or launch either target.
- **Direct link fallback.** When CMake is missing, run this from the repo root with an existing `build/` directory. Regenerate `moc_shortcut.cpp` when `shortcut.h` changes. Keep `-fPIC`; the harness hit a Qt protected-symbol relocation error without it. A direct link does not validate CMake configuration.

  ```bash
  /usr/lib/qt6/moc shortcut.h -o build/moc_shortcut.cpp &&
    g++ -std=c++20 -g -fPIC -I. main.cpp shortcut.cpp build/moc_shortcut.cpp \
      -o build/lang-ass $(pkg-config --cflags --libs Qt6Widgets Qt6DBus Qt6Network)
  g++ -std=c++20 -g -fPIC fixture/editor.cpp -o build/lang-ass-fixture \
    $(pkg-config --cflags --libs Qt6Widgets Qt6Network)
  ```

- **Qt harness.** Run a focused Qt Test binary with `dbus-run-session -- env QT_QPA_PLATFORM=offscreen ./verify -nocrashhandler` for mocked portals and widget logic. Regenerate `moc` for changed test sources too. Check delayed `ListShortcuts` versus `ShortcutsChanged`, D-Bus marshalling, and fixture shutdown with an active socket. Use the Wayland platform in a live compositor for fixture focus/undo checks. An isolated bus still does not exercise live tray or desktop-owned hotkeys. The temporary harness was removed; there is no checked-in test target, CI job, or active pre-commit check. A durable Qt regression target and CI are follow-up work.
- **Discovery.** Inspect live portal and KGlobalAccel interfaces with `busctl --user introspect` before assuming a signal from upstream source exists on this host. An exposed interface or version does not prove activation-token delivery. Use a source tree at the installed version instead of guessing raw GitHub paths. When comparing a locally working app, inspect its actual checkout/process first; the local Writing Tools listener differed from the upstream PR used for comparison.

## Mapping

- [main.cpp](main.cpp): tray, Settings, Prompt picker, request state, and capture/paste sequencing.
- [shortcut.cpp](shortcut.cpp) / [shortcut.h](shortcut.h): dedicated session-bus connection, portal registration and shortcut binding, activation, keyboard and clipboard automation, and opt-in local helpers. `LANG_ASS_LOCAL_TOOLS=1` uses an existing `ydotool` setup and `wl-clipboard`; see the [debug ADR](docs/adr/0001-kde-wayland-debug-text-workflow.md) for scope and safety limits.
- [io.github.lang_ass.LangAss.desktop](io.github.lang_ass.LangAss.desktop): matching desktop identity for Host Registry.
- [fixture/editor.cpp](fixture/editor.cpp) / [fixture_protocol.h](fixture_protocol.h): agent-only editor and bounded local-socket protocol. `lang-ass-fixture` is excluded from the default build. It prints its socket path; pass that to the assistant with `--fixture-socket PATH` for a controlled replacement test. Leave it off for regular-editor smoke tests.
- [Session 2 handoff and open verification](docs/scratch/kde-wayland-text-workflow-implementation-plan.md), [product handover](docs/handoff/handover.md), and [glossary](project-glossary.md).

## Retro baseline

2026-12-04: implementation (`ses_dbfcc5f6affeSih15SL6mMUdNU`) and verification (`ses_dbfa4c7e3ffe9NBIJS16u6lnCy`), through `bd8ed80`.
