# Glass in SlopLang

The current engine and the glass tuner link two native Kern tasks and a scalar backend on Linux x86-64. The normal build needs no Kern installation, Python runtime for the model, compiler download or JIT.

## Selection and rollback

The C++ target triple selects the Linux x86-64 SysV host, including when cross-compiling. It checks CPU features before selecting the direct backend. Set `VETRO_GLASS_BACKEND=stream` before startup to keep the original Kern stream for all calls. Other targets, including x32, link the Rust model directly. A different GPU does not change this selection. The compositor still needs a compatible engine pin and its usual graphics support. Only the Hyprland 0.57.2 pin has been validated with this change. Older pins retain their original engine.

Set `VETRO_GLASS_BACKEND=rust` in the environment of Hyprland or the tuner **before starting it** to bypass the native CPU modules. Each process reads the setting once. To omit the modules at build time run `VETRO_GLASS_BACKEND=rust engine/build.sh --force` from the repository root. Unset the variable and force another build to restore automatic selection. Restart the process after replacing the library.

## What runs where

[operations.inc](operations.inc) lists the 31 intercepted C ABI functions. The linker resolves the original definitions separately for fallback and comparison.

* [passes.kn](passes.kn), [model.kn](model.kn), [quartz.kn](quartz.kn) and [light.kn](light.kn) compute render bounds, frost passes, model parameters and changes, theme and rim values, tuning and color uniforms.
* [lens.kn](lens.kn) computes the 1,024-entry lens texture and scale. [shape.kn](shape.kn) evaluates declared shapes and unions.
* [motion.kn](motion.kn) and [wobble.kn](wobble.kn) update springs, elastic movement and deformation meshes.
* [scan.kn](scan.kn) finds connected components, rectangular interiors and fit bytes from the GPU cell map. [wanted.kn](wanted.kn) merges panes and keeps interior order.

The C++ adapter packs arguments and copies results into the existing ABI. Unsupported requests, invalid buffers, task failures and allocation failures take the original implementation. Native limits include four samples per union, 20 known panes per merge, 128 detected patches, 4,194,304 cells and a 64 by 64 mesh. Large maps use a fresh sparse anonymous mapping of about 120 MiB. Small requests use stack storage.

The [fragment target](fragment/README.md) generates all 19 fragment programs and a specialized variant. Rust handles preset resolution and storage, text parsing, metadata and material constants. C++ handles Hyprland and graphics resources. OpenGL runs the shaders. The desktop shell, daemons, widgets and GTK interface keep their existing runtimes.

## Reproduce

Run these commands from the repository root on Linux x86-64. The separate compiler is needed only to change or verify the modules.

```sh
git clone https://github.com/ParkerrDev/slop-lang.git ../kern-compiler
git -C ../kern-compiler checkout --detach 3dc3bfb642e017fc3d70bb1b2728981e9aad35a1
make -C ../kern-compiler slop
make -C engine kern-verify KERN_ROOT="$PWD/../kern-compiler"
make -C engine kern-test
make -C engine build/kern/bench
VETRO_GLASS_BACKEND=kern engine/build/kern/bench > engine/build/kern/rounds.csv
python3 engine/kern/bench/summary.py < engine/build/kern/rounds.csv
```

After editing Kern sources use `kern-rebuild` with the same compiler. Commit both modules, the generated pane code and scalar header, and the checksums together. CI recompiles, audits and byte-compares them. The normal build verifies the recorded SHA-256 digests before embedding the trusted machine code. The numeric front end and host under [numeric](numeric/) are the reusable extension from the local Kern change d620db1. They lower decimal constants to binary64 bits and type-check math imports whose implementations use host libm. There is no runtime file loading.

The pure tap limit has a separate specification. Synthesis reduced the conditional implementation to `clamp(x,1,48)`. Standalone code shrank from 605 to 580 bytes on x86 and 700 to 636 on Arm. Changing the cap to 47 produced a counterexample at 48. This proof applies to the helper. The floating-point and stateful tasks use differential tests.

## Direct numeric calls

The optional Kern scalar compiler in [numeric/scalar.py](numeric/scalar.py) checks each procedure in a standalone stream task and audits the resulting module. It also emits [scalar.hpp](scalar.hpp) for the system C++ compiler. The typed calls avoid setting up a stream, clearing the task storage and moving every math operation through a callback. Kern source defines all three algorithms. The generated code shares the C++ toolchain with the host. This comparison includes code generation and algorithm choices.

[scalar/frost.kn](scalar/frost.kn) and [scalar/sample.kn](scalar/sample.kn) use power-of-two reciprocals and floating-point grid coordinates. [scalar/spring.kn](scalar/spring.kn) evaluates the same three damped spring equations. The backend uses the math library for sine and cosine. For exponential arguments between -0.5 and 0.5 it uses a 193-entry table, explicit fused operations and a fifth-degree polynomial adapted from [Arm optimized-routines](https://github.com/ARM-software/optimized-routines/tree/9784b5797163a178338527ffc1bfff469ff9067b/math/scalar) under its [MIT license](numeric/ARM-LICENSE). Other arguments call the host exponential. No benchmark inputs, spring coefficients or results are cached.

The separately compiled object runs only after AVX2, FMA and three sensitive exponential results pass host checks. These probes cannot prove bit identity with every libm. Out-of-domain requests use the stream code. The pane detector also uses the optimized path. The other 27 operations continue to use the same Kern modules. The public spring step is a model API. The plugin currently uses the pane operations in its renderer.

## Pane detection

On the direct backend, SlopLang compiles the checked pane task ahead of time. [numeric/map.py](numeric/map.py) adds the binary64 math and wire operations to the compiler's checked C output. The system C compiler builds [map.inc](map.inc) with floating-point contraction disabled. The host discards incomplete transfers and restores the caller's floating-point environment on success or failure. Stream mode runs the same source through the original module.

Run the paired benchmark on Linux x86-64 from the repository root.

```sh
make -C engine build/kern/maps
for seed in 51319 85001; do
    taskset -c 2 engine/build/kern/maps "$seed" > "engine/build/kern/maps-$seed.csv"
done
```

Each scene gets two warm-ups and 24 alternating pairs of four calls per backend, including arena allocation and release. Each pair compares the full output bytes. Across both seeds on the Core i9-14900HX, the optimized task won all 288 pairs. For seed 51319 the median time on a dense 320 by 200 cell map fell from 6.32 ms to 1.90 ms. Median paired speedups ranged from 1.36 times on empty maps to 3.32 times on dense maps. The observer reported CPU pressure and throttling. These timings exclude GPU work, readback and the C++ adapter.

## CPU measurements

The goal was lower median time than every baseline on each original workload with identical output bytes. Tests used Linux x86-64 on a Core i9-14900HX, logical CPU 2, GCC 16.2.1 and Rust 1.99.0. Reference source was Vetro `aff9e30`. The scalar extension was Kern `db30f4a`. Each round visits the four implementations in rotating order. After one warm-up, 24 rounds each process 2,048 seeded inputs 64 times. The harness compares each final batch byte for byte with Rust outside the timer. It calls the production ABI, including selection, checks and output writes.

Median nanoseconds per input for seed 1701, lower is better. The first two columns use the original baselines. The last two target AVX2 and FMA for all implementations.

| Implementation | Pane | Spring | Pane, matched CPU | Spring, matched CPU |
| --- | ---: | ---: | ---: | ---: |
| Kern | 10.38 | 11.68 | 10.44 | 11.47 |
| C++23 | 23.69 | 13.98 | 15.16 | 12.93 |
| C17 | 28.34 | 13.87 | 18.19 | 13.87 |
| Rust | 41.10 | 17.45 | 25.41 | 38.50 |

The original C and C++ comparison routines cover finite inputs with `-O3 -ffp-contract=off`. The matched build adds the same `-fno-math-errno -fno-plt -mavx2 -mfma -mprefer-vector-width=128` as the scalar backend. Rust uses the existing locked release library, rebuilt with `-C target-feature=+avx2,+fma` for the matched run. The faster Rust spring result came from the standard build. Its slowdown under the additional flags has not been isolated.

The original Kern stream measured 285.99 ns for a pane and 103.86 ns for a spring in a separate baseline run. The matched CPU interquartile ranges for direct Kern were 10.25 to 10.73 ns and 11.34 to 12.07 ns. On held-out seeds 24681357 and 45678901 Kern beat all three competitors in 48 of 48 matched CPU rounds per workload. The second held-out run had wide variation, with 10.15 to 19.41 ns and 11.05 to 18.19 ns interquartile ranges. No samples were removed. The observer reported throttling and memory pressure. No power claim, independent evaluation or whole-desktop speedup follows from this result.

Run both comparisons on an AVX2 and FMA host from the repository root. The second executable explicitly targets those features.

```sh
make -C engine build/kern/bench build/kern/equal
for seed in 1701 24681357 45678901; do
    for name in bench equal; do
        file="engine/build/kern/$name-$seed.csv"
        VETRO_GLASS_BACKEND=kern taskset -c 2 "engine/build/kern/$name" "$seed" > "$file"
        python3 engine/kern/bench/summary.py < "$file"
    done
done
```

Kern synthesis enumerated table radii 24, 48, 96, 192, 384 and 768 with seed 1 and budget 6. Each trial passed the differential tests. The objective minimized table bytes among candidates within 3% of the best median spring time relative to the fastest competitor in each of 72 training rounds. Radius 96 was the smallest eligible choice at 3,088 bytes. Only seed 1701 was used in that search.

## Regression checks

The suite compares 333,034 outputs for each of automatic, stream-only and Rust modes. This includes 50,000 extra groups of boundary cases for the three direct operations. GCC and Clang passed all three configurations. The automatic tests counted 169,552 direct calls. The stream override and an emulated Nehalem CPU each counted zero direct calls and passed the same comparisons.

The earlier CPU-only Hyprland 0.57.2 build used `de4edd4`. A fresh install in an isolated home passed the installer's version check. The stripped plugin grew by 8,592 bytes from the previous stream build. Eight screenshots of the same static scene across two loads of each plugin were byte-identical on nested Hyprland at 2560 by 1600 and scale 1.6.
