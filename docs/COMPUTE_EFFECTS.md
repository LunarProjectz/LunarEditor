# LunarEditor — M4.2 Multi-Pass Compute Effects

M4.2 adds compute-pipeline execution for the six benchmark compute effects:

| Effect | Native id | Passes |
|---|---|---:|
| Deep Glow | `fx.deep_glow` | 4 |
| BlurMoCurves | `fx.blur_mocurves` | 1 |
| Edge Rays | `fx.edge_rays` | 1 |
| Unsharp Mask | `fx.unsharp_mask` | 3 |
| Turbulent Displace | `fx.uv_displace` | 1 |
| Ripple Dissolve | `fx.ripple_dissolve` | 1 |

## Shader contract

`shaders/fx/compute_effects.wgsl` exposes six `@compute @workgroup_size(8, 8)`
entry points. Bindings:

- Group 0: `@binding(0)` input texture, `@binding(1)` sampler,
  `@binding(2)` secondary texture, `@binding(3)` write-only
  `texture_storage_2d<rgba16float, write>`.
- Group 1: `@binding(0)` uniform `ComputeUniforms`.

`ComputeUniforms` is a 144-byte block: width, height, pass, padding, and eight
`vec4` parameter slots. The executor packs the evaluated effect parameters into
those slots according to the descriptor order.

## Pass sequences

- **Deep Glow:** threshold -> horizontal blur -> vertical blur -> combine
  original with blurred highlights using tint/intensity.
- **Unsharp Mask:** horizontal blur -> vertical blur -> threshold-gated
  high-pass combine.
- **BlurMoCurves:** single directional sample loop with independent X/Y
  clamp/tile/reflect wrapping.
- **Edge Rays:** single Sobel-edge radial march from the configured center.
- **Turbulent Displace:** single FBM noise offset and clamped resample.
- **Ripple Dissolve:** single radial sine displacement plus alpha dissolve.

Intermediate targets are `RGBA16Float` storage textures owned by
`TexturePool`. The final pass writes into the `ComputeFX` node target. Compute
effects currently require `Precision::Half`; a Full-precision graph containing a
ComputeFX node is rejected explicitly.

## M4.3 layer styles

M4.3 adds five compute entry points and a DAG time remap:

| Effect | Native id | Passes |
|---|---|---:|
| Drop Shadow | `fx.drop_shadow` | 4 |
| Bevel Alpha | `fx.bevel_alpha` | 1 |
| LED | `fx.stylize_led` | 1 |
| JPEG Damage | `fx.stylize_jpeg` | 1 |
| Texture Folded | `fx.stylize_folded` | 1 |

Drop Shadow follows the same threshold/offset -> separable blur -> under-composite
pattern as Deep Glow: pass 0 offsets the alpha silhouette, passes 1/2 blur it,
and pass 3 places it under the source. The stylize effects are single-pass
clean-room approximations: Bevel Alpha derives a normal from the alpha gradient,
LED quantizes cells and masks them, JPEG Damage block-quantizes and can drop
blocks, and Texture Folded perturbs a procedural normal with value-noise FBM.
Neutral parameters for each effect return the source image.

`dag.time_jitter` is zero-cost DAG work: `layer_source_time` evaluates its
`offset_frames` at the current time and shifts the source tick; it emits no
pixel or plugin node. The seed parameter is currently reserved.

## Metadata

Descriptors live beside the shader:

```
shaders/fx/deep_glow.meta.json
shaders/fx/blur_mocurves.meta.json
shaders/fx/edge_rays.meta.json
shaders/fx/unsharp_mask.meta.json
shaders/fx/turbulent_displace.meta.json
shaders/fx/ripple_dissolve.meta.json
shaders/fx/drop_shadow.meta.json
shaders/fx/bevel_alpha.meta.json
shaders/fx/stylize_led.meta.json
shaders/fx/stylize_jpeg.meta.json
shaders/fx/stylize_folded.meta.json
shaders/fx/time_jitter.meta.json
```

They use the same schema as M4.1. Parameter order is the runtime contract.
`fx_metadata_test.cpp` pins the descriptor set and parameter counts.

## Clean-room boundaries

- The algorithms are original approximations of the benchmark effects. They are
  not verified AE/plugin bit-exact behavior.
- Deep Glow uses a nine-tap separable blur, not a dual-Kawase mip chain.
  BlurMoCurves uses a uniform tap distribution rather than analytic curve
  distance. Edge Rays uses a Sobel edge and radial accumulation. Turbulent
  Displace uses value-noise FBM rather than simplex/curl noise. Bevel/LED/JPEG/
  Folded are similarly approximate. These are documented choices for M4.2/M4.3.
- Ripple Dissolve currently fades alpha by the dissolve parameter after UV
  displacement; second-input transitions are future work.
- Compute effects support Half precision only until a storage-texture precision
  negotiation path is added.

## Verification

- Neutral-parameter cases for all eleven compute effects prove dispatch and
  parameter packing by round-tripping a solid color.
- A Deep Glow case proves the four-pass threshold/blur/combine path.
- `lunar_cli --run-golden-tests` includes a `compute-identity` golden scene.
