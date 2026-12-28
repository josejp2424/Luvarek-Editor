# Luvarek Editor

[Español](README-ES.md) · [Changelog](CHANGELOG.md)

Luvarek Editor is a lightweight text and code editor written in C++ and Qt6, powered by an embedded Neovim engine.

Developed by Essora Project for Luvarek Desktop, it combines a clean, familiar graphical interface with Neovim's editing capabilities, without requiring a terminal or knowledge of Vim commands for everyday editing.

It is based on Essora Editor 0.0.22 and developed as an independent application.

**Current version:** 0.1.3

## Screenshots

### Native syntax highlighting

![Luvarek Editor displaying a shell script with native Neovim syntax highlighting](screenshots/syntax-highlighting.webp)

Automatic language detection and syntax highlighting, with colors adapted to the active light or dark theme.

### Welcome screen

![Luvarek Editor welcome screen](screenshots/welcome.webp)

### About Luvarek Editor

![Luvarek Editor 0.1.3 About dialog](screenshots/about.webp)

## Features

- Embedded Neovim editing engine with a native Qt6 interface.
- Automatic file type detection and syntax highlighting, with manual language selection.
- Support for shell scripts, C, C++, Python, Lua, Markdown, JSON, YAML, and other languages supported by Neovim.
- Multiple documents in tabs.
- Find, Find All, and individual or global text replacement.
- Case-sensitive search, whole-word matching, and regular expressions.
- Replace matches in the current document, selected text, or all open documents.
- Save, Save As, Save All, and file renaming.
- Context menu with standard editing actions.
- Line numbers, word wrap, line navigation, and synchronized scrollbars.
- File drag and drop, clipboard integration, and unsaved-change protection.
- Automatic light and dark theme integration.
- Original application icon and multilingual interface.

## Desktop integration

Luvarek Editor respects the system Qt palette, fonts, and icons without forcing a specific desktop style or requiring KDE Frameworks.

When launched with elevated privileges, the editor can inherit the original user's appearance through the ROX-Filer2-QT palette protocol or Luvarek's desktop theme configuration, when the user's session can be identified reliably. Root's editor and Neovim settings remain separate.

The editor is built for Linux and can run under X11 or Wayland with the appropriate Qt platform plugin.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| Ctrl+N | New document |
| Ctrl+O | Open file |
| Ctrl+S | Save |
| Ctrl+Shift+S | Save all open documents |
| Ctrl+W | Close document |
| Ctrl+F | Find |
| Ctrl+H / Ctrl+R | Find and replace |
| Ctrl+K | Quick search |
| F3 / Shift+F3 | Next / previous match |
| Ctrl+L / Ctrl+G | Go to line |
| Ctrl+Z / Ctrl+Y | Undo / redo |
| Ctrl+Q | Quit |

## Build and installation

### Requirements

- Linux
- C++20 compiler and CMake
- Qt6 Widgets development files (Essora Qt6 or system Qt6)
- Neovim 0.9 or later
- Debian package tools (for building the DEB)

Clone the repository:

```bash
git clone https://github.com/josejp2424/Luvarek-Editor.git
cd Luvarek-Editor
./build.sh
```

The Debian package is generated in `dist/`. Install the generated package with your preferred package manager.

If `/opt/essora/qt6` is present, the build script automatically selects it. To build against the distribution's Qt6 instead:

```bash
QT_PREFIX= ./build.sh
```

To select another Qt6 installation:

```bash
QT_PREFIX=/path/to/qt6 ./build.sh
```

A build linked against Essora Qt6 requires the compatible Essora Qt6 runtime on the target system. The build script verifies the installed executable's Qt runtime paths when using a custom Qt prefix.

For Wayland, install the appropriate Qt6 Wayland platform plugin.

### Tests

```bash
ctest --test-dir build --output-on-failure
```

The source includes tests for bundled assets, MsgPack communication, Neovim core operations, and an X11 smoke test. The latter requires Xvfb and xdotool.

## Languages

English, Arabic, Catalan, German, Spanish, French, Italian, Portuguese, Hungarian, Japanese, Russian, and Chinese.

The application detects the system locale automatically, with English as the fallback language.

## Project status

Luvarek Editor is under active development. Document history, external file-change monitoring, single-instance support, a Vim mode switch, and the remaining Essora Editor menu functions are planned areas for further development, not features of 0.1.3.

## License

Luvarek Editor is licensed under the [GNU General Public License v3.0 or later](LICENSE).

Based on Essora Editor 0.0.22, with the Luvarek Desktop 0.1.7 appearance protocol. Search behavior and some translations are inherited from Essora Editor; translations derived from Geany retain credit to the Geany contributors under their applicable GPL license.

Neovim is an external dependency and is not bundled with the application.

## Essora Project

- [Luvarek Desktop](https://github.com/josejp2424/luvarek-desktop)
- [ROX-Filer2-QT](https://github.com/josejp2424/Rox-Filer2-QT)

**Freedom to Create. Freedom to Explore.**
