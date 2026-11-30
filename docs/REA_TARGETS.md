# LunarEditor — Scoped REA Investigation Targets

Use REA (Reverse Engineer Anything) only when a spec detail is genuinely ambiguous and requires ground-truth verification from the local Adobe After Effects installation (`/Applications/Adobe After Effects*` and `/Library/Application Support/Adobe/Common/Plug-ins/`).

## Hard guardrails

1. **One question at a time.** Never ask REA to analyze After Effects generally. Target one Mach-O framework, plugin bundle, function, symbol, or constant.
2. **Evidence cache.** Check `docs/RESEARCH_NOTES.md` before every REA invocation. Log each verified finding with binary path, symbol/offset, recovered rule, and limitations.
3. **Time and cycle cap.** Use at most three REA tool loops per task. If a target is too large or obfuscated, record known versus inferred behavior and proceed with the clean-room math in `docs/SPEC_*.md`.
4. **Clean room.** Extract only behavioral rules, file-format layouts, parameter ranges, math formulas, and C ABI layouts. Implement original C++20/WGSL; never copy proprietary assets, icons, or decompiled code verbatim.
5. **Resource discipline.** Never run a heavy decompiler concurrently with `cmake --build` or `vcpkg install`. Finish and close REA analysis before compiling.

## Approved high-value targets

- **M2 — RIFX `.aep` parser:** Verify unknown `Layr`, `tdgp`, `ldat`, `lhd3`, tangent packing, and expression encoding against real fixtures and AE serialization frameworks.
- **M1/M5 — Graph editor math:** Verify Speed Graph / Value Graph handle conversion and spatial roving-keyframe behavior.
- **M4 — Effects:** Verify defaults, ranges, and coordinate/blending conventions for `S_BlurMoCurves`, `S_EdgeRays`, `PEDG`/`PEDG2`, `ADBE Tile`, and `ADBE Turbulent Displace`.
- **M6 — Expressions:** Verify edge cases of `wiggle()`, `loopOut()`, `valueAtTime()`, and vector operators.
- **M8 — Plugin shim:** Verify `PF_InData`, `PF_OutData`, `PF_ParamDef`, SmartFX alignments, and `PF_Cmd` order on macOS arm64.

## Safety

Inspection is strictly read-only. Never modify or delete files under `/Applications/Adobe After Effects*` or system plugin folders.
