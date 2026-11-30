# LunarEditor — Overnight Engineering Log

## Morning Executive Summary

Session in progress on branch `overnight/lunar-build`.

- Completed tasks: M0.1, M0.2, M1.1, M1.2, M1.3, M2.1, M2.2, M2.3, M3.1, M3.2, M3.3, M3.4, M4.1, M4.2, M4.3, M5.1.
- Current task: M5.2 native Dawn swapchain ViewportWidget.
- Build / CTest: M5.1 checkpoint `4270ab4`; macOS arm64 Debug and Release build with `-j 6` and zero warnings; both pass 297/297 CTest entries.
- Golden Frame PSNR: `lunar_cli --run-golden-tests` passes eleven analytic scenes at ≥45 dB, including every M4.3 neutral-style scene.
- Frontend: Qt 6.12.1 workspace implemented by Codex `gpt-6.2-sol` at medium reasoning with the frontend-design skill; CODEX screenshot review found no critical defects. Screenshot: `docs/screenshots/m5.1/workspace.png`.
- REA findings: no AE rule recovered; M2 import fidelity remains bounded and M4 parameter order/labels are clean-room.
- Next step: implement the M5.2 Dawn swapchain viewport and embedded native surface.

## Session entries

### 2026-11-29 21:00 CST — Startup

- Read `AGENT.md` (the repository uses this name; no `AGENTS.md` exists), `TASKS.md`, CMake/vcpkg configuration, and all four spec files.
- Created and switched to `overnight/lunar-build`; no commits will be made directly to `main`.
- Materialized the supplied REA policy in `docs/REA_TARGETS.md` and initialized `docs/RESEARCH_NOTES.md`.
- First unchecked task is M0.2. No REA investigation is needed for this task.
- Bootstrapped vcpkg at pinned baseline `ba33ef1a…`. Initial shallow checkout lacked historical port trees; converted it to full history.
- Installed missing `pkg-config` via Homebrew, then installed Catch2 3.16.1, GLM 1.0.3, and nlohmann-json 3.12.0#2 for `arm64-osx`.
- Fresh Debug and Release configuration now runs vcpkg manifest mode successfully through `VCPKG_ROOT=/Users/brenomenezes/vcpkg`.
- Environment note: Homebrew's automatic cleanup ran during `pkg-config` installation and removed stale package versions plus unneeded `openjdk@21`; no LunarEditor files were affected.

### 2026-11-29 21:16 CST — M0.2 complete

- Added CTest integration, four test presets with `noTestsAction: error`, and a clear vcpkg configuration guard.
- Implemented a functional headless `lunar_cli`: no arguments/`-h`/`--help` print usage with exit 0; `--version` prints `lunar_cli <version>` with exit 0; malformed input prints an error to stderr with exit 2.
- Added 15 Catch2 cases covering parsing, output streams, exact exit codes, aliases, empty input, unknown options, positional arguments, and multiple options.
- Added 4 executable-level CTest checks for help, no-argument help, version, and unknown-option failure. A CMake process harness asserts exact exit codes plus stdout/stderr contracts; it was verified to fail when given a deliberately wrong expected exit code.
- RED/GREEN evidence: parser tests initially failed 5/7; stream-level tests initially failed to link; executable help checks initially exposed a synopsis regex mismatch. All were fixed at root cause.
- Debug and Release builds completed with `-j 6` and zero warnings. Both CTest runs passed 19/19.
- Windows presets parse correctly but were not executed on this macOS host.

### 2026-11-29 21:16 CST — Milestone 0 self-audit

- Architecture: CLI depends only on the C++ standard library; no Qt, Dawn, FFmpeg, ONNX, or GUI headers leaked into core boundaries.
- Precision/readback invariants: not yet applicable; no timeline, GPU, or shader code exists.
- Warnings: Debug and Release compile policies are active and produce zero warnings.
- Tests: 19/19 pass in both native presets; test presets fail rather than silently accepting zero tests.
- Scope: no M1 data model or future CLI subcommands were implemented.
- Audit result: no CRITICAL or HIGH findings.

### 2026-11-29 21:24 CST — M0.2 review fixes

- Replaced regex-only/`WILL_FAIL` CLI checks with exact process exit-code and stream assertions.
- Changed the version assertion to compare the library value against a separate CMake-provided `PROJECT_VERSION` define.
- Replaced the future-facing `--inspect` negative fixture with `--definitely-not-a-flag`.
- Removed the overly restrictive toolchain guard; `find_package(Catch2 REQUIRED)` remains authoritative.
- Moved the machine-specific Website ignore from tracked `.gitignore` to `.git/info/exclude`.
- Re-ran Debug and Release: zero-warning builds and 19/19 tests in both.

### 2026-11-29 21:30 CST — M1.1 started

- Checked `docs/RESEARCH_NOTES.md`; no prior REA evidence exists.
- No REA investigation is required: M1.1 defines LunarEditor's original schema, integer time helpers, and validation invariants rather than an undocumented AE binary layout.
- Designing the API and edge-case matrix before writing failing tests.
- Locked M1.1 scope to value types, global nonzero IDs, finite-value/keyframe/reference validation, and overflow-safe time helpers. No evaluation, JSON, commands, snapshots, enum string mapping, or mask animation semantics beyond data storage.
- Documented time policy: round-half-away-from-zero with saturation for `ticks_from_frame`/`frame_from_ticks`; 29.97/59.94 cannot have exact integer ticks at 254,016,000 ticks/second. This is a LunarEditor math policy, not an AE binary-format claim, so REA is not required.

### 2026-11-29 22:15 CST — M1.1 complete

- Added `libs/lunar_core` with public time, ID, value, keyframe, scene, project, validation, and umbrella headers.
- Implemented process-global nonzero IDs, exact variant factories, fixed 256-sample CurveLUT storage, full layer/comp/project value types, and deterministic validation for finite values, keyframe order, IDs, references, and cycles.
- Implemented overflow-safe time conversion with native 128-bit math, MSVC intrinsics, and a portable fallback; documented round-half-away-from-zero and saturation.
- Added 72 core Catch2 cases plus 10 portable-time cases. Existing 19 CLI cases remain green.
- Independent review found no blockers; follow-up added ProjectState ID duplicate detection, validation-scope docs, and CMake coverage for the portable path.
- Debug and Release builds completed with `-j 6` and zero warnings; both CTest runs passed 101/101.
- Implementation subagent also reported standalone ASan/UBSan 71/71 and byte-identical native/portable conversion probes.
- MSVC x64 remains unexecuted on this macOS host; Windows CI is the first verification of the intrinsic branch.

### 2026-11-29 22:17 CST — M1.2 started / REA blocker

- Checked `docs/RESEARCH_NOTES.md` before REA; no prior verified evidence existed.
- Selected one narrow target: `AfterFXLib.framework/Versions/A/AfterFXLib` (arm64 Mach-O, SHA-256 `2a8d1d9d…`).
- REA/Hopper could not launch because macOS denied Apple Events automation authorization. No retry was attempted and no decompilation occurred.
- Logged the exact blocker and limitations in `docs/RESEARCH_NOTES.md`, then closed the binary session.
- Proceeding with original clean-room Bezier/Speed Graph math from the spec; AE-exact equivalence remains explicitly unverified.
- Locked M1.2 policy: Newton/bisection solver at 1e-7; influence/speed-to-handle conversion; spatial handles are offsets; either-side Hold holds the left value; roving uses arc-length-proportional timing. These AE-unverified choices are documented and testable.

### 2026-11-29 22:40 CST — M1.2 complete

- Added cubic Bezier timing/solver APIs, expression context bridge, property evaluator, spatial paths, and deterministic roving-time resolution.
- Implemented Newton-Raphson with bracket/bisection fallback at 1e-7, influence/speed handle conversion, hold/step semantics, overshoot, vector interpolation, and defensive invalid-input handling.
- Added 69 evaluator/expression/roving Catch2 cases; total suite is now 170.
- RED/GREEN evidence: invalid duration/scale handle conversion test failed before the safety fix; nonfinite propagation and one-ULP handle assertions were reconciled without weakening coverage.
- Implementation subagent wrote the full source/test set but hit the provider free-usage limit before reporting; the independent audit agent hit the same limit. Parent completed direct source review and verification.
- Debug and Release builds completed with `-j 6` and zero warnings; both CTest runs passed 170/170.
- AE-exact Speed Graph/spatial/roving behavior remains unverified due the documented REA authorization blocker.

### 2026-11-29 22:45 CST — M1.3 started

- Checked the task/spec boundary: CommandStack, immutable snapshot publication, and `.lunarproj` JSON are original LunarEditor behavior; no REA target is justified.
- Subagents remain unavailable due the provider free-usage limit, so implementation proceeds directly in thin verified slices.

### 2026-11-29 22:51 CST — M1.3 complete

- Added CommandStack with undo/redo, redo invalidation, bounded history, failure-safe apply, and 300 ms continuous-drag coalescing.
- Added ProjectDocument with atomic `shared_ptr<const CompState>` publication after execute/undo/redo and active-comp changes; old snapshots remain immutable.
- Added strict schema-v1 `.lunarproj` JSON serialization for every core field, tagged PropValue alternatives, 256-sample LUTs, enums, 64-bit IDs/times, and nested scene data.
- Added 25 Catch2 cases covering commands, snapshots/concurrent readers, exact roundtrip, high IDs/extreme times, malformed payloads, missing fields, unknown enums/tags, and validation failures.
- RED/GREEN evidence: missing implementation sources failed configuration; a nodiscard test misuse and malformed vector payload exception type were fixed at root cause.
- Debug and Release builds completed with `-j 6` and zero warnings; both CTest runs passed 195/195.

### 2026-11-29 22:51 CST — Milestone 1 self-audit

- Architecture: `lunar_core` contains only C++20, GLM, nlohmann/json, and standard-library dependencies; no Qt, Dawn, FFmpeg, ONNX, OpenColorIO, QuickJS, or OS GUI headers.
- Precision: keyframe/playhead/comp times remain `TimeTicks`; floating point is confined to interpolation/evaluation intermediates and authored numeric values.
- GPU/readback invariants: not applicable; no GPU resources, shaders, `mapAsync`, readback, Metal, DXGI, or plugin-loading code exists in core.
- Memory/concurrency: snapshots are immutable copies published through atomic shared-pointer operations; concurrent-reader test passes.
- Warnings/tests: Debug and Release compile policies are active; 195/195 tests pass in both.
- Scope: no M2 importer, renderer, UI, expression runtime, or plugin host code leaked into M1.
- Audit result: no CRITICAL or HIGH findings.

### 2026-11-29 22:55 CST — M2.1 started

- Checked `docs/RESEARCH_NOTES.md`; the Hopper authorization blocker is unchanged, so no duplicate REA attempt was made.
- No `.aep`/`.aepx` fixtures exist in the repository. M2.1 will use original synthetic fixtures and preserve unknown binary payloads rather than inventing AE semantic layouts.
- Added pugixml 1.16 to the pinned vcpkg manifest for the `.aepx` DOM parser.

### 2026-11-29 22:58 CST — M2.1 complete

- Added `lunar_io_aep` with a format-neutral AST, strict big-endian RIFX/`Egg!` framing, odd-size padding, bounded depth/node/input limits, raw payload preservation, and inferred nested container parsing.
- Added pugixml-backed `.aepx` parsing with attributes/text, UTF-8 BOM/whitespace detection, DTD/entity rejection, malformed-input errors, and depth limits.
- Added 16 Catch2 cases covering named/nested/unknown chunks, offsets, truncation, overflow, trailing bytes, file I/O, XML ASTs, BOMs, DTDs, UTF-16 rejection, and format detection.
- RED/GREEN evidence: missing parser source failed configuration; fixture double-wrapping and aggregate syntax were corrected before the parser suite passed.
- Debug and Release builds completed with `-j 6` and zero warnings; both CTest runs passed 211/211.
- No real `.aep`/`.aepx` fixtures or REA-verified semantic layouts were available; this limitation is explicit in `docs/RESEARCH_NOTES.md`.

### 2026-11-29 23:00 CST — M2.2 started

- The 28 AE match names and native node IDs are fully enumerated in `docs/SPEC_EFFECTS_AND_AEP.md`; no REA investigation is justified for the mapping table.
- Translator scope: map raw `EffectInstance` records into an existing `LayerState`, remap entity IDs, preserve unsupported effects, and emit a JSON Import Report. Binary property decoding remains M2.3.

### 2026-11-29 23:02 CST — M2.2 complete

- Added `docs/AE_MATCHNAME_MAP.json` with all 28 V1 AE match names, native node IDs, display names, and native/ML/3D routes.
- Added a constexpr C++ map plus a test that proves it stays identical to the JSON map.
- Added effect translation into an existing `LayerState`, fresh effect/parameter IDs, unsupported-effect preserve/skip policy, and route-aware Import Reports.
- Added strict Import Report JSON roundtrip serialization.
- Added 10 Catch2 cases covering map completeness/consistency/lookup, all 28 translations, route counts, ID remapping, unsupported effects, missing layers, empty input, and report roundtrip.
- Debug and Release builds completed with `-j 6` and zero warnings; both CTest runs passed 221/221.

### 2026-11-29 23:05 CST — M2.3 started

- No benchmark `.aep`/`.aepx` fixtures exist and REA authorization is unchanged; no duplicate REA attempt was made.
- Import fidelity boundary is documented: explicit XML metadata and discoverable `pjef` effects will be imported; undecoded binary semantics produce warnings instead of fabricated layer/transform data.

### 2026-11-30 08:21 CST — M2.3 complete

- Added `lunar_io_aep` AST-to-project importer with explicit XML comp/layer/frame-rate metadata, discoverable `pjef` effects, default metadata warnings, and valid minimal project construction.
- Extended Import Reports with warning records and JSON roundtrip.
- Wired `lunar_cli --inspect <aep|aepx> --out <lunarproj>` with runtime exit code 1, automatic output directories, `.import-report.json` generation, and user-facing summary/errors.
- Added 10 Catch2/CLI cases plus 2 end-to-end CTest checks for XML and synthetic RIFX fixtures. CLI help tests updated for the multiline inspect synopsis.
- Generated and committed original synthetic `.aep`/`.aepx` fixtures and a reproducible fixture generator; no proprietary AE assets were copied.
- Debug and Release builds completed with `-j 6` and zero warnings; both CTest runs passed 231/231.
- Real benchmark `.aep` fixtures were unavailable, so full transform/keyframe import fidelity remains unverified.

### 2026-11-30 08:21 CST — Milestone 2 self-audit

- Architecture: `lunar_io_aep` depends only on `lunar_core`, nlohmann/json, pugixml, and the standard library; no Qt, Dawn, FFmpeg, ONNX, OpenColorIO, QuickJS, or GUI headers.
- Safety: RIFX and XML inputs are size/depth/node bounded; XML DTD/entity declarations and UTF-16 are rejected.
- Precision: imported project data uses core `TimeTicks`/`EntityId`; effect IDs are remapped through the global allocator.
- GPU/readback invariants: not applicable; no GPU resources or readbacks exist in the importer.
- Warnings/tests: Debug and Release compile policies are active; 231/231 tests pass in both.
- Known limitation: no real AE benchmark fixtures and no REA-verified semantic binary layouts; importer warnings and research notes state this explicitly.
- Audit result: no CRITICAL or HIGH findings within the documented import boundary.

### 2026-11-30 08:25 CST — M3.1 started

- Dawn `20261111.144539` is available at the pinned vcpkg baseline; Metal is a default feature on macOS.
- Installing Dawn with `VCPKG_MAX_CONCURRENCY=6`; no REA or build process is running concurrently.
- M3.1 scope: headless device/adapter initialization, WGSL source loader with Debug file-watch hot reload, and typed LRU texture pool for RGBA16Float/RGBA32Float. Golden PSNR harness remains M3.4.

### 2026-11-30 09:05 CST — M3.1 complete

- Added `dawn` `20261111.144539` to the vcpkg manifest and linked the static `dawn::webgpu_dawn` target with Metal enabled on macOS.
- Added `GpuDevice`: headless instance/adapter/device/queue creation with explicit backend selection, adapter info capture, device-lost and uncaptured-error callbacks. The 2026 Dawn C API requires `WGPUInstanceFeatureName_TimedWaitAny` for `wgpuInstanceWaitAny`.
- Added `ShaderSource` and `ShaderModule`: exact-file loading, metadata-based change detection, two-phase reload, and Dawn compilation-info validation. Invalid WGSL is rejected at creation and a failed hot reload keeps the previous module and committed source.
- Added `TexturePool`: thread-safe byte-budgeted LRU cache for `RGBA16Float`/`RGBA32Float`, mip-level accounting, lease reuse, trim/clear, and created/reused/evicted/leased/cached/peak statistics. Duplicate cached keys are rejected so the index cannot leak.
- Added 13 GPU test cases covering device backends, shader files/reload, invalid shader handling, pool reuse, LRU eviction, format/mip accounting, trim/clear, and concurrent leases.
- macOS arm64 Debug and Release builds completed with `-j 6` and zero warnings; both CTest runs passed 244/244.
- Known boundary: hot reload is polled by the caller at a frame boundary; M3.2 will own the frame loop that calls it. Dawn prints validation diagnostics for the deliberate invalid-WGSL tests.

### 2026-11-30 10:10 CST — M3.1 review hardening

- Reviewed the M3.1 GPU layer against the Dawn headers. The reported stale `WGPUTextureDescriptor` field order was not present; the current descriptor has the required 10 fields and compiles.
- Fixed real findings: adapter info is now queried before device creation; `poll_events()` exposes device-lost delivery; pool trim now uses a separate cached-byte budget and guards eviction arithmetic against overflow; shader reload commits file metadata captured with the bytes and `source()` returns a copy.
- Added texture-property and trim-with-live-lease tests. Debug and Release remain at 0 warnings with 246/246 CTest entries.

### 2026-11-30 11:20 CST — M3.2 complete

- Added a streaming xxHash64 implementation validated against the official XXH64 sanity vectors (empty, 1-byte, 4-byte, 14-byte, and 222-byte cases with seeds 0 and PRIME32) plus chunk-boundary tests.
- Added `RenderGraph`, `RenderNode`, `RenderNodeKind` (12 spec kinds plus an append-only `Precomp` boundary), `RenderNodeStatus`, `PixelOp`, `MaskPathValue`, `RenderConfig`, `RenderContext`, `CompileStats`, and `CompileIssue`.
- Implemented the scene-to-DAG compiler: half-open layer activity, evaluated opacity/transform/effect/mask properties, parent world matrices with cycle/depth guards, mask shape interpolation, bottom-to-top compositing, track-matte input wiring and matte opacity, adjustment-layer application, and conservative opaque-full-frame culling.
- Routed imported effects into fusable PixelOp stages, ComputeFX, TemporalML, Scene3DPBR, PluginIPC, and time-jitter deferrals. Adjacent fusable stages collapse up to eight per node; compute/mask/composite/display boundaries split chains.
- Grouped contiguous 3D participants into one deferred `Scene3DPBR` node and emitted precomps as deferred boundaries rather than fabricating pixels. Media, text/shape, ML, plugin, and time-jitter content is explicitly deferred.
- Added deterministic cache keys over node kind/status, effective resolution, precision, color pipeline key, ordered input keys, and quantized payloads. EntityIds are excluded except for media source identity until M5 content hashing exists.
- Added 4 xxHash64 and 22 render-graph test cases, including parent cycles, mask interpolation, matte reuse, adjustment scope, occluder conservatism, 3D batching, precomp boundaries, and cache-key stability/sensitivity.
- Documented the implementation contract in `docs/RENDER_GRAPH_IMPLEMENTATION.md`.
- macOS arm64 Debug and Release builds completed with `-j 6` and zero warnings; both CTest runs passed 270/270.
- Known boundary: no WGSL execution/readback yet (M3.3/M3.4), 3D and precomp nodes are deferred, and the compiler does not yet consume real AE benchmark fixtures for render-graph validation.

### 2026-11-30 13:05 CST — M3.3 complete

- Added `shaders/solid_color.wgsl`, `transform.wgsl`, `mask_raster.wgsl`, `blend.wgsl`, and `ocio_display.wgsl`. Every pass is a fullscreen triangle and uses premultiplied linear RGBA in `RGBA16Float`/`RGBA32Float` targets.
- Added `RenderExecutor` with headless Dawn passes, texture views, samplers, bind groups, per-pass uniforms/storage buffers, command submission, 256-byte-aligned texture readback, RGBA16F half decoding, and RGBA32F readback. Deferred/ML/3D/precomp/plugin nodes and M4.1 color stages are rejected rather than rendered incorrectly.
- Implemented affine and projective transforms by normalizing the DAG pixel-space matrix and uploading its inverse; `w` division supports 3D perspective.
- Implemented a GPU cubic Bezier mask rasterizer: 16-step cubic evaluation per segment, nonzero winding, minimum-edge distance, feather, expansion, inversion, bounding-box early-out, and documented Add/Subtract mask folding.
- Implemented all 15 blend modes with the W3C source-over blend equation. Add is plus-lighter; SilhouetteAlpha and StencilAlpha use documented LunarEditor semantics rather than unverified AE behavior.
- Implemented alpha, inverted-alpha, Rec.709 luma, and inverted-luma track mattes with matte opacity and premultiplied-color luma.
- Implemented a fixed ACEScg→XYZ→Bradford CAT→Rec.709→sRGB display transform. It is intentionally scoped as a fixed colorimetric transform, not a full OCIO ACES ODT; `OCIODisplay` retains its `color_pipeline_key` for a future OCIO backend.
- Added 10 render-executor tests covering solids, affine and projective transforms, line/cubic masks, feather/expansion/inversion, full-precision targets, all 15 blend modes, alpha mattes, and the display transform.
- Added `tests/golden` with a `LUNARGF1` RGBA8 comparator, PSNR ≥ 45 dB assertions, analytic fixtures for the ACEScg display and a linear solid, and a reproducible fixture generator.
- macOS arm64 Debug and Release builds completed with `-j 6` and zero warnings; both CTest runs passed 282/282, including the golden tests.
- Known boundary: nearest-neighbour sampling only (no `Float32Filterable` request), no color-effect PixelOps until M4.1, no ComputeFX/ML/3D/plugin execution, no PNG/EXR writer or `lunar_cli --run-golden-tests` yet (M3.4), and the fixed display transform hard-clips SDR values instead of applying an OCIO ACES ODT. Full OCIO config/ODT integration remains future work.

### 2026-11-30 14:20 CST — M3.4 complete

- Added `libpng` 1.6.59 to the vcpkg manifest and a small `png_io` writer for RGBA8 output.
- Extended `lunar_cli` with `--render-frame <scene.lunarproj> --frame <N> --out <frame.png>` and `--run-golden-tests`. `--render-frame` loads the first comp, maps the frame with exact `TimeTicks`, compiles the M3.2 DAG, runs `RenderExecutor`, and writes PNG.
- Added four built-in golden scenes: linear solid, ACEScg 0.18 through the fixed display transform, Multiply over a grey backdrop, and a 50% alpha track matte. Each compares against a `LUNARGF1` RGBA8 fixture and fails below 45.0 dB.
- Added `tests/golden/fixtures/solid_project.lunarproj` for the CLI render integration test, plus `blend_multiply_4.rgba` and `matte_alpha_4.rgba` analytic fixtures.
- Added CLI tests for render-frame PNG signature/output and all four golden scenes, plus parser coverage for the new options.
- Documented the runner, fixture format, environment overrides, and boundaries in `docs/GOLDEN_FRAME_RUNNER.md`.
- macOS arm64 Debug and Release builds completed with `-j 6` and zero warnings; both CTest runs passed 287/287.
- Known boundary: golden references use the raw `LUNARGF1` format rather than PNG/EXR references; EXR output, full OCIO config/ODT baking, and adapterless CI skipping remain future work.

### 2026-11-30 14:55 CST — Milestone 3 self-audit

- Architecture: `lunar_core` contains zero Dawn/WebGPU/Qt/FFmpeg/ONNX/OCIO or platform-GPU headers. `lunar_gpu` talks to the GPU only through Dawn C API + WGSL; no raw Metal/DXGI/Vulkan calls exist. `libpng` is linked only into `lunar_cli_options`, not the core or GPU library. Shaders are pure WGSL under `shaders/`.
- Precision: timeline conversion uses exact `TimeTicks` with checked frame conversion in the CLI; GPU targets are `RGBA16Float`/`RGBA32Float`; display encoding happens once at the OCIODisplay node.
- Readback policy: the only `GetConstMappedRange` call is in `RenderExecutor`, which is explicitly documented as a headless/export-only synchronous executor. Interactive playback does not use it. CLI exports and golden tests are the permitted consumers per `AGENT.md`.
- Warnings/tests: macOS arm64 Debug and Release builds with `-j 6` have zero warnings; both CTest runs pass 287/287. `lunar_cli --run-golden-tests` passes four analytic scenes; `--render-frame` writes a valid RGBA8 PNG.
- Scope: M3.4 added only the CLI render/golden surface, PNG I/O, fixtures, and tests. No M4.1 color effects, media decode, text/shape rasterization, 3D, ML, or plugin execution was implemented.
- Findings: no CRITICAL or HIGH issues inside the documented M3 boundary. Medium/low boundaries are explicitly documented: fixed colorimetric ACEScg→sRGB rather than full OCIO config/ODT, nearest-neighbour sampling only, raw `LUNARGF1` golden references rather than PNG/EXR references, SDR display clamping, and no adapterless CLI success path.
- Hardening: unit GPU device tests now skip cleanly when no adapter/backend is available; the headless executor carries an explicit no-interactive-readback contract.
- Audit result: Milestone 3 is complete and internally consistent with the documented boundaries.

### 2026-11-30 16:10 CST — M4.1 complete

- Added `shaders/fx/fused_pixel_ops.wgsl`, a single fullscreen pass implementing BrightnessContrast, Curves, HueSat, ChangeColor, Fill, Invert, TriTone, and MotionTile.
- The pass follows the effect contract with input texture/sampler in group 0 and a uniform parameter block in group 1. Each op gets a fixed 32-slot block; eight 256-entry RGBA curve tables support multiple Curves stages in one fused node.
- Added eight `shaders/fx/*.meta.json` descriptors with ids, labels, parameter types/defaults/ranges, and the runtime parameter order. Added `fx_metadata_test.cpp` to pin the descriptor set and counts.
- Extended `RenderExecutor` with the fused pipeline, two bind groups, parameter packing, CurveLUT upload, transform composition, and MotionTile UV handling. Pure Transform PixelOps still use the M3.3 transform pass.
- Added executor coverage for all eight ops, multi-op parameter-block isolation, all TriTone bands, CurveLUTs, hue rotation, Change Color, and MotionTile wrapping. Added a fused-invert analytic golden scene.
- Documented the shader, metadata schema, parameter order, formulas, and clean-room boundaries in `docs/FX_PIXEL_OPS.md`.
- macOS arm64 Debug and Release builds completed with `-j 6` and zero warnings; both CTest runs passed 291/291.
- Known boundary: AE parameter ordering/labels and exact effect formulas are unverified; parameter order is a LunarEditor contract. Multi-pass ComputeFX remains M4.2/M4.3.

### 2026-11-30 18:05 CST — M4.2 complete

- Extended `RenderExecutor` with Dawn compute pipelines, two-group bind layouts (input/sampler/secondary/write-only storage + uniform), 8×8 dispatch, RGBA16F storage scratch targets, and per-effect pipeline caching.
- Added `shaders/fx/compute_effects.wgsl` with entry points for DeepGlow, BlurMoCurves, EdgeRays, UnsharpMask, TurbulentDisplace, and RippleDissolve.
- Implemented pass sequences: DeepGlow threshold -> horizontal blur -> vertical blur -> combine; UnsharpMask blur H/V -> threshold-gated high-pass; the other effects use single directional/radial/FBM passes.
- Added six `shaders/fx/*.meta.json` descriptors and pinned their parameter counts in `fx_metadata_test.cpp`; documented the compute contract and clean-room approximations in `docs/COMPUTE_EFFECTS.md`.
- Added neutral pass-through tests for all six effects and a four-pass DeepGlow combine test. Added a `compute-identity` golden scene to `lunar_cli --run-golden-tests`.
- macOS arm64 Debug and Release builds completed with `-j 6` and zero warnings; both CTest runs passed 294/294.
- Known boundary: DeepGlow is a separable-blur approximation rather than a true dual-Kawase mip chain; blur/rays/noise/dissolve formulas are clean-room approximations, and compute effects currently require Half precision.

### 2026-11-30 19:20 CST — M4.3 complete

- Extended the compute pipeline with DropShadow, BevelAlpha, StylizeLed, StylizeJpeg, and StylizeFolded entry points.
- DropShadow uses four passes: offset alpha silhouette -> horizontal blur -> vertical blur -> under-composite. BevelAlpha derives a normal from alpha gradients; LED quantizes cells with shape masks; JPEG Damage block-quantizes and can drop blocks; Texture Folded perturbs a procedural value-noise normal.
- Added five `.meta.json` descriptors and a `time_jitter.meta.json` descriptor. Extended `fx_metadata_test.cpp` and neutral compute coverage to all eleven effects.
- Implemented `dag.time_jitter` as a zero-cost source-time offset in the DAG compiler: `offset_frames` is evaluated at the current time and applied in `layer_source_time`; no pixel or plugin node is emitted. Added a source-time regression test.
- Added neutral golden scenes for all five M4.3 effects, bringing `lunar_cli --run-golden-tests` to eleven scenes.
- macOS arm64 Debug and Release builds completed with `-j 6` and zero warnings; both CTest runs passed 296/296.
- Known boundary: all M4.3 visual algorithms are documented clean-room approximations, not verified AE/plugin behavior; compute effects remain Half-precision and the Time Jitter seed is reserved.

### 2026-11-30 19:45 CST — Milestone 4 self-audit

- Architecture: `lunar_core` remains free of Dawn/Qt/FFmpeg/ONNX/OCIO/platform GPU headers. Compute effects live in `lunar_gpu` + WGSL; `libpng` is confined to `lunar_cli_options`; no raw Metal/DXGI/Vulkan calls exist.
- Precision: the frame DAG still uses exact `TimeTicks`; fused pixel ops use the linear RGBA16F/32F targets, while compute effects are explicitly limited to Half precision and reject Full graphs. This is documented but remains a Medium limitation for future full-precision exports.
- Readback: the only mapped readback remains the headless `RenderExecutor`; CLI/golden are the permitted consumers. Interactive playback has no readback path.
- Warnings/tests: macOS arm64 Debug and Release builds with `-j 6` have zero warnings; both pass 296/296. `lunar_cli --run-golden-tests` passes eleven analytic scenes at ≥45 dB.
- Scope: M4.1–M4.3 implemented only fused pixel ops, compute effects, layer styles, and DAG time jitter. No media/UI/3D/ML/plugin milestone features were pulled in.
- Findings: no CRITICAL or HIGH issues inside the documented M4 boundary. Medium/low boundaries: Half-only compute effects; Deep Glow is a separable-blur approximation rather than dual-Kawase; M4.3 golden scenes exercise neutral parameters rather than full visual output; parameter order/labels and effect formulas are clean-room; Time Jitter seed is reserved.
- Audit result: Milestone 4 is complete and internally consistent within those documented boundaries.

### 2026-11-30 21:10 CST — M5.1 complete

- Upgraded Homebrew Qt 6.11.2 to Qt 6.12.1 (qtbase + qtsvg) and added `/opt/homebrew/opt/qtbase` to the macOS CMake prefix path.
- Delegated the frontend implementation to Codex `gpt-6.2-sol` at medium reasoning with the frontend-design skill. The resulting Qt workspace has tabbed Project/Effect Controls, a central Comp Viewer with resolution/zoom/channel/transparency controls, an Effects & Presets dock with search, and a full-width Timeline with layer rows and AE-style switch chips.
- Added an original Penumbra demo composition, a cohesive dark theme, docking/reset behavior, toolbar/status bar, and the AE shortcut map (P/S/R/T/A/U/UU/M/E/F9/Space/B/N, split/precompose).
- Added `lunar_studio --screenshot`/`--screenshot-dir` offscreen capture at 1600×1000 and a CTest smoke gate that validates the PNG signature and dimensions.
- Ran a CODEX review of the screenshot and source. No critical defects; the report praised the compositing-tool identity and timeline hierarchy. Fixed the High shortcut-focus issue by scoping editing actions to the viewer/timeline, and hardened screenshot sizing/validation. Timeline resize, viewer panning, and reset-after-show remain documented M5.2/M5.3 work.
- macOS arm64 Debug and Release builds completed with Qt 6.12.1 and zero warnings; both CTest runs passed 297/297.
- Screenshot: `docs/screenshots/m5.1/workspace.png`.
- Known boundary: viewer uses QPainter/demo artwork, not the Dawn swapchain (M5.2); timeline/graph editing and generated Effect Controls are later milestones; Windows Qt build remains unverified.
