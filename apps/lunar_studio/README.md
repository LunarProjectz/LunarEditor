# LunarEditor Studio workspace

Configure with Qt 6.12 Widgets on the CMake prefix path. CMake enables Studio by default when it finds Qt Widgets. Use `-DLUNAR_BUILD_STUDIO=OFF` for CLI-only builds or `-DLUNAR_BUILD_STUDIO=ON` to require Qt.

```sh
cmake --preset macos-arm64-debug -DCMAKE_PREFIX_PATH=/opt/homebrew/opt/qtbase
cmake --build --preset macos-arm64-debug -j 6
ctest --preset macos-arm64-debug --output-on-failure

out/build/macos-arm64-debug/apps/lunar_studio/lunar_studio
QT_QPA_PLATFORM=offscreen out/build/macos-arm64-debug/apps/lunar_studio/lunar_studio \
  --screenshot-dir docs/screenshots/m5.1
```

Use `--screenshot path/to/file.png` to set the filename. Both capture options produce a 1600 × 1000 PNG and create missing parent directories. The screenshot smoke test uses Qt's offscreen platform plugin. To capture through Cocoa on macOS from a signed-in desktop, run the same screenshot command with `QT_QPA_PLATFORM=cocoa`.

Drag panel titles to rearrange or float them. The Window menu reopens closed panels and resets the workspace. The preview controls change the demo image's zoom, sampling resolution, channel, and transparency grid. Find Effects focuses the filter for the demo catalog.

## Shortcut map

Editing shortcuts identify their command in the status bar. The demo timeline and effect parameters are read-only.

| Key | Command |
| --- | --- |
| P | Position |
| S | Scale |
| R | Rotation |
| T | Opacity |
| A | Anchor Point |
| U | Keyframes |
| U U | Modified Properties (press twice within 450 ms) |
| M | Masks |
| E | Effects |
| F9 | Easy Ease |
| Space | Play / Pause |
| B / N | Set Work Area Start / End |
| Cmd/Ctrl+Shift+D | Split Layer |
| Cmd/Ctrl+Shift+C | Precompose |
| Cmd+Q (macOS) | Quit LunarEditor |

On macOS, Qt maps its Ctrl shortcut modifier to Command. On Windows, the modifier is Control. The generated preview is drawn with QPainter.
