# LunarEditor — Overnight Engineering Log

## Morning Executive Summary

Session in progress on branch `overnight/lunar-build`.

- Completed tasks: M0.1, M0.2, M1.1.
- Current task: M1.2 is next.
- Build / CTest: macOS arm64 Debug and Release build with `-j 6` and zero warnings; both pass 101/101 CTest entries (72 core + 10 portable-time + 19 CLI).
- Golden Frame PSNR: not applicable; no GPU/shader changes.
- REA findings: none; M1.1 used original schema/math from the spec.
- Next step: implement M1.2 exact Cubic Bezier Value/Speed Graph evaluation and spatial paths.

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
