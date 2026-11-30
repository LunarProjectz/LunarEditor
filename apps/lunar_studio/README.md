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

## Timeline and Graph Editor

The Timeline shows 22 px layer rows and paints only the visible range. Drag the ruler to seek, a clip edge to trim, and a column boundary to resize. Click a keyframe diamond to seek to its exact tick. The Blend, Matte, and Parent cells open their selectors. Drag the Parent pickwhip to link layers. The Q switch selects Best or Draft mask rasterization for the layer. Reset Workspace restores the original dock sizes and timeline column widths.

The Graph Editor shares the timeline dock. Choose an animated property, a component, and Value or Speed. Drag a key or handle to edit it and release to commit one undo entry. F9 applies Easy Ease while a graph key has focus. The curve cards apply built-in presets. The four cubic fields accept typed values and horizontal scrubbing, and Save stores a reusable preset in Studio preferences.

Open Studio with `--graph-editor` to start on the graph, or `--default-layout` to ignore the saved dock layout for one run. For native screenshot capture, `--capture-layout` fixes the workspace client size to 1600 × 1000. Reference captures show the [Timeline](../../docs/screenshots/m5.3/timeline.png) and [Graph Editor](../../docs/screenshots/m5.3/graph-editor.png).

On macOS arm64, the Release Penumbra repeat presented 811 frames over 6.507 seconds with zero failed presents (124.63 fps, 1093 × 505 physical viewport, Auto half-resolution preview). A separate run of the same build measured 86.75 fps with zero failed presents. The offscreen Release test rendered the visible rows of a 2,005-layer Timeline in 1.8 ms per paint. The viewport benchmark includes the UI's playhead updates and measures successful swapchain presents. Windows runtime remains unverified.
