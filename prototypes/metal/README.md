Feasibility prototypes for the Metal backend, see `doc/MetalBackend.md`.
Throw-away code, with paths as they were when run; to be deleted once
`barney/rtcore/metal` exists.

- `patch-trace-headers.py`: applied to a *copy* of barney-vkn's `barney/`
  directory, replaces the vulkan ray tracing stages and built-ins with ones
  that work from an inline ray query
- `traceMetal.slang`: the single compute kernel that replaces the shader
  binding table (goes into `barney/native/slang/` of that copy)
- `buildPipelines.py`: builds GPU pipelines from compiled `.metallib`s
- `layoutCheck.py`: compares struct layouts on the GPU to those of C++
