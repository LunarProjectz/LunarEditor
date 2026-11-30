# LunarEditor — 1:1 AE UI, Expressions & Plugin Sandbox (`apps/lunar_studio`, `libs/lunar_expr`, `libs/lunar_plugin_host`)

## 1. Desktop UI Architecture (Qt 6.12 LTS)
- **Docking Workspace (`workspace/`):** Full multi-monitor dockable panel system defaulting to the exact AE layout:
  - Top-Left: **Project** & **Effect Controls** (tabbed)
  - Top-Center: **Composition Viewer** (hardware Dawn swapchain surface embedded via `CAMetalLayer` on macOS / `HWND` on Windows; includes Resolution dropdown, Zoom %, Channel toggles R/G/B/A, Active Camera/3D View selector, Grid/Guide overlays)
  - Right Dock: **Effects & Presets**, **3D Scene / Modifiers**, **Audio / Preview**, **Character / Align**
  - Bottom Full-Width: **Timeline** & **Graph Editor** toggle
- **High-FPS Custom Widgets (`widgets/`):**
  - **Timeline Widget:** Custom GPU/QPainter-accelerated 120fps track list with AE switches (Shy, Collapse Transformations, Quality, FX, Frame Blend, Motion Blur, Adjustment, 3D Cube, Parent/Link pickwhip, Track Matte picker, Blend Mode).
  - **Graph Editor Widget:** 1:1 toggle between **Value Graph** and **Speed Graph**, live bezier handle dragging, peak velocity readouts, and built-in **Flow-style Curve Presets** panel (`F9` Easy Ease, custom saved cubic presets).
  - **Built-in FX Console:** `Ctrl+Space` (configurable) instant fuzzy search launcher to apply native shaders, presets, 3D modifiers, or installed plugins in <100ms.
- **Keyboard Shortcuts:** Match AE defaults 1:1 (`P` Position, `S` Scale, `R` Rotation, `T` Opacity, `A` Anchor, `U` Keyframes, `UU` Modified, `M` Masks, `E` Effects, `F9` Easy Ease, `Space` Play/Pause, `B`/`N` Work Area, `Ctrl/Cmd+Shift+D` Split Layer, `Ctrl/Cmd+Shift+C` Precompose), plus toggleable Blender `G/R/S` gizmo mode when a 3D layer is selected.

## 2. Expression Engine (`libs/lunar_expr`)
- Embed **QuickJS-NG** in a strict per-comp sandbox (no filesystem/network access, execution timeout guard of 10ms per expression evaluation).
- Expose 1:1 AE JavaScript globals & objects:
  - Globals: `time`, `value`, `index`, `thisComp`, `thisLayer`, `thisProperty`, `width`, `height`, `inPoint`, `outPoint`
  - Math/Interpolation: `linear()`, `ease()`, `easeIn()`, `easeOut()`, `clamp()`, `degreesToRadians()`, `radiansToDegrees()`, `length()`, `normalize()`, `dot()`, `cross()`, `lookAt()`
  - Procedural: `wiggle(freq, amp, octaves, amp_mult, t)`, `posterizeTime(fps)`, `seedRandom(seed, timeless)`, `random()`, `gaussRandom()`, `noise()`
  - Property methods: `valueAtTime(t)`, `velocityAtTime(t)`, `speedAtTime(t)`, `loopOut(type, numKeyframes)`, `loopIn(type, numKeyframes)`, `nearestKey(t)`, `key(index)`, `numKeys`
  - Vector operator support: Pre-process or provide vector math helpers so standard AE expressions (`value + [10, 0]`, `a * 2`) execute cleanly.

## 3. Crash-Proof Sandboxed Plugin Host (`libs/lunar_plugin_host` + `apps/lunar_plugin_worker`)
- `lunar_studio` spawns `lunar_plugin_worker` as a child process connected via local IPC (Unix domain sockets on macOS/Linux, Named Pipes on Windows) + shared GPU textures (`IOSurface` on macOS, `DXGI` shared handles on Windows).
- If a third-party plugin segfaults or hangs (>5s timeout), `lunar_studio` restarts the worker cleanly and marks only that effect node with a non-fatal warning badge.
- **Tier 1 (OpenFX 1.4 Host):** Implement standard OFX Image Effect Host suites (`OfxPropertySuiteV1`, `OfxParameterSuiteV1`, `OfxImageEffectSuiteV1`, `OfxMemorySuiteV1`, plus Metal/CUDA/OpenCL GPU render suite extensions). Unlocks native OFX versions of Sapphire, BCC, Twixtor, RSMB, Magic Bullet, and Mocha Pro.
- **Tier 2 (AE `.aex`/`.plugin` Translation Shim):** Implement public Adobe AE C SDK ABI entry points (`EffectMain` / `PF_Cmd_GLOBAL_SETUP`, `PF_Cmd_PARAMS_SETUP`, `PF_Cmd_SMART_PRE_RENDER`, `PF_Cmd_SMART_RENDER`, `PF_Cmd_RENDER`) and core `PF_Suite` / `AEGP` parameter/checkout shims for 2D & SmartFX plugins.
