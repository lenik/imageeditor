# Image Editor

**wxWidgets layered raster editor** — layers, raster masks, native `.ied` projects, filters and adjustments, and selection tools. Built with **Meson** and **C++17**, aimed at a PRD-style, Photoshop-like workflow on Linux, Windows, and macOS.

## Build

Dependencies: wxWidgets ≥ 3.0 (modules: core, base, adv, aui).

```bash
meson setup build-meson
meson compile -C build-meson
./build-meson/imageeditor
```

## GitHub “About” (short description)

Use this line as the repository **Description** on GitHub, or pass it to `gh repo create --description`:

> wxWidgets layered raster editor: layers, masks, .ied projects, filters, selection tools — Meson, C++17, PRD-style workflow.

Suggested **topics**: `wxwidgets`, `meson`, `cpp`, `image-editor`, `raster-graphics`.

## Create the GitHub repo from the CLI

With [`gh`](https://cli.github.com/) installed and authenticated:

```bash
./scripts/gh-repo-init.sh
```

Or manually (replace `OWNER/imageeditor` if you use an org or different name):

```bash
gh repo create OWNER/imageeditor --public --source=. --remote=origin \
  --description "wxWidgets layered raster editor: layers, masks, .ied projects, filters, selection tools — Meson, C++17, PRD-style workflow." \
  --push
gh repo edit OWNER/imageeditor --add-topic wxwidgets --add-topic meson --add-topic cpp --add-topic image-editor
```
