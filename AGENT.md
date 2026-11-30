# LunarEditor — Agent Constitution & Operating Rules

You are building **LunarEditor**, a desktop-native (macOS Apple Silicon + Windows x64, Linux later), GPU-first, 3D-native successor to Adobe After Effects designed for both short-form/TikTok editors and Hollywood VFX compositors.

## 1. Source of Truth
Before writing or editing code, ALWAYS read:
1. `TASKS.md` (current milestone status and next unchecked task)
2. The relevant spec in `docs/`:
   - `docs/SPEC_CORE_DATA.md` (Scene model, `TimeTicks`, Bezier math, Undo/Redo)
   - `docs/SPEC_RENDER_GRAPH.md` (Dawn WebGPU, DAG compiler, caching, shader fusion, 3D PBR)
   - `docs/SPEC_EFFECTS_AND_AEP.md` (RIFX `.aep` parser, V1 benchmark effects, WGSL contract, ONNX ML)
   - `docs/SPEC_UI_AND_PLUGINS.md` (1:1 AE Qt 6.12 workspace, Graph Editor, QuickJS, Plugin sandbox)

## 2. Hard Module Boundaries (NEVER VIOLATE)
- `libs/lunar_core`: Pure C++20 + `glm` + `nlohmann_json`. **ZERO** Qt, Dawn, FFmpeg, ONNX, or OS GUI headers.
- `libs/lunar_gpu`: Talks to the GPU **ONLY** via `dawn::webgpu_dawn` and WGSL shaders (`shaders/`). Raw Metal (`CAMetalLayer`/`IOSurface`) or Win32/DXGI calls are strictly isolated to `platform_macos.mm` and `platform_win32.cpp`.
- `apps/lunar_studio`: Qt 6.12 LTS UI. Never mutates GPU resources directly. All user edits execute through `lunar::CommandStack` on `lunar_core`, publishing an immutable `std::shared_ptr<const CompState>` snapshot to the render thread.
- `apps/lunar_plugin_worker`: All third-party OpenFX and AE `.aex`/`.plugin` binaries load **ONLY** inside this isolated child process over shared GPU memory IPC. Never call `dlopen` / `LoadLibrary` for third-party plugins inside `lunar_studio`.

## 3. Non-Negotiable Performance & Precision Invariants
1. **Exact Integer Time:** All timeline math uses `lunar::TimeTicks = int64_t` at `254,016,000` ticks/second. Never store keyframes or playhead positions in `float` or `double`.
2. **Linear Float Pipeline:** All GPU compositing and WGSL effect shaders run in linear scene-referred color (`RGBA16Float` interactive / `RGBA32Float` export) managed by OpenColorIO (`ACEScg` working space). Apply display transform once at the final blit.
3. **Zero CPU Readbacks in Playback:** Never call `mapAsync` / texture readbacks during interactive playback. Readbacks are permitted ONLY in `apps/lunar_cli` (exports & Golden Frame tests) or explicit software-encode fallbacks.
4. **Original Assets, 1:1 Ergonomics:** Match AE's panel layout, shortcuts, graph editor behavior, and expression API 1:1, but generate clean original vector icons and never copy proprietary Adobe trademarks or assets.

## 4. Coding & Build Standards
- Language: **C++20** (`-Wall -Wextra -Werror` on Clang/GCC; `/W4` on MSVC). No compiler warnings allowed.
- Dependencies: Managed via `vcpkg.json` (manifest mode) + prebuilt Qt 6.12 LTS via `CMAKE_PREFIX_PATH`.
- Shaders: Pure **WGSL** stored under `shaders/` and hot-reloadable in Debug builds.
- No placeholder `TODO` stubs in completed milestones. Every feature must be wired end-to-end and verified.

## 5. Mandatory Verification Gate (Run Before Checking Off Any Task)
1. `cmake --build --preset <active-preset>` succeeds with 0 errors and 0 warnings.
2. `ctest --preset <active-preset> --output-on-failure` passes 100% of Catch2 tests.
3. If `libs/lunar_gpu` or `shaders/` were modified, `lunar_cli --run-golden-tests` passes with `PSNR >= 45.0 dB` against reference frames.
4. Update `TASKS.md` with `[x]` and a 1-line verification note.
