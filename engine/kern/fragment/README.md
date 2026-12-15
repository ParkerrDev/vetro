# SlopLang glass shaders

Edit the 19 fragment programs here and the shared `layered.pig` library. The optional fragment front end and native layout pass are vendored from SlopLang commit `1119e58`. This extension has its own parser. The standard SlopLang compiler builds `layout.pig` and the CPU modules. Hardware drivers compile the emitted GLSL ES 3.00.

From the engine directory use `make fragment-rebuild KERN_ROOT=/path/to/compiler` to regenerate the model templates, classic shader header and tuned variant. The reproducibility check in `make kern-verify` compares every output. Run `make test` with glslangValidator installed to check all 20 final shader programs after Rust fills the shared library and material constants.

## Draw selection

The layout pass computes word offsets from the same std140 declarations used by the shader. Eight `zero` directives in [quartz27.pig](quartz27.pig) specify the material fields needed to omit shadow, bleed, blur fill, holding tone and outer refraction. The host checks all eight values on each draw. It uses the full shader when any differs or the optional shader failed to link. A test varies every word independently, including negative and nonfinite values.

On a fully covered layer pixel beyond the glow, hairline and soft light, the inner lens reaches its plateau. Once its clamped argument reaches one, both displacement and dispersion vanish. The short path keeps the same blur, grading, tint, lift, opacity and clipping. It excludes analytical windows and masked cards. Derivative width is computed before lanes diverge. Near the edge, the reverse dispersion sweep reuses the face sample for position zero. Field normals beyond the precision band have zero interpolation weight.

The optional GPU target is independent of CPU dispatch. To restore the old GPU implementation, rebuild the prior engine revision. The Rust override changes only CPU selection.

## Measure

Use two trusted plugin binaries built for the same Hyprland ABI. From the repository root on the test machine with agent-ws, jq and DRM render accounting installed, run the following commands. Each creates and closes an isolated desk.

```sh
engine/tests/regress/fragments.sh "$reference" "$candidate"
XRAY=1 BATCHES=3 engine/tests/regress/fragments.sh "$reference" "$candidate"
SCENE=desk BATCHES=1 engine/tests/regress/fragments.sh "$reference" "$candidate"
XRAY=1 SCENE=desk BATCHES=1 engine/tests/regress/fragments.sh "$reference" "$candidate"
```

The timed scene animates five layers at 2560 by 1600, scale 1.6. The default uses the tuned material and live frame. XRAY uses the wallpaper backdrop. Adjacent plugin loads form matched pairs in alternating order. Each sample measures two seconds after warmup. Vetro time sums field, sampling and glass GPU timers. Compositor time divides DRM render nanoseconds by frame count, including other rendering. The script requires all five draws per frame. Static runs compare two PNGs per load byte for byte. These are warm-cache scene tests. They do not measure first launch, windows, navigation or battery life.

The [dispersion search](../bench/dispersion.pig) enumerates six reverse sweep schedules. For the four-fetch face filter, reusing the center cuts the dispersed case from 32 to 28 texture reads. The objective counts texture fetches. The time comparison tests the combined changes.
