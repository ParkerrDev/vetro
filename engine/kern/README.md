# Glass in Kern

The current engine and the glass tuner link two native Kern tasks on Linux x86-64. The normal build needs no Kern installation, Python runtime for the model, compiler download or JIT. The checked-in modules add about 138 KiB to the stripped plugin on the reference build.

## Selection and rollback

The C++ target triple selects the Linux x86-64 SysV host, including when cross-compiling. It uses the baseline ISA. Other targets, including x32, link the Rust model directly. A different GPU does not change this selection. The compositor still needs a compatible engine pin and its usual graphics support. Only the Hyprland 0.57.2 pin has been validated with this change. Older pins retain their original engine.

Set `VETRO_GLASS_BACKEND=rust` in the environment of Hyprland or the tuner **before starting it** to bypass Kern. Each process reads the setting once. To omit the modules at build time run `VETRO_GLASS_BACKEND=rust engine/build.sh --force` from the repository root. Unset the variable and force another build to restore automatic selection. Restart the process after replacing the library.

## What runs where

[operations.inc](operations.inc) lists the 31 intercepted C ABI functions. The linker resolves the original definitions separately for fallback and comparison.

* [passes.kn](passes.kn), [model.kn](model.kn), [quartz.kn](quartz.kn) and [light.kn](light.kn) compute render bounds, frost passes, model parameters and changes, theme and rim values, tuning and color uniforms.
* [lens.kn](lens.kn) computes the 1,024-entry lens texture and scale. [shape.kn](shape.kn) evaluates declared shapes and unions.
* [motion.kn](motion.kn) and [wobble.kn](wobble.kn) update springs, elastic movement and deformation meshes.
* [scan.kn](scan.kn) finds connected components, rectangular interiors and fit bytes from the GPU cell map. [wanted.kn](wanted.kn) merges panes and keeps interior order.

The C++ adapter packs arguments and copies results into the existing ABI. Unsupported requests, invalid buffers, task failures and allocation failures take the original implementation. Native limits include four samples per union, 20 known panes per merge, 128 detected patches, 4,194,304 cells and a 64 by 64 mesh. Large maps use a fresh sparse anonymous mapping of about 120 MiB. Small requests use stack storage.

Rust still handles preset resolution and storage, text parsing, metadata and shader sources. C++ handles Hyprland and graphics resources. OpenGL runs the shaders. The desktop shell, daemons, widgets and GTK interface keep their existing runtimes.

## Reproduce

Run these commands from the repository root on Linux x86-64. The separate compiler is needed only to change or verify the modules.

```sh
git clone https://github.com/ParkerrDev/kern.git ../kern-compiler
git -C ../kern-compiler checkout --detach 0bc4d7e59fa35cb8b9a76a072b86fafab68cb9bc
make -C ../kern-compiler kern
make -C engine kern-verify KERN_ROOT="$PWD/../kern-compiler"
make -C engine kern-test
make -C engine build/kern/bench
VETRO_GLASS_BACKEND=kern engine/build/kern/bench > engine/build/kern/rounds.csv
python3 engine/kern/bench/summary.py < engine/build/kern/rounds.csv
```

After editing Kern sources use `kern-rebuild` with the same compiler. Commit both modules and the checksums together. CI recompiles, audits and byte-compares them. The normal build verifies the recorded SHA-256 digests before embedding the trusted machine code. The numeric front end and host under [numeric](numeric/) are the reusable extension from the local Kern change d620db1. They lower decimal constants to binary64 bits and type-check math imports whose implementations use host libm. There is no runtime file loading.

The pure tap limit has a separate specification. Synthesis reduced the conditional implementation to `clamp(x,1,48)`. Standalone code shrank from 605 to 580 bytes on x86 and 700 to 636 on Arm. Changing the cap to 47 produced a counterexample at 48. This proof applies to the helper. The floating-point and stateful tasks use differential tests.

## Measurements

Reference source [f9a3d86](https://github.com/ParkerrDev/vetro/commit/f9a3d8698740e9844331827a796f27d6565ec3c9), Core i9-14900HX, Linux x86-64, GCC 16.2.1 and Rust 1.99.0. The benchmark ran on logical CPU 2. Times are nanoseconds per input, with the inclusive interquartile range in parentheses. Lower is better.

| Implementation | Frost plan and sample rectangle | Spring step |
| --- | ---: | ---: |
| Kern | 327.86 (326.41 to 330.39) | 117.30 (116.70 to 118.07) |
| C++23 | 23.52 (23.26 to 23.89) | 13.35 (13.22 to 13.55) |
| C17 | 28.35 (27.97 to 28.60) | 13.94 (13.76 to 14.17) |
| Rust | 40.02 (39.75 to 40.62) | 17.41 (17.14 to 17.76) |

One warm-up round and 24 timed rounds rotate execution order. Each sample processes 2,048 seeded inputs 64 times and checks the final output bytes against Rust outside the timer. The C and C++ comparison functions cover this finite domain at `-O3 -ffp-contract=off`. Rust uses the existing locked release library. Kern includes the production ABI adapter and native stream host at `-O2`, including per-call zeroing, packing and callbacks. These small calls cost substantially more in Kern. They do not measure whole desktop performance. The observer recorded CPU and I/O pressure and an increase in the throttle counter. Energy readings were unavailable.

A separate short desktop run used a 2560 by 1600 nested Hyprland 0.57.2 at scale 1.6, the animated desk scene and the regular dark preset. Two three-second samples per build in reference, Kern, Kern, reference order yielded 214 to 216 frames each. The sums of the three model GPU stage timers were 1.11 and 1.16 ms for the reference and 1.23 and 1.33 ms for Kern. These timers cover GPU work and varied between runs. They cannot isolate CPU language overhead.

## Installation and regression checks

The 0.57.2 pin builds commit `37be23f`. A fresh local installation with cached Cargo dependencies took 24.86 s and produced a 3,295,928-byte stripped plugin. Under the same build script the reference took 25.35 s and produced 3,154,360 bytes. Peak RSS of the largest child was 849,992 KiB and 849,192 KiB respectively. These are single builds with eight jobs, so the timing difference is inconclusive.

The deterministic suite compares 10,000 geometry and motion cases, 10,000 settings cases, 300 cell maps and 300 pane merges against the original Rust ABI. Both configurations matched all 183,034 output comparisons. The native pass counted 181,527 task calls and 300 map calls. The override counted zero. The comparison includes error handling and requests beyond native limits.

In an isolated compositor, the installed plugin and the original produced identical screenshots on output transforms 1, 3, 5 and 7. Pane geometry matched by layer on all five transforms tested. A normal view captured after rotating back differed from a fresh view by up to two levels per color channel. The same discrepancy appeared with the original on both sides. Holding the normal scene fixed across two loads of each plugin produced eight byte-identical screenshots.
