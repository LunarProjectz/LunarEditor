# LunarEditor — REA Research Notes

No REA investigations have been verified. Check this file before any future REA invocation and append verified evidence using the format below.

## M1.2 — Speed Graph handle conversion (blocked)

- **Date / task:** 2026-11-29 CST / M1.2
- **Question:** How does AE convert Speed Graph influence and speed into cubic Bezier time/value control points?
- **Target binary path:** `/Applications/Adobe After Effects 2026/Adobe After Effects 2026.app/Contents/Frameworks/AfterFXLib.framework/Versions/A/AfterFXLib`
- **Target SHA-256:** `2a8d1d9d84c018aea68e5c50573a747293bc8831afd4dda11408b2af7100b409`
- **Symbol / offset:** No function or offset was verified. Read-only symbol reconnaissance found keyframe/tangent candidates, but none was tied to the conversion rule.
- **Verified behavioral rule:** None. Hopper could not launch because macOS denied Apple Events automation authorization.
- **Limitations / inferred details:** No decompilation or runtime observation occurred. M1.2 proceeds with original clean-room math from `docs/SPEC_CORE_DATA.md`; AE-exact Speed Graph equivalence remains unverified until REA authorization is repaired.

## M1.2 — Clean-room decisions (inferred, not AE-verified)

- Speed Graph normalization uses `y1 = x1 * speed * dt / scale` and `y2 = 1 - (1 - x2) * speed * dt / scale`.
- Spatial `in/out` handles are interpreted as offsets from their keyframe positions.
- Either incoming or outgoing Hold holds the left value until the next keyframe.
- Spatial speed normalization uses approximate arc length when handles are nonzero, otherwise chord length.
- Roving keys use arc-length-proportional timing between fixed anchors.
- Non-numeric properties step at the next keyframe; unsorted or duplicate-time keyframe input falls back to the base value.
- These policies are original implementation choices, not recovered AE behavior. They must be revisited if REA authorization becomes available.

## M2.1 — RIFX/AEPX parser boundary (inferred, not AE-verified)

- **Date / task:** 2026-11-29 CST / M2.1
- **Question:** Which binary chunks are containers, and what are the semantic layouts of `Layr`, `tdgp`, `tdmn`, `pard`, `ldat`, and `lhd3`?
- **Target binary path:** None selected for M2.1. No `.aep`/`.aepx` fixtures exist in the repository.
- **Symbol / offset:** Not applicable; no REA call was made because the prior Hopper Apple Events authorization failure is unchanged.
- **Verified behavioral rule:** The spec establishes big-endian RIFX with `Egg!` form type and named chunks. No AE semantic chunk layout was verified.
- **Limitations / inferred details:** M2.1 implements original generic chunk framing and a conservative container set (`Fold`, `Item`, `Comp`, `Layr`, `tdgp`, `eflp`). Unknown/raw payloads remain preserved. Semantic property/keyframe decoding is deferred to M2.2/M2.3 and must be validated against real fixtures or repaired REA access.

## M2.3 — Import fidelity boundary (inferred, not AE-verified)

- **Date / task:** 2026-11-29 CST / M2.3
- **Question:** Can real benchmark `.aep` files be semantically decoded into layers, transforms, keyframes, and effects?
- **Target binary path:** No benchmark fixtures exist in the repository; no local target was selected.
- **Symbol / offset:** Not applicable; no REA call was made because the Hopper authorization failure is unchanged.
- **Verified behavioral rule:** RIFX framing and XML AST parsing are covered by synthetic tests. No AE semantic binary layout is verified.
- **Limitations / inferred details:** The CLI importer will consume explicit XML metadata and all discoverable `pjef` effects, create a valid minimal composition when metadata is absent, and emit warnings for undecoded binary semantics. It will not claim full transform/keyframe fidelity without real fixtures or repaired REA access.

## Evidence format

- **Date / task:**
- **Question:**
- **Target binary path:**
- **Symbol / offset:**
- **Verified behavioral rule:**
- **Limitations / inferred details:**
