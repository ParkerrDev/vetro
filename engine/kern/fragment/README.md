# SlopLang glass shaders

Edit the [19 fragment programs](../../crates/glass-core/shaders/slop/) and the shared `layered.pig` library. The optional fragment front end and native layout pass are vendored from SlopLang commit `1119e58`. This extension has its own parser. The standard SlopLang compiler builds `layout.pig` and the CPU modules. Hardware drivers compile the emitted GLSL ES 3.00.

From the engine directory use `make fragment-rebuild KERN_ROOT=/path/to/compiler` to regenerate the model templates, classic shader header and tuned variant. The reproducibility check in `make kern-verify` compares every output. Run `make test` with glslangValidator installed to check all 20 final shader programs after Rust fills the shared library and material constants.

## Draw selection

The layout pass computes word offsets from the same std140 declarations used by the shader. Eight `zero` directives in [quartz27.pig](../../crates/glass-core/shaders/slop/quartz27.pig) specify the material fields needed to omit shadow, bleed, blur fill, holding tone and outer refraction. The host checks all eight values on each draw. It uses the full shader when any differs or the optional shader failed to link. A test varies every word independently, including negative and nonfinite values.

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

## Local results

The Hyprland 0.57.2 pin selects `9ab13c8`. On the i9-14900HX test machine, the reference was the installed `de4edd4` plugin. Both builds use the previous native CPU optimizations. Each pair rendered the same five panes covering 1.447 megapixels per frame. No timed loads were discarded.

| Scene | Pairs | Frames | Vetro median ms, reference to new | Median paired saving | Range | Faster pairs |
| --- | ---: | ---: | --- | ---: | --- | ---: |
| Live frame | 12 | 3,650 | 4.775 to 3.959 | 17.15% | 9.33% to 26.52% | 12 |
| X-ray | 6 | 1,842 | 3.548 to 2.917 | 20.39% | 13.15% to 25.25% | 6 |

Across the nested compositor, median paired GPU savings were 4.52% for live frames (8 of 12 faster) and 8.02% with x-ray (5 of 6 faster). GPU time per frame can fall without changing refresh rate. The observer detected CPU throttling and CPU, memory and I/O pressure. Treat these as local measurements. The controlled trials measure the combined effect of the new algorithms and code generation.

The first attempt specialized only preblurred draws, which missed the live-frame scene. Specialization alone produced smaller, variable gains. The final program also skips flat lens work, avoids field filtering past the precision band and reuses the center sample. The six-schedule search used seed 1 and budget 6. Two schedules preserved coverage and order. Candidate 1 was the minimum over that set.

All eight PNGs per static scene matched byte for byte across both builds for tuned live, tuned x-ray, apple27, regular and high_contrast. The clean installer's code and read-only data sections matched the measured plugin. The equal-ISA CPU benchmark with seed 24681357 on core 2 produced the following medians across 24 rounds of 131,072 inputs per implementation. These are separate CPU microbenchmarks.

| ns per call | SlopLang | C++ | C | Rust |
| --- | ---: | ---: | ---: | ---: |
| Pane | 9.74 | 14.12 | 16.92 | 23.82 |
| Spring | 10.85 | 12.16 | 13.18 | 36.19 |
