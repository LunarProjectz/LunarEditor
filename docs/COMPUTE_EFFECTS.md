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

## Metadata

Descriptors live beside the shader:

```
shaders/fx/deep_glow.meta.json
shaders/fx/blur_mocurves.meta.json
shaders/fx/edge_rays.meta.json
shaders/fx/unsharp_mask.meta.json
shaders/fx/turbulent_displace.meta.json
shaders/fx/ripple_dissolve.meta.json
```

They use the same schema as M4.1. Parameter order is the runtime contract.
`fx_metadata_test.cpp` pins the descriptor set and parameter counts.

## Clean-room boundaries

- The algorithms are original approximations of the benchmark effects. They are
  not verified AE/plugin bit-exact behavior.
- Deep Glow uses a nine-tap separable blur, not a dual-Kawase mip chain.
  BlurMoCurves uses a uniform tap distribution rather than analytic curve
  distance. Edge Rays uses a Sobel edge and radial accumulation. Turbulent
  Displace uses value-noise FBM rather than simplex/curl noise. These are
  documented implementation choices for M4.2.
- Ripple Dissolve currently fades alpha by the dissolve parameter after UV
  displacement; second-input transitions are future work.
- Compute effects support Half precision only until a storage-texture precision
  negotiation path is added.

## Verification

- Neutral-parameter cases for all six effects prove dispatch and parameter
  packing by round-tripping a solid color.
- A Deep Glow case proves the four-pass threshold/blur/combine path.
- `lunar_cli --run-golden-tests` includes a `compute-identity` golden scene.
