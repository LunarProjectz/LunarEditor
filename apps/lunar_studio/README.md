# LunarEditor Studio workspace

Configure with Qt 6.12 Widgets on the CMake prefix path. CMake enables Studio by default when it finds Qt Widgets. Use `-DLUNAR_BUILD_STUDIO=OFF` for CLI-only builds or `-DLUNAR_BUILD_STUDIO=ON` to require Qt.

```sh
cmake --preset macos-arm64-debug -DCMAKE_PREFIX_PATH=/opt/homebrew/opt/qtbase
cmake --build --preset macos-arm64-debug -j 6
ctest --preset macos-arm64-debug --output-on-failure

out/build/macos-arm64-debug/apps/lunar_studio/lunar_studio
QT_QPA_PLATFORM=offscreen out/build/macos-arm64-debug/apps/lunar_studio/lunar_studio \
  --screenshot-dir out/studio-capture
```

Use `--screenshot path/to/file.png` to set the filename. Both capture options request a 1600 × 1000 logical-pixel window and save its actual backing pixels. CTest checks the PNG at 1× scale with Qt’s offscreen platform plugin and measures pixel variance in the viewer, timeline, and Project dock. To capture through Cocoa on macOS from a signed-in desktop, run the same screenshot command with `QT_QPA_PLATFORM=cocoa`.

Drag panel titles to rearrange or float them. The Window menu reopens closed panels and resets the workspace. Studio saves the layout when a normal session exits. Screenshot mode captures the default layout. The preview controls change the demo image's zoom, sampling resolution, channel, and transparency grid. Find Effects focuses the filter for the bundled effect catalog. Double-click a composition in Project to open it.

## Shortcut map

Click a track to select its layer, a supported switch to toggle it, or the ruler to seek. Property shortcuts reveal matching values for the selected layer. F9 eases the selected layer’s keys at the playhead. Precompose creates a child composition for the selected layer’s source while retaining its compositing settings in the parent. Editing shortcuts yield to text and value inputs.

| Key | Command |
| --- | --- |
| P | Position |
| S | Scale |
| R | Rotation |
| T | Opacity |
| A | Anchor Point |
| U | Keyframes |
| U U | Modified Properties (press twice within the system double-click interval) |
| M | Masks |
| E | Effects |
| F9 | Easy Ease |
| Space | Play / Pause |
| B / N | Set Work Area Start / End |
| Cmd/Ctrl+Shift+D | Split Layer |
| Cmd/Ctrl+Shift+C | Precompose |
| Cmd/Ctrl+Z | Undo |
| Platform redo shortcut | Redo |
| Cmd+Q (macOS) | Quit LunarEditor |

On macOS, Qt maps its Ctrl shortcut modifier to Command. On Windows, the modifier is Control. The Penumbra illustration is drawn with QPainter and follows layer visibility and trims.

`StudioSession` owns the UI-thread project, selection and tick time. Future timeline, graph and viewer components can subscribe to its scene, selection and time signals. Edits enter through `ICommand`, and render consumers can pull the immutable composition snapshot from `ProjectDocument`. Native rendering is M5.2, graph editing is M5.3, and descriptor-generated effect editors and FX Console are M5.4.
