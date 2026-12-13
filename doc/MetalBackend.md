# Metal backend: state, and how to follow upstream

Goal: run barney on Apple GPUs through Metal, with device code in
[slang](https://shader-slang.org), in the same way
[barney-vkn](https://github.com/vulkanite/barney-vkn) does for Vulkan.

## Sync state

| | Repository, branch | Commit |
|---|---|---|
| **Upstream barney** (base of this project) | https://github.com/ingowald/barney, `iw/kill-multi-rtc` | `f050ad2c` (2026-12-12) |
| **barney-vkn** (reference for slang code) | https://github.com/vulkanite/barney-vkn, `main` | `987e7a6` (2026-12-12) |

Ported from upstream since then: nothing yet; the base is current.

barney-vkn is itself a git descendant of `iw/kill-multi-rtc`: it contains
everything up to `0100cb9c`, and has ported `bnUnusableReason()` (`f050ad2c`)
by hand. It does not have `dbce3b89` (device extension lists in C++).

Update this table in the same commit as any port. To see what is new:

```sh
git fetch https://github.com/ingowald/barney iw/kill-multi-rtc
git log --oneline f050ad2c..FETCH_HEAD
git diff f050ad2c..FETCH_HEAD -- barney/native barney/rtcore
```

### Port log

| Upstream commits | Ported in | Notes (skipped, or done differently) |
|---|---|---|
| *(none yet)* | | |

## Building on a mac

Dependencies are installed into `~/opt`. The ANARI SDK is at commit
`e0e371d1198dc5e00b704a6556cf9ade34c72bf6`, same as for the pynari wheels.

```sh
cmake -S . -B <build> -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DBARNEY_BACKEND_CPU=ON -DBARNEY_BACKEND_OPTIX=OFF \
  -DCMAKE_PREFIX_PATH=$HOME/opt
```

The CPU backend builds and runs on Apple Silicon without any changes, and is
the local reference to compare images to. In the `default` group of
tbench-barney 20 of 21 tests run (fast mode); `tamr-silcc` fails with "not yet
implemented", the AMR problem that barney-vkn's documentation describes.

## Feasibility results (2026-12-13, Apple M5, macOS 26.6, slang 2026.24, Xcode 27.2)

Verified, using barney-vkn's slang code:

- All but one of its device code modules compile to Metal. The exception is
  `nanovdbMCs.slang`, which uses `double`; Metal does not have that.
- Slang translates inline `RayQuery` to Metal's `intersection_query`. The ray
  tracing programs for *all* geometry and volume types were compiled into one
  compute kernel that way, and Metal builds a pipeline from that.
- All 307 struct sizes and member offsets in `layouts.inl` are the same on the
  GPU and in C++.

NOT verified yet:

- No ray has been traced, and no image been rendered, with any of this.
- Performance. Building the pipeline of the all-in-one kernel takes 9.5
  seconds the first time.

## Design notes

- **No shader binding table.** Metal has none, but barney does not need one:
  its programs have no payload, and find everything through pointers. A single
  compute kernel traces the rays, and for each candidate hit looks up the
  geometry's record by instance and geometry index, then switches over its type.
- HLSL's ray tracing built-ins (`PrimitiveIndex()`, `RayTCurrent()`, ...) come
  from a state struct that this kernel fills in, so geometry programs do not
  have to change.
- Metal binds the acceleration structure as a resource; unlike in Vulkan it
  can't come from an address in `OptixGlobals`. The host has to look it up from
  the `AccelHandle` at launch.
- Memory that is only reached through pointers has to be made resident
  explicitly (`useResource`, or a residency set).
- There is no SPIR-V float control mode; check which math mode (`fast` is the
  default) keeps infinities and NaNs intact.
- There is no denoiser.
