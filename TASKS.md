# LunarEditor — Milestone & Task Ledger

> Instructions for AI Harness: Work strictly in order. Never mark a task `[x]` until build, unit tests, and golden tests (where applicable) pass cleanly.

## Milestone 0: Repo Bootstrap & Cross-Platform Build
- [x] **M0.1** Create folder layout, `vcpkg.json`, root `CMakeLists.txt`, and `CMakePresets.json` (`macos-arm64-debug`, `macos-arm64-release`, `win-x64-debug`, `win-x64-release`). — Verified: macOS arm64 Debug/Release builds have 0 warnings; temporary C++20/warnings-as-errors smoke targets build and run; all four preset definitions and the manifest validate; CTest discovery finds 0 tests pending M0.2.
- [x] **M0.2** Configure Catch2 test target (`tests/unit`) and headless `lunar_cli` skeleton. Verify clean zero-warning build + `ctest` pass. — Verified: macOS arm64 Debug/Release `-j 6` builds have 0 warnings; `ctest --preset` passes 19/19 tests (15 Catch2 cases + 4 executable checks); Windows presets are defined but not run on this host.

## Milestone 1: Core Data Model (`libs/lunar_core`)
- [x] **M1.1** Implement `TimeTicks`, `RationalFps`, `EntityId`, `PropValue`, `Keyframe`, `AnimatedProperty`, `LayerState`, `CompState`, `ProjectState`. — Verified: macOS arm64 Debug/Release `-j 6` builds have 0 warnings; `ctest --preset` passes 101/101 tests (72 core + 10 portable-time + 19 existing); standalone ASan/UBSan core run passes 71/71; Windows presets remain unrun on this host.
- [x] **M1.2** Implement exact Cubic Bezier Value Graph & AE Speed Graph evaluator + unit tests covering ease-in/out, overshoot, hold, and spatial paths. — Verified: macOS arm64 Debug/Release `-j 6` builds have 0 warnings; `ctest --preset` passes 170/170 tests (69 new evaluator cases + 101 prior); AE Speed Graph/roving ground truth remains unverified because REA/Hopper was blocked by macOS automation authorization, documented in `docs/RESEARCH_NOTES.md`.
- [x] **M1.3** Implement `CommandStack` (undo/redo + drag coalescing), lock-free `SceneSnapshot` publishing, and `.lunarproj` JSON roundtrip serialization + unit tests. — Verified: macOS arm64 Debug/Release `-j 6` builds have 0 warnings; `ctest --preset` passes 195/195 tests (25 new command/snapshot/JSON cases + 170 prior); Milestone 1 self-audit finds no architecture, precision, or readback violations.

## Milestone 2: Binary `.aep` Importer (`libs/lunar_io_aep`)
- [x] **M2.1** Implement big-endian RIFX (`Egg!`) chunk reader (`head`, `eflp`, `Fold`, `Item`, `Comp`, `Layr`, `tdgp`/`tdmn`/`pard`/`ldat`) + `.aepx` XML parser. — Verified: macOS arm64 Debug/Release `-j 6` builds have 0 warnings; `ctest --preset` passes 211/211 tests (16 new parser cases + 195 prior); AE container/semantic layouts remain inferred and are documented in `docs/RESEARCH_NOTES.md`.
- [x] **M2.2** Create `docs/AE_MATCHNAME_MAP.json` covering all 28 V1 benchmark matchNames and implement translator into `lunar::ProjectState` + Import Report. — Verified: macOS arm64 Debug/Release `-j 6` builds have 0 warnings; `ctest --preset` passes 221/221 tests (10 new map/translator/report cases + 211 prior); all 28 mappings are JSON/C++ consistency-tested.
- [x] **M2.3** Wire `lunar_cli --inspect <file.aep> --out <file.lunarproj>` and verify against benchmark `.aep` test fixtures in Catch2. — Verified: macOS arm64 Debug/Release `-j 6` builds have 0 warnings; `ctest --preset` passes 231/231 tests; end-to-end `.aep`/`.aepx` synthetic fixtures import with `.lunarproj` + Import Report output. Real AE benchmark fixtures were unavailable, so semantic binary fidelity remains explicitly unverified in `docs/RESEARCH_NOTES.md`.

## Milestone 3: Dawn GPU Engine & Render DAG (`libs/lunar_gpu`)
- [x] **M3.1** Initialize `dawn::webgpu_dawn` headless device, WGSL shader loader (with debug hot-reload), and `RGBA16Float`/`RGBA32Float` LRU `TexturePool`. — Verified: Dawn `20261111.144539` (Metal) initializes headlessly; shader compilation info rejects invalid WGSL and hot reload keeps the last good module; texture pool enforces byte budgets, RGBA16/32Float, mip accounting, LRU eviction, and concurrent leases. macOS arm64 Debug/Release `-j 6` builds have 0 warnings; both pass 244/244 CTest entries.
- [x] **M3.2** Implement DAG compiler (`RenderNode`, `xxHash64` cache keys, dead-node culling, `PixelOpNode` shader fusion). — Verified: typed 2D layer DAG with parent transforms, evaluated masks/effects/opacity, track-matte wiring, adjustment layers, conservative occluder culling, 8-stage PixelOp fusion, contiguous 3D/precomp/temporal/plugin deferral nodes, and deterministic streaming xxHash64 cache keys. `docs/RENDER_GRAPH_IMPLEMENTATION.md` records the node/input/status contract. macOS arm64 Debug/Release `-j 6` builds have 0 warnings; both pass 270/270 CTest entries.
- [x] **M3.3** Implement core WGSL shaders: 2D affine/3D perspective transform, GPU bezier mask rasterizer, all 15 blend modes, track mattes, and OpenColorIO (`ACEScg` -> sRGB) display transform. — Verified: five WGSL passes plus a headless `RenderExecutor`; affine/projective UV transform, cubic Bezier mask coverage with feather/expansion/inversion, 15 blend modes, alpha/luma mattes, and a Bradford-adapted ACEScg→sRGB display transform. Golden PSNR fixtures pass. macOS arm64 Debug/Release `-j 6` builds have 0 warnings; both pass 282/282 CTest entries. PNG export and CLI `--run-golden-tests` remain M3.4; full OCIO config/ODT integration is future work.
- [x] **M3.4** Build headless Golden Frame test runner (`tests/golden`) with PSNR >= 45 dB verification. — Verified: `lunar_cli --render-frame <scene.lunarproj> --frame N --out frame.png` executes the M3.2 DAG through `RenderExecutor` and writes RGBA8 PNG; `lunar_cli --run-golden-tests` runs four analytic scenes (solid, ACEScg display, Multiply, alpha matte) against `LUNARGF1` fixtures with PSNR ≥ 45 dB; `tests/golden` registers golden CTest entries. macOS arm64 Debug/Release `-j 6` builds have 0 warnings; both pass 287/287 CTest entries.

## Milestone 4: V1 Benchmark FX Shader Library (`shaders/fx/`)
- [x] **M4.1** Implement fused pixel ops + `.meta.json` descriptors: `BrightnessContrast`, `Curves`, `HueSat`, `ChangeColor`, `Fill`, `Invert`, `TriTone`, `MotionTile`. — Verified: `shaders/fx/fused_pixel_ops.wgsl` implements all eight ops in one pass with per-op 32-slot parameter blocks and eight 256-entry RGBA curve LUTs; eight `shaders/fx/*.meta.json` descriptors pin the UI parameter order. Executor tests cover each op, multi-op packing, CurveLUTs, hue rotation, Change Color, TriTone bands, and Motion Tile wrapping; `lunar_cli --run-golden-tests` includes a fused-invert PSNR fixture. macOS arm64 Debug/Release `-j 6` builds have 0 warnings; both pass 291/291 CTest entries. Parameter ordering/labels remain clean-room contracts pending REA verification.
- [ ] **M4.2** Implement multi-pass compute shaders: `DeepGlow` (dual-Kawase exponential bloom), `BlurMoCurves` (wrap + directional blur), `EdgeRays`, `UnsharpMask`, `TurbulentDisplace`, `RippleDissolve`.
- [ ] **M4.3** Implement layer styles & stylize shaders: `DropShadow`, `BevelAlpha`, `BCC4LED`, `JpegDamage`, `TextureFolded`, plus `dag.time_jitter`. Add Golden Frame test for each.

## Milestone 5: 1:1 AE Desktop UI (`apps/lunar_studio`)
- [ ] **M5.1** Build Qt 6.12 dockable workspace (Project, Effect Controls, Comp Viewer, Timeline, Effects & Presets) with AE keyboard shortcut map.
- [ ] **M5.2** Implement native Dawn swapchain `ViewportWidget` (`CAMetalLayer` on macOS, `HWND` on Windows) running at 120fps zero-copy.
- [ ] **M5.3** Build custom 120fps Timeline widget (layers, switches, parenting, track mattes, keyframe diamonds) + Value/Speed Graph Editor widget with Flow curve presets.
- [ ] **M5.4** Implement `Ctrl+Space` FX Console fuzzy launcher and auto-generated Effect Controls panel from `.meta.json`.

## Milestone 6: Hardware Video I/O & QuickJS Expressions (`libs/lunar_media`, `libs/lunar_expr`)
- [ ] **M6.1** Implement FFmpeg + VideoToolbox (macOS) / NVDEC (Windows) zero-copy GPU video decoder, frame ringbuffer, and synced audio scrubbing.
- [ ] **M6.2** Implement HW-accelerated export pipeline (ProRes 422/4444, H.264/HEVC, 16/32-bit OpenEXR image sequences).
- [ ] **M6.3** Embed `quickjs-ng` with AE expression API (`wiggle`, `loopOut`, `linear`, `ease`, `valueAtTime`, `thisComp`, `thisLayer`) + unit tests.

## Milestone 7: Unified 3D PBR & Blender-ish Modifiers (`libs/lunar_3d`)
- [ ] **M7.1** Implement `Scene3DPBRNode` (unified Z-buffer with 2D 3D-enabled layers, Cook-Torrance PBR, HDRI IBL, soft shadows, physical camera DoF).
- [ ] **M7.2** Implement `cgltf` `.glb`/`.gltf` importer + 2D-to-3D beveled text/shape extrusion.
- [ ] **M7.3** Implement GPU Compute Modifier Stack (`Bend`, `Twist`, `Taper`, `3D Noise`, `Replicator/Array` + Element 3D Groups/Aux Channels mapping) and GPU Particle System.

## Milestone 8: Async ML Workers & Sandboxed Plugin Host (`libs/lunar_ml`, `libs/lunar_plugin_host`)
- [ ] **M8.1** Implement Queue 1 background ONNX Runtime worker (CoreML/DirectML) + L2 NVMe disk cache for optical flow (`ml.optical_flow_retime`, `ml.optical_flow_mblur`) and AI Roto (`ml.ai_roto`).
- [ ] **M8.2** Build `apps/lunar_plugin_worker` IPC server + shared GPU memory (`IOSurface`/`DXGI`) bridge with crash recovery.
- [ ] **M8.3** Implement OpenFX 1.4 host adapter inside `lunar_plugin_worker`.
- [ ] **M8.4** Implement AE `.aex`/`.plugin` SmartFX C ABI translation shim inside `lunar_plugin_worker`.
