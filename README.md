![](samples/collage-triangles.jpg)

# Barney-VKN: A Vulkan Port of the NVIDIA Barney Path Tracer

*IMPORTANT*: Barney (the original is available at
https://github.com/NVIDIA/barney.git) is data parallel path tracer for
the ANARI API, developed and maintained by NVIDIA. This repository is
a "community" port of this project to Vulkan, so a few things are
important to point out:

- *Question: Is this a NVIDIA Project?* No, it is not. The original
  Barney is developed and maintained by NVIDIA, but this project is
  not. There is and will be no promise - express or implied - that
  anybody will fix issues that get reported here.
  
- *How does this project relate to upstream Barney?* This is a *port*
  of Barney; it is not a separate project (it will stive to have the
  same functionality as Barney, where possible), but neither is it
  just a feature branch. While upstream Barney can rely on "plain" C++
  for device code, and use that in both CUDA, HIP, OptiX, or on the
  CPU - but Vulkan requires `slang` for device code, so we *cannot*
  maintain a one-to-one source compatibility of device code. The only
  way going forward for this port is that whatever changes to upstream
  Barney happen, we (or better, Claude) will have to re-port all these
  changes to this repository. For that reason we will still track the
  upstream (to more easily track what changed upstream), but otherwise
  this is a "permanent" fork that will never get upstreamed.
  
- *What if I have feature requests or PRs that contribute something
  new?* This is a community project, and thus relies on community
  contributions, so PRs are more than welcome. However - without any
  means up ever 'upstreaming' anything back to mainline barney (see
  previous note) the only hope of ever maintaining a semblance of
  feature parity between these projects is if all actual "feature"
  additions will first get applied to upstream Barney, and then
  downstreamed here via the "cuda to slang vis claude" mechanism
  described above. As such, for any request, please triage as follows:
  First, If it is a feature request, bugfix, or improvements that
  should apply to barney itself, please file ot barney
  upstream. Second, if it is a vulkan-specific fix that would best be
  applied in `vulkanite` (the OWL-like library I used for the device
  backend), please file to https://github.com/vulkanite/vulkanite.com.  Third, only if neither of these two apply - e.g., a claude
  cuda-to-slang port of something from upstream, should it get filed i
  this repo.
  
- *How stable is this supposed to be?* This project was created with
  `vulkanite` (https://github.com/vulkanite/vulkanite.com). This
  project itself is still prototypical, and even if it wasn't, the
  stabilty of different vendors' vulkan drivers (in partiular for such
  complex device code as used in this project) can vary. However, this
  project has been test-run across a non-trivial suite of barney test
  cases, and across both NVIDIA cards (4070, 5070, Turing-RTX8000), a
  AMD Radeon RX 7900 GRE, and a Intel Arc 770. Note vulkanite requires
  a Vulkan device with hardware ray tracing capabilities; so this will
  probably require a discrete GPU to run.
  
Anything below is from upstream Barney's README file; please read
anything it says under the comments we have just made.



# Barney - A Multi-GPU (and optionally, Multi-Node) Implementation of the ANARI Rendering API

Build Status:
[![Windows](https://github.com/NVIDIA/barney/actions/workflows/Windows.yml/badge.svg)](https://github.com/NVIDIA/barney/actions/workflows/Windows.yml) 
[![Ubuntu](https://github.com/NVIDIA/barney/actions/workflows/Ubuntu.yml/badge.svg)](https://github.com/NVIDIA/barney/actions/workflows/Ubuntu.yml)


DISCLAIMER: Though Barney has by now reached a stage where it can be
expected to be reasonably stable and complete, it is still under
active development. If you run into bugs, missing features, or simply
broken/outdated documentation please report those at
https://github.com/NVIDIA/barney 

# What is Barney?

Barney is a renderer that implements that ANARI Cross Platform
Rendering API (https://www.khronos.org/anari/). This version of barney
renders through Vulkan, with a native CUDA backend as a reference to check
the Vulkan output against.

### Multi-GPU and Multi-Node Parallel Rendering

Barney is highly scalable, and can be used for both local, single-GPU
rendering (as I do on my laptop on a daily basis), as well as for
parallel rendering on multi-GPU nodes, and even for MPI based
data-replicated and/or data-parallel rendering:

- Single-GPU usage: For single GPU usage Barney works like any other
  ANARI device; multiple GPus or MPI are *not* required to run Barney.

- Multi-GPU: Barney can also make use of more than one GPU. Barney can
  either be used in *explicit* multi-GPU mode (where the ANARI app
  explicitly creates different devices for different GPUs, and then
  "tethers" those using a specific ANARI extension we have introduced
  for this purpose); or it can simply use *automatic* multi-GPU, where
  Barney will simply grab all available GPUs and split the work across
  them.
  
- Multi-Node: For cluster, cloud, or HPC environments Barney also
  supports MPI-parallel rendering (if built with MPI support), in
  which case an MPI-parallel application can use Barney across
  multiple different GPUs and/or nodes.
  
### Data Parallel and/or Data Replicated Rendering

Barney also supports both *data parallel* as well as *data replicated*
rendering: In fully data replicated rendering each GPU (and/or each
node) gets the exact same copy of all the scene content, and different
GPUs render different portions of the final image (ie, this should
make rendering the *same* content *faster*). In fully data parallel
(also sometimes called "distributed") rendering the scene to be
rendered is "distributed" across the different GPUs/nodes, so
different GPUs get different parts of what is logically a single
model; then barney will make sure that each GPU "sees" all content
during rendering (in this mode, Barney will not get faster by adding
more GPUs, but it can render models much larger than what a single GPU
could have rendered). Barney also supports some intermediate modes
where, for example, different nodes work data parallel, but all GPUs
on a given node work data replicated, etc.

### Primarily Focussed on Sci-Vis Content

Barney is primarily intended for the type and size of data one could
encounter in a scientific visualization (sci-vis) content, when used
from tools such as, for example, ParaView. Barney supports all the
typical geometric types required by such applications (triangle
meshes, spheres, cylinders, curves, etc), and also supports the
typical scalar field/volume data types such as structured volumes as
well as Block-Structured AMR and unstructured data (as far as these
are currently supported by ANARI).

### NanoVDB Volume Filtering

The ANARI `nanovdb` spatial field supports Float grids with `filter` set to
exactly `nearest` or `linear` (case-sensitive). Omitting or unsetting the
parameter selects linear, as does any other string, including `cubic`, empty
strings, aliases, and differently cased spellings. Filter-only commits apply
to every volume sharing the field without replacing the application's data.

Cubic reconstruction is deliberately **not supported**: its fallback to linear
is a limitation of Barney's `KHR_SPATIAL_FIELD_NANOVDB` support, not full
extension filtering conformance. See [NanoVDB regression coverage and
limitations](tests/README.nanovdb.md) for verification details.

### Path Tracer

Though clearly focussed on Sci-Vis, Barney is still a pretty capable
ray/path tracer on its own, and will, if scene and material data is
properly set up, also do HRDI environment map lighting, indirect
illumiation, glossy and specular reflection/refraction; depth-of-field
cameras; point-, directional, and to some degree area lights;
volumetric scattering, etc. Barney will clearly not achieve the kind
of correctness or realism that pure global illumination renderers like
Mitsuba or PBRT will be able to achieve; but it is still expected to
behave creditably on typical non-Sci Vis rendering content.

# Building and Running

Barney is not a stand-alone "renderer" or "vis-tool"; it is a library
with an API, and needs other applications to build towards it. As
such, it is never "run" on its own; it also needs to be run from another
application (e.g., `hayStack`, at http://github.org/ingowald/hayStack),
or from any application that supports the ANARI API (see https://www.khronos.org/anari/).


## Dependencies for building Barney

Barney is primarily intended for interactive (multi-)GPU rendering, and
needs a GPU to run; for the Vulkan backend that has to be one with ray
tracing support. MPI-based data parallel rendering is optional. As such,
dependencies depend on what exactly needs to get built:

One way or another, barney requires:

- `cmake`, for building
-  a c++-20 compliant c++ compiler (gcc on linux, visual studio on windows, clang on mac)

- `OWL` (https://github.com/NVIDIA/owl), for its vector math headers, and
  `cuBQL` (https://github.com/NVIDIA/cuBQL). Both get pulled in as git
  submodules, no need to externally get and install.

For the Vulkan backend (on by default; see [doc/VulkanBackend.md](doc/VulkanBackend.md)), it also requires:

- `cmake` 4.0 or newer

- `slangc`, the slang compiler (https://shader-slang.org)

- the Vulkan SDK

- `vulkanite` (https://github.com/vulkanite/vulkanite). Gets pulled in as a git
   submodule, no need to externally get and install.

For the CUDA backend (off by default), it instead requires:

- `CUDA`, version 12 and up.

For MPI-based data-parallel rendering:

- Building requires a working MPI install. *Running* barney
  requires a CUDA-aware MPI, for *building* this should not matter. We 
  typically develop under---and test with OpenMPI---4.1.6 or 5.0, but
  users have reported working with other MPI flavors such as  MPICH.
  On startup barney tests whether MPI can transfer device memory; if the
  last thing you see is `testing MPI transfer of device memory ...`
  (without an `ok`) then your MPI is most likely not CUDA-aware.

## Building Barney

The ANARI build of barney works in pretty much the same way (and with
the same options), but requires a pre-built and installed `ANARI-SDK` from
https://github.com/KhronosGroup/ANARI-SDK. As to the time of this writing,
you need ANARI SDK version 0.15 (or `next_release` branch)

First, build and install the ANARI SDK (https://github.com/KhronosGroup/ANARI-SDK):

``` bash
cd ANARI-SDK
mkdir build
cd build
cmake .. -DCMAKE_INSTALL_PREFIX=<install-dir>
cmake --build .. [ --config Release ]
cmake --install .. [ --config Release ]
```

Then, build barney, using same install dir:
``` bash
cd barney
mkdir build
cd build
cmake .. -DCMAKE_INSTALL_PREFIX=<same-install-dir-as-anari> [options]
cmake --build .. [ --config Release ]
cmake --install .. [ --config Release ]
```

By default Barney builds without MPI support; to enable this add
`-DBARNEY_MPI=ON` to the cmake config command.

By default this builds only the Vulkan backend. To also build the CUDA backend,
add `-DBARNEY_BACKEND_CUDA=ON`; apps can then pick one explicitly by loading
either `barney_vulkan` or `barney_cuda`. If both are enabled then `barney`
uses CUDA where available, and Vulkan otherwise.

# Examples of Supported Geometry and Volume Types 

## Triangle Meshes (including Instances and Color- and Opacity Textures)

Example: PBRT landscape in `miniScene` (http://github.com/ingowald/miniScene) format, 
the 'embree headlight', and the TSDViewer 'TestORB'; all rendering
with HDRI env-map lighting.

![](samples/collage-triangles.jpg)

## Non-Triangular Surface Types for Sci-Vis

Supporting most(all?) of the ANARI non-triangular geometry types: Here
various examples with capsules, spheres, cylinders, cones, and curves.
![](samples/collage-usergeom.jpg)


## Volume Data

Structured Volume Data (`float`, `uint8` and `uint16` are supported,
and any volume can be distributed across different ranks by each rank
having different porions of that volume. `Barney` being intended for
sci-vis, every volume can have its own transfer function.

Here examples 'chest' and 'kingsnake' (both regular structuctured
data, in different input scalar types), and on the right,
'scivis2011', a unstructured mesh volume type inside a
semi-transparent triangular surface.

![](samples/collage-volumes.jpg)


# ANARI / BARNARI

Though `barney` is not *limited to* ANARI (it is its own library, with
its own API), it will also, by default build a (by now reasonably
complete!) `ANARI` "device" that exposes most of barney's
functionality to applications using the ANARI API. If enabled in the
cmake build (it's on by default)---and properly installed via `make
install` or `cmake --install`---this builds a implements an ANARI
device that any ANARI app can load as a ANARI device named
`"barney"`.

Note: To distinguish between the (general) ANARI *API* and the
specific barney-based implementation of this API we typically refer to
this implementation as the `(B)ANARI` device, or simply as `banari`.

## Building BANARI:

- dependencies: `libgtk-3-dev`

- need to get, build, *and install* the ANARI-SDK:
  `https://github.com/KhronosGroup/ANARI-SDK`. Note the SDK *must* be
  installed for barney to properly find it.

- build barney as described above. `BUILD_ANARI` should be on by
  default, so unless explictily disabled this should also build the
  banari device.

## Using BANARI:

The barney devices should be easily usably by any existing ANARI
application by simply loading the `"barney"` device. For those apps
that respect the `ANARI_LIBRARY` environment variable convention you
sohld also be able to just set `ANARI_LIBRARY=barney`, and have the
app load the `"default"` device. 

For data-parallel rendering across multiple collaborating ranks use
the `"mpi"` device subtype. Also see https://arxiv.org/abs/2407.00179
for the conventions on how to properly use data-parallel ANARI (which
barney implements).

# Version History

## v0.10

- major updated to MPI performance
- support for multi-GPU data parallel ANARI using device tethering
- more cuda-like kernel launches across both embree and CPU backends
- updates as required for ANARI 0.15 
- support for CUDA 13
- performance fixes for threading on embree backend
- various fixes throughout

## v0.9.2, 0.9.4, and 0.9.6: 

- various stability fixes and bug fixes in particular relating to
  materials, path tracing, and lighting, as well as on multi-device
  rendering
- closed various missing gaps wrt anari specs (missing formats,
  unsupported parameters, etc)

## v0.9.0

- major rework that allows 'rtcore' abstraction and multiple backends
- support both optix and embree (cpu only) backends
- completely reworked cmake build system (and in particular how stuff
  gets linked)
- reworked install/export/import system, exporting both `barney` and
  `barney_mpi`; should always get used through `find_package(barney)`
  and then linked as import target(s) `barney::barney` and (if found)
  `barney::barney_mpi`
- anari device split into `anari_library_barney` and
  `anari_library_barney_mpi`
- version used for pynari backend that works on all of
  linux/windows/mac and both cpu/gpu
  
Known limitations/issues:
- AMR support currently disabled
- umesh support only support cubql sampler

## v0.8.0

- updated to latest anari 0.12 SDK
- changed cuda arch detection to use 'native' by default, but allowing
  to override on cmdline.
- updated cuda arch detection in owl and cubql so as to allow barney
  to tell them which one to use (so it matches across all projects)
- reworked path tracing (and in particular MIS code) to (mostly-)pass
  a furnace test
