# LunarEditor Studio workspace

Configure with Qt 6.12 Widgets on the CMake prefix path. CMake enables Studio by default when it finds Qt Widgets. Use `-DLUNAR_BUILD_STUDIO=OFF` for CLI-only builds or `-DLUNAR_BUILD_STUDIO=ON` to require Qt.

```sh
cmake --preset macos-arm64-debug -DCMAKE_PREFIX_PATH=/opt/homebrew/opt/qtbase
cmake --build --preset macos-arm64-debug -j 6
ctest --preset macos-arm64-debug --output-on-failure

out/build/macos-arm64-debug/apps/lunar_studio/lunar_studio
out/build/macos-arm64-debug/apps/lunar_studio/lunar_studio --viewport-benchmark --duration-ms 2200
QT_QPA_PLATFORM=offscreen out/build/macos-arm64-debug/apps/lunar_studio/lunar_studio \
  --screenshot-dir out/studio-capture
```

Use `--screenshot path/to/file.png` to set the filename. Both capture options request a 1600 × 1000 logical-pixel window and save its actual backing pixels. CTest checks the PNG at 1× scale with Qt’s offscreen platform plugin and measures pixel variance in the viewer, timeline, and Project dock. Use `--viewport-smoke` or `--viewport-benchmark` (with optional `--duration-ms`, minimum 2000 ms) on a live macOS/Windows desktop to present changing frames over the native Dawn swapchain and log real present count, frame timing, and physical viewport dimensions.

Drag panel titles to rearrange or float them. The Window menu reopens closed panels and resets the workspace. Studio saves the layout when a normal session exits. Screenshot mode captures the default layout. The Comp Viewer embeds a native GPU `ViewportWidget` (`CAMetalLayer` on macOS, `HWND` on Windows) driven by a dedicated worker thread and latest-frame mailbox consuming immutable composition and project asset snapshots (with an offscreen QPainter fallback strictly for `QT_QPA_PLATFORM=offscreen` tests). Its toolbar controls zoom presets, cursor-anchored wheel zoom, pan/reset, effective zoom readout, sampling resolution, independent R/G/B/A channel toggles, checkerboard transparency, frame-ms HUD, and DPR/physical viewport metrics. Find Effects focuses the filter for the bundled effect catalog. Double-click a composition in Project to open it.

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

On macOS, Qt maps its Ctrl shortcut modifier to Command. On Windows, the modifier is Control. The bundled Penumbra and Eclipse Rig compositions use real supported solid assets, additive/subtractive bezier and polygon masks, 2D transforms, and native compute effects (`Deep Glow`, `Bevel Alpha`) for direct GPU presentation.

`StudioSession` owns the UI-thread project, selection and tick time. Edits enter through `ICommand`, and render consumers pull immutable composition and project asset snapshots without locking the UI thread. Graph editing is M5.3, and descriptor-generated effect editors and FX Console are M5.4.

Auto preview quality matches the composition render scale to its on-screen backing pixels. Full, Half, and Quarter override it. The native benchmark excludes the first drawable and pipeline warm-up.
