# LunarEditor — V1 Effect Suite, ML Workers & `.aep` Importer (`libs/lunar_io_aep`, `shaders/fx/`, `libs/lunar_ml`)

## 1. Binary `.aep` (RIFX) & `.aepx` Parser (`libs/lunar_io_aep`)
Parse Adobe After Effects binary project files (`RIFX` container with `Egg!` form type, big-endian byte order) without requiring After Effects installed:
- Parse top-level chunks: `head`, `eflp` (Project Effect List of `pjef` matchNames), `Fold` (Project item folder tree), `Item` (Footage/Comp/Folder records), `Comp` (resolution, fps, duration), `Layr` (layers, transforms, flags, parent/matte IDs), `tdgp` / `tdmn` / `pard` / `cdat` / `lhd3` / `ldat` (property streams, keyframes, bezier tangents, expressions).
- Also support `.aepx` XML files through the same internal AST so users can import either format.
- Output a valid `lunar::ProjectState` + an **Import Report JSON** listing:
  - Effects translated 1:1 to native Lunar shaders
  - Effects routed to OpenFX / AE Plugin Worker fallback
  - Any unsupported properties or warnings

## 2. V1 Benchmark Effect Translation Map (`docs/AE_MATCHNAME_MAP.json`)
Every effect below MUST be mapped natively in `libs/lunar_io_aep` and implemented as a 32-bit/16-bit linear WGSL shader in `shaders/fx/`:

| AE `pjef` MatchName | Native Lunar Node ID | Implementation Spec |
| :--- | :--- | :--- |
| `ADBE Brightness & Contrast 2` | `fx.fused.brightness_contrast` | Fused pixel op (legacy + modern S-curve contrast) |
| `ADBE CurvesCustom` | `fx.fused.curves` | Fused pixel op (256-entry 1D float LUT per RGBA channel) |
| `ADBE HUE SATURATION` | `fx.fused.hue_sat` | Fused pixel op (Master + 6-range HSL shift + colorize) |
| `ADBE Change Color` | `fx.fused.change_color` | Fused pixel op (HLS tolerance key + hue/light/sat shift) |
| `ADBE Fill` | `fx.fused.fill` | Fused pixel op (solid RGB replace preserving alpha + opacity) |
| `ADBE Invert` | `fx.fused.invert` | Fused pixel op (channel-selectable inversion + blend) |
| `S_TriTone` | `fx.fused.tritone` | Fused pixel op (shadows/midtones/highlights 3-stop ramp) |
| `ADBE Tile` | `fx.motion_tile` | UV scale/center/phase with Clamp, Wrap, and Mirror-Edges modes |
| `PEDG`, `PEDG2`, `ADBE Glo2` | `fx.deep_glow` | Multi-pass dual-Kawase mipmap chain with inverse-square/exponential falloff, threshold, aspect ratio, chromatic tint, and smooth-blending in linear float |
| `S_BlurMoCurves` | `fx.blur_mocurves` | Analytic Z-distance, XY shift, rotation transform with WrapX/WrapY (No/Tile/Reflect) + multi-sample directional motion blur along the transform delta |
| `S_EdgeRays` | `fx.edge_rays` | Sobel edge extraction -> radial volumetric raymarch compute shader with shimmer, color tint, and additive/screen composite |
| `ADBE Sharpen` | `fx.unsharp_mask` | Separable Gaussian blur + high-pass detail boost |
| `ADBE Unsharp Mask2` | `fx.unsharp_mask` | Radius, Amount, and Threshold-gated high-pass boost |
| `ADBE Turbulent Displace` | `fx.uv_displace` | 2D/3D FBM simplex/curl noise displacement field -> bilinear/bicubic UV warp |
| `BCC Ripple Dissolve` | `fx.ripple_dissolve` | Radial sinusoidal wave displacement + alpha dissolve transition |
| `ADBE Drop Shadow`, `S_DropShadow` | `fx.drop_shadow` | Alpha offset -> separable Gaussian blur -> color tint -> under-composite |
| `ADBE Bevel Alpha` | `fx.bevel_alpha` | Alpha gradient normal estimation + directional specular/diffuse lighting |
| `BCC4LED` | `fx.stylize_led` | Spatial cell quantization + circular/square LED mask + glow bleed |
| `S_JpegDamage` | `fx.stylize_jpeg` | 8x8 block DCT quantization + chroma subsampling + block-drop corruption |
| `S_TextureFolded` | `fx.stylize_folded` | Procedural Voronoi/crease normal map + directional specular shading |
| `S_JitterFrames` | `dag.time_jitter` | Zero-cost DAG time-remapping node (deterministic seeded frame offset) |
| `Twixtor 45 Lite` | `ml.optical_flow_retime` | Async ONNX RIFE/GMFlow frame synthesis + motion-compensated warping |
| `Smart Motion Blur 3.x` | `ml.optical_flow_mblur` | Reuses cached optical flow vectors for directional scatter-gather motion blur |
| `ADBE Samurai` | `ml.ai_roto` | Async ONNX SAM 2 promptable segmentation + GPU edge feather/choke matte |
| `VIDEOCOPILOT 3DArray` | `scene3d.replicator_group` | Maps Element 3D Groups 1–5, Particle Replicator shapes, HDRI Environment, Multi-Object scatter/noise, Bend/Twist/Taper/Noise deformers, and Aux Channels 1–10 directly into `libs/lunar_3d` |

## 3. WGSL Effect Shader Contract
Every shader under `shaders/fx/` MUST follow this standardized interface:
- Bind Group 0: `@binding(0) input_tex: texture_2d<f32>`, `@binding(1) linear_sampler: sampler`, `@binding(2) output_tex: texture_storage_2d<rgba16float, write>` (compute) or standard fullscreen triangle vertex output (fragment).
- Bind Group 1: `@binding(0) uniform Params` (16-byte aligned std140 struct matching a companion `.meta.json` parameter descriptor used to auto-generate the Effect Controls UI).
- Optional Bind Group 2: Secondary inputs (mask texture, motion vector texture, displacement map).

## 4. Async ML Worker (`libs/lunar_ml`)
- Uses ONNX Runtime: **CoreML Execution Provider** on macOS Apple Silicon; **TensorRT / DirectML** on Windows.
- Never blocks the UI or Queue 0 scrub thread. If motion vectors or roto mattes are not yet in L2 disk cache, render a fast fallback preview (frame blend / rough mask) and automatically refresh the viewport as tiles finish in Queue 1.
