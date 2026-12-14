# BoGoTiengViet (`bộ-gõ-tiếng-việt`)

A fast, native macOS Vietnamese **Telex** keyboard input system designed to eliminate every known bug in Apple's built-in macOS Vietnamese input source while adding a dedicated **Smart `W`** feature for effortlessly typing literal `w` alongside Vietnamese (`ă`, `ơ`, `ư`, `ươ`).

Includes **two macOS input architectures** sharing one zero-allocation C11 engine (`CVietTelexCore`):
1. **`BoGoTiengViet.app` (Recommended)**: Menu bar app (`CGEventTap`) — works everywhere while keeping macOS's `ABC` keyboard layout.
2. **`BoGoTiengVietIM.app`**: Native `InputMethodKit` system Input Source (`~/Library/Input Methods/`) using direct in-place replacement with zero persistent marked-text underline.

---

## Fixes Over Apple's Built-In macOS Vietnamese Telex

| Known macOS Default Vietnamese Issue | How `BoGoTiengViet` Fixes It |
|---|---|
| **Annoying underline (`markedText`) & double-Enter bug** in Slack, Discord, Messages, Chat UIs, and forms | **Zero underline** in `CGEventTap` mode and direct in-place replacement (`insertText(replacementRange:)`) in `InputMethodKit` mode. Pressing `Enter` always sends immediately and never alters text already on screen. |
| **Browser address bar & Spotlight autocomplete corruption** (Chrome, Safari, Arc, Brave, Edge, Firefox, Spotlight, Raycast, Excel) | Queries Accessibility `AXUIElement` (`AXTextField` / `AXComboBox` / `AXSearchField`) to detect active inline autocomplete selections and safely clears only the highlighted completion before applying minimal backspaces. |
| **Dropped, duplicated, or out-of-order characters in Terminals / TUIs** (`Terminal.app`, `iTerm2`, `Warp`, `Ghostty`, `Kitty`, `Alacritty`, `VS Code`, `Claude Code`) | Automatically detects terminal bundle IDs and switches to paced UTF-16 delivery (`terminalPaced`) with safe `Ctrl+*` / `Cmd+*` passthrough. |
| **English & developer words corrupted** (`fix`, `text`, `next`, `export`, `string`, `refresh`, `browser`, `show`, `array[0]`, `pass`, `coffee`) | Full Vietnamese phonotactic syllable validator restores non-Vietnamese words mid-word or at word boundaries, keeps `[` and `]` as literal brackets by default, and supports `Esc` undo + double-key escapes (`ss`, `ff`, `rr`, `xx`, `jj`, `aa`, `ee`, `oo`, `dd`, `ww`). |
| **Tone misplacement & `gi`/`qu` bugs** (`già` vs `gì`/`gìn`/`giếng`, `quà`/`quý`, free-order `tieengs`/`tieesng`/`tosan`/`dduowcj`) | Full `gi`/`qu` cluster parsing, dynamic tone relocation as you type or backspace (`già` + `⌫` → `gì`), and toggleable **Modern (`hoà, thuý`)** vs **Traditional (`hòa, thúy`)** orthography. |
| **Buffer desync on mouse clicks, arrow keys, or password fields** | Resets word buffer on mouse clicks, arrow/navigation keys, app switches, and automatically bypasses password fields via `IsSecureEventInputEnabled()`. |

---

## Typing `w` in Vietnamese (`Smart W` Feature)

Choose between three `W` modes in the menu bar (`VI·W`), Settings window, or Input Source menu:

### 1. Smart `W` Mode (Default — `VT_W_MODE_SMART`)
- **Literal `w` works naturally** for standalone, word-initial, post-consonant (without `a`/`o`/`u`), and post-`e`/`i`/`y` typing:
  - `w` → `w`, `W` → `W`, `www` → `www`, `www.apple.com` → `www.apple.com`
  - `web` → `web`, `wifi` → `wifi`, `window` → `window`, `wasd` → `wasd`
  - `new` → `new`, `view` → `view`, `review` → `review`, `swift` → `swift`, `two` → `two`
- **Vietnamese vowel modifiers with `w` work seamlessly**:
  - `aw` → `ă` (`ăn`, `trăng`)
  - `ow` → `ơ` (`mơ`, `thời`)
  - `uw` → `ư` (`tư`, `như`)
  - `uow` / `uwow` / `uwo` + coda → `ươ` (`được`, `trường`, `ước`, `mười`, `rượu`)
  - Special Vietnamese forms: `quow` → `quơ`, `thuowr` → `thuở`, `huow` → `huơ`
- **Universal `ww` escape** after a modifier undoes the horn/breve and locks literal `w`:
  - `aww` → `aw`, `oww` → `ow`, `uww` → `uw`, `uoww` → `uow`, `uwoww` → `uow`, `noww` → `now`
- **`Option+W` (`⌥W` / `⌥⇧W`)** inserts a locked literal `w` / `W` anywhere (e.g. `a` + `⌥W` → `aw`), overriding macOS's default `∑` symbol.
- **English `w`-word auto-restoration** automatically restores:
  - Non-VN clusters: `show`, `flow`, `know`, `browser`, `draw`, `sweet`
  - Mid-word phonotactic violations: `power`, `tower`, `flower`, `download`, `await`, `away`, `aware`, `awesome`, `awkward`
  - Word-end open-`ă` violations: `raw `, `law `, `saw `, `paw `
  - English bigram context (`"right now "`, `"scroll down "`, `"go down "`, `"see how "`, `"in town "`) while preserving Vietnamese (`"cái nơ "`, `"ước mơ "`, `"quả bơ "`, `"hơ lửa "`, `"cô đơn "`).

### 2. Classic Telex `W` (`VT_W_MODE_CLASSIC`)
- Standalone/initial `w` → `ư` (`ws` → `ứ`, `wf` → `ừ`, `ww` → `w`), while still auto-restoring English words (`web`, `wifi`, `new`) when Auto-Restore is enabled.

### 3. Prefix-Only `W` (`VT_W_MODE_PREFIX_ONLY`)
- `w` only modifies an immediately preceding `a`, `o`, or `u` (`aw`, `ow`, `uw`, `uow`). Standalone `w` always stays `w`.

---

## Shortcuts

- **Switch VI / EN**: `⌃Space` (configurable to `⌘⇧V` or `⌥⌥` Double-Option in Settings)
- **Insert literal `w` / `W` anywhere**: `⌥W` / `⌥⇧W`
- **Undo current word to raw ASCII**: `Esc`

---

## Architecture

```
Sources/
├── CVietTelexCore/      # Zero-allocation C11 Telex engine, NFC Unicode tables, VN phonology
├── BoGoShared/          # Swift wrapper, UserDefaults/DistributedNotification sync, AX & app detector
├── BoGoMenuBar/         # BoGoTiengViet.app (CGEventTap + StatusBar + SwiftUI Settings & Playground)
└── BoGoInputMethod/     # BoGoTiengVietIM.app (InputMethodKit IMKInputController)
```

---

## Build, Test & Install

### Run C11 Core Tests & CLI Simulator (Linux or macOS)

```bash
make test
./build/bogo_cli --smart-w "xin chaof Vieejt Nam, vaof web www.apple.com xem view mowis"
./build/bogo_cli --classic-w "w ws wf ww web wifi"
```

### Build & Install on macOS (macOS 13+)

```bash
# Build & package dist/BoGoTiengViet.app and dist/BoGoTiengVietIM.app
./scripts/build-macos.sh

# Or build and install both apps directly on your Mac
./scripts/install-macos.sh
```

After installing:
1. Keep your macOS system keyboard on **ABC** (remove Apple's built-in Vietnamese Telex/VNI if using `BoGoTiengViet.app`).
2. Grant Accessibility access in **System Settings → Privacy & Security → Accessibility → BoGoTiengViet**.
3. *(Optional)* To use the InputMethodKit source (`BoGoTiengVietIM.app`), log out and log back in, then add **Vietnamese → BoGoTiengViet (Telex)** in **System Settings → Keyboard → Input Sources**.
