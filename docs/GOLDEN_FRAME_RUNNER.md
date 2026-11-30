# LunarEditor — M3.4 Golden Frame Runner

## CLI

```sh
lunar_cli --render-frame <scene.lunarproj> --frame <N> --out <frame.png>
lunar_cli --run-golden-tests
```

`--render-frame` loads the first comp in the project, converts the integer
frame to exact `TimeTicks`, compiles the M3.2 DAG, executes it with
`RenderExecutor`, and writes an 8-bit RGBA PNG. The display transform is applied
for this output path and the internal target is `RGBA16Float`.

`--run-golden-tests` runs eleven built-in analytic scenes:

| Scene | Content | Target |
|---|---|---|
| `solid-linear` | linear solid background | 8×8, no display transform |
| `ocio-gray` | ACEScg 0.18 grey | 32×32, fixed ACEScg→sRGB |
| `blend-multiply` | Multiply over 0.2 grey | 4×4, linear |
| `alpha-matte` | 50% alpha track matte | 4×4, linear |
| `fused-invert` | fused Invert pixel op | 4×4, linear |
| `compute-identity` | four-pass Deep Glow with zero intensity | 4×4, linear |
| `drop-shadow-neutral` | zero-opacity Drop Shadow | 4×4, linear |
| `bevel-neutral` | zero-intensity Bevel Alpha | 4×4, linear |
| `led-neutral` | zero-intensity LED | 4×4, linear |
| `jpeg-neutral` | zero-amount JPEG Damage | 4×4, linear |
| `folded-neutral` | zero-strength Texture Folded | 4×4, linear |

Each scene is compared against a `LUNARGF1` RGBA8 fixture. PSNR is computed over
the RGB channels with MAX = 1.0; a scene fails below **45.0 dB**. Output reports
the per-scene PSNR and a final count.

## Fixtures

`tests/golden/fixtures/*.rgba` use this little-endian format:

```
magic    "LUNARGF1" (8 bytes)
width    uint32
height   uint32
format   uint32 (0 = RGBA8)
flags    uint32 (bit1 = display-transformed)
payload  width * height * 4 bytes, top-to-bottom, RGBA
```

`tests/golden/generate_fixtures.py` regenerates the analytic fixtures. The
fixtures are not blessed GPU output; they are computed from the known color
math, so a regression cannot silently become the new baseline.

## Test wiring

- `tests/golden` registers the ACEScg-display and linear-solid comparisons as
  CTest entries with the `golden;gpu` labels.
- `lunar_cli.run_golden_tests` exercises all four scenes through the public CLI.
- `lunar_cli.render_frame` renders `tests/golden/fixtures/solid_project.lunarproj`
  and validates the PNG signature.

## Environment overrides

- `LUNAR_SHADER_DIR` overrides the compile-time shader path.
- `LUNAR_GOLDEN_DIR` overrides the compile-time fixture directory.

## Boundaries

- PNG is the only encoded output; EXR/16-bit image export is future work.
- Golden comparisons use the custom raw RGBA8 format rather than PNG/EXR
  references. The comparator already operates on decoded pixels, so adding PNG
  or EXR reference decoding will not change scene definitions.
- The display transform is the fixed ACEScg→sRGB colorimetric path described in
  `docs/SHADERS_IMPLEMENTATION.md`; full OCIO config/ODT baking remains future
  work.
- `--render-frame` supports only nodes implemented by `RenderExecutor`. Scenes
  with media, text/shape, precomp, 3D, ML, plugin, ComputeFX, or M4.1 color
  PixelOps exit with a runtime error instead of fabricating pixels.
- A machine without a Dawn adapter reports a runtime error; CI must run the
  golden gate on a GPU-capable host.
