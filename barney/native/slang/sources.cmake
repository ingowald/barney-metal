# SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
#
# Created, with assistance from Claude, from files that came with the
# following original copyright:
#
# SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
# CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: Apache-2.0

# slang device code for the vulkan backend; paths are relative to this
# directory. Each file gets compiled into its own SPIR-V module.
set(BARNEY_SLANG_SOURCES
  ../../rtcore/vulkan/slang/util.slang
  generateRays.slang
  shadeRays.slang
  frameBuffer.slang
  envMap.slang
  traceRays.slang
  triangles.slang
  spheres.slang
  cylinders.slang
  capsules.slang
  cones.slang
  mcGrid.slang
  structuredData.slang
  nanovdbMC.slang
  nanovdbMCs.slang
  umeshField.slang
  umeshMC.slang
  blockStructuredField.slang
  blockStructuredMC.slang
)

# for metal all ray tracing programs get compiled into a single compute
# kernel, see traceRaysMetal.slang
set(BARNEY_SLANG_METAL_SOURCES ${BARNEY_SLANG_SOURCES})
list(REMOVE_ITEM BARNEY_SLANG_METAL_SOURCES
  traceRays.slang triangles.slang spheres.slang cylinders.slang
  capsules.slang cones.slang structuredData.slang nanovdbMC.slang
  umeshMC.slang blockStructuredMC.slang)
list(APPEND BARNEY_SLANG_METAL_SOURCES traceRaysMetal.slang)

if (BARNEY_BUILD_VULKAN_LAYOUT_TESTS)
  list(APPEND BARNEY_SLANG_METAL_SOURCES layoutCheck.slang)
  list(APPEND BARNEY_SLANG_SOURCES layoutCheck.slang)
endif()

# '.dev.cu' device programs of the other backends that we have a slang
# version for
set(BARNEY_SLANG_IMPLEMENTED_DEV_SOURCES
  kernels/traceRays.dev.cu
  geometry/Triangles.dev.cu
  geometry/Spheres.dev.cu
  geometry/Cylinders.dev.cu
  geometry/Capsules.dev.cu
  geometry/Cones.dev.cu
  volume/StructuredData.dev.cu
  volume/NanoVDB.dev.cu
  umesh/mc/UMeshMC.dev.cu
  amr/BlockStructuredMC.dev.cu
)
