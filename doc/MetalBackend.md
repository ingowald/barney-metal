# Metal backend: state, and how to follow upstream

Goal: run barney on Apple GPUs through Metal, with device code in
[slang](https://shader-slang.org), in the same way
[barney-vkn](https://github.com/vulkanite/barney-vkn) does for Vulkan.

## Sync state

| | Repository, branch | Commit |
|---|---|---|
| **Upstream barney** (base of this project) | https://github.com/ingowald/barney, `iw/pynari-wheels` (until 2026-12-13: `iw/kill-multi-rtc`), which follows `iw/next-main` | `b6532bb4` (2026-12-30) |
| **barney-vkn** (what `pynari-vulkan` embeds, and where all Vulkan and shared slang work happens) | https://github.com/vulkanite/barney-vkn, `main` | `f61b1959` (2026-12-30) |

Both are **merged**, so `git log main..<branch>` shows what is new. The
`iw/vulkan` branch of barney is obsolete: do not follow it any more, use barney-vkn.

The first merge was barney-vkn `987e7a6` (it is a git descendant
of `iw/kill-multi-rtc`, so git knows the common history). That merge only took
what is new in barney-vkn: the slang device code, `rtcore/vulkan`, and a few
fixes. All of upstream's other backends, and upstream's `barney/anari`, were
kept as they are in `f050ad2c`. To follow barney-vkn, look at
`git log 987e7a6..` there, and merge or port in the same way.

Update this table in the same commit as any port. To see what is new:

```sh
git fetch https://github.com/ingowald/barney iw/pynari-wheels
git log --oneline main..FETCH_HEAD
git diff main...FETCH_HEAD -- barney/native barney/rtcore
```

### Port log

| Upstream commits | Ported in | Notes (skipped, or done differently) |
|---|---|---|
| `iw/vulkan` `124184fb`..`f86c1c6c` | merge | `BARNEY_ANARI_LIBRARY_NAME` is taken over, but defaults to `barney` here, not `barney_vkn`: pynari refers to the backends as `barney_metal` and `barney_cpu` |
| barney-vkn `0f6214d3` | merge | explicit `upload()`/`download()`; also done for metal and cpu |
| `iw/kill-multi-rtc` `1f728a9c` | merge | geometry fixes; were already in here, from barney-vkn |
| `iw/next-main` `1f728a9c`..`b6532bb4`, barney-vkn `f61b1959` | merge | new ray queue, transparency, packed BSDF, ROI, env map visibility: all slang code as in barney-vkn. `traceRaysMetal.slang` has to do what the new `traceRays.slang` does: reset the hits if `initHits` is set, and take tMax from the hits rather than the ray, because programs now write hits directly into them (without this, all images were garbage). `metal.cmake` passes `BARNEY_MAX_TRANSPARENCY_STEPS` to slangc. `metal_layouts` checks 318 sizes and offsets |

## Building on a mac

Needs macOS 15 or newer on Apple Silicon, Xcode with its Metal toolchain
(`xcodebuild -downloadComponent MetalToolchain`), `slangc` in the path (or
`-DCMAKE_SLANG_COMPILER=...`), and the ANARI SDK. The latter is at commit
`e0e371d1198dc5e00b704a6556cf9ade34c72bf6`, same as for the pynari wheels, and
installed into `~/opt`.

```sh
cmake -S . -B <build> -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DBARNEY_BACKEND_METAL=ON -DBARNEY_BACKEND_CPU=ON \
  -DCMAKE_PREFIX_PATH=$HOME/opt
```

On a mac the metal backend is on, and OptiX off, by default. This creates
`libanari_library_barney_metal.dylib`, so select it with
`ANARI_LIBRARY=barney_metal`. Mind that macOS removes `DYLD_LIBRARY_PATH` when
starting anything in `/usr/bin` (`env`, `time`, ...).

With `-DBARNEY_BUILD_VULKAN_LAYOUT_TESTS=ON` this also builds `metal_layouts`,
which checks that slang and C++ agree on all struct layouts. Run that after any
change to a struct that is shared with device code.

## How it works

Device code: `rtcore/metal.cmake` compiles the slang files to Metal source, then
to `.metallib`s that get embedded into the library. The slang code is the same
as for Vulkan; where it has to differ there is an `#if BARNEY_RTC_METAL`.

Host code: `rtcore/metal/MetalContext` is a thin abstraction that plays the role
that OWL has for OptiX, and vulkanite for Vulkan. It is the only file that uses
the Metal API. Everything else in `rtcore/metal` implements barney's `rtc::`
interface on top of that, and is close to `rtcore/vulkan`.

- **No shader binding table.** A single compute kernel
  (`native/slang/traceRaysMetal.slang`) traces the rays with inline ray queries.
  For each candidate hit it looks up the geometry's record by instance and
  geometry index, then switches over its type. To add a user geometry type, add
  it to `native/slang/userGeomTypes.inl`, and include its slang file there.
- HLSL's ray tracing built-ins (`PrimitiveIndex()`, `RayTCurrent()`, ...) come
  from a state struct that this kernel fills in, see
  `rtcore/metal/slang/trace.slang.h`. Mind that `IgnoreHit()` returns there.
- Acceleration structures are passed by pointer to their resource ID, so an
  `AccelHandle` is just an address as in all other backends.
- All memory is in shared buffers, and in one residency set. Addresses are GPU
  addresses. These cannot be told from host addresses, so `copy()` is for
  device to device only; everything else has to use `upload()` or `download()`.
- Launches are asynchronous, but in order.
- Math mode is `relaxed`, not the default `fast`, because the latter assumes
  that there are no infinities and NaNs, and barney uses both.

### Pitfalls when compiling slang to Metal

None of these give an error or a warning:

- `InterlockedCompareExchange` becomes a *weak* compare-exchange, which may fail
  even if the returned value is the expected one. The usual
  `if (found == expected) return;` then loses updates.
- `&ptr->lower.x`, the address of a vector's component, becomes the address of a
  temporary copy. Cast the pointer to `float *` instead.
- There is no `double`. `nanovdbMCs.slang` uses floats, and wider error bounds.

## Not done yet

- No denoiser.
- Single GPU only; no MPI tests have been run.
- The pipeline for tracing rays takes several seconds to build when the OS does
  not have it in its cache, as it has all geometry types in it.
- Textures are filtered in software, same as on Vulkan.

## Test results (2026-12-13, Apple M5, macOS 26.6, slang 2026.24, Xcode 27.2)

Images cannot be compared pixel by pixel, because each backend gets different
noise. So we compare averages over blocks of pixels: for noise, the difference
goes down by about 4x to 8x from 1x1 to 8x8 blocks, and again to 32x32; for
actual errors it does not.

- **tbench-barney, `default` group:** all 21 scenes render, and match. Reference
  is the CPU backend (same samples per pixel; 20 scenes), and OptiX built from
  the same commit (64 samples; all 21). Mind that a test being "ok" in `tbench.py`
  only means that it did not crash.
  - In noisy scenes OptiX is up to 6% brighter than Metal (`sponza`), but Metal
    has the same mean as the CPU at the same samples per pixel. With 1024
    samples most of that is gone (`sponza`: 1%). `vmd-orga` keeps a difference
    of 0.5% between OptiX and both Metal and CPU; cause not known.
  - The `dlaf-1m` and `frame010` gold images are about 3% darker than what
    *any* backend renders today, so are likely from an older version.
  - `tamr-silcc` (AMR) does not work on the CPU backend, see
    https://github.com/NVIDIA/barney/issues/109.
- **pynari samples:** all match the CPU, except for
  - `sampler-image3d*`: black on the CPU, which does not have normalized 3D
    textures. Metal matches OptiX.
  - `sample03-isosurface`: two surfaces that are within the same ray marching
    step get the exact same distance, so it depends on the backend which one is
    visible. Metal matches OptiX. (Low priority, not looked into further.)
  - `sample06` needs `mpi4py`, and was not run.
- **NanoVDB:** `tests/nanovdb_ingestion.cpp` passes the same 11 checks on Metal
  and CPU, including the analytical transmittance ones, then stops with "in-place
  edit must change the image" on both. (On a mac it needs a patched copy of
  `GridBuilder.h`, because clang rejects `LeafNode::isActive`.)
- **Struct layouts:** 307 sizes and offsets checked, no mismatches.
- The merge did not change any CPU image, and OptiX still builds and works.
