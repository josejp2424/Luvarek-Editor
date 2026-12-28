# Changelog

## 0.1.3

- Re-enable native Neovim syntax/filetype detection with theme-aware default syntax highlighting and a language selector.
- Port Find, Find All, single replacement, whole-word matching, regular expressions, and Replace All across a document, selection or open documents.
- Add native Save As, reliable Save All via the live buffer state, and the Essora-style extended context menu.
- Synchronize native horizontal and vertical scrollbars with Neovim; refine the tab strip, footer and contextual action styling.
- Inherit the normal user's Luvarek palette when running elevated through the ROX literal palette protocol and validated configuration fallbacks.
- Preserve native Qt styling and root's separate editor configuration; avoid importing another user's Neovim initialization.
- Update all translation catalogs and add a Neovim core regression test.

## 0.1.2

- Reworked the editor interface using Essora Editor as the design reference.
- Added a dedicated welcome page, including New document/Open file actions and the application icon.
- Suppressed Neovim's internal welcome message.
- Redesigned the toolbar, tabs and status bar using the current Qt palette; no forced dark mode.
- Restored quick search, go to line, word wrap, line number toggles and a compact More menu.
- Updated translations for the new interface.
- Fix: preserve the selected custom Qt6 runtime library paths when installing the executable.
- Verify the staged Debian executable resolves Qt libraries from the selected Qt installation without LD_LIBRARY_PATH.
- Clear cached Qt package locations when rebuilding with another Qt SDK.
- Preserve support for system Qt6 when no custom prefix is selected.

## 0.1.1

- Added the original Luvarek Editor icon (SVG and nine transparent PNG sizes).
- Integrated the icon into the application, About dialog and desktop launcher.
- Refined the native toolbar with grouped actions, compact controls and palette-aware fallback icons.
- Reorganized the status bar into position/selection and document metadata.
- Set an initial 800 × 600 window with restored geometry on subsequent launches.
- Added automatic locale selection and eleven translation catalogs, with English as fallback.
- Preserved the Neovim editing engine and native Qt theme integration.

## 0.1.0

- First Qt6 version, ported from essora-editor 0.0.22.
- Fix: changing tabs with text selected no longer leaves the editor in Normal mode.
