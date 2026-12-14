# SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
#
# Created, with assistance from Claude, from files that came with the
# following original copyright:
#
# SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
# CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: Apache-2.0

add_library(barney_rtc_metal STATIC
  MetalContext.h
  MetalContext.mm
  Device.h
  Device.cpp
  Compute.cpp
  ComputeInterface.h
  TraceInterface.h
  Buffer.h
  Buffer.cpp
  Texture.h
  Texture.cpp
  Geom.h
  Geom.cpp
  Group.h
  Group.cpp
  Denoiser.h
  # software half type, as used in the native layer
  ../common/Float16.h
  ../common/Float16.cpp
)
set_source_files_properties(MetalContext.mm PROPERTIES
  COMPILE_OPTIONS "-fobjc-arc")
target_link_libraries(barney_rtc_metal
  PUBLIC
  barney_config_metal
  $<BUILD_INTERFACE:cuBQL_cpu_float3_static>
  "-framework Metal"
  "-framework Foundation"
)
# add current list dir so barney native can find/include barney_rtc.h
# without having to know which rtc directory is being used.
target_include_directories(barney_rtc_metal PUBLIC
  ${CMAKE_CURRENT_LIST_DIR}
)
rtc_library_properties(barney_rtc_metal)
