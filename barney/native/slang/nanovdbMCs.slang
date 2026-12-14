// SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
//
// Created, with assistance from Claude, from files that came with the
// following original copyright:
//
// SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
// CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

/*! \file native/slang/nanovdbMCs.slang Compute kernels that compute
    macro cells for NanoVDB grids; slang version of
    NanoVDBData_computeMCs() in native/volume/NanoVDB.cu, and of
    scalarRange() in native/volume/NanoVDBHelpers.h. This is the only
    device code that uses double precision */

#include "native/slang/mcGrid.slang.h"
#include "native/slang/nanovdb.slang.h"

struct Interval { float lower, upper; };

/*! next larger float */
float nextUp(float f)
{
  if (isNaN(f) || f == BARNEY_INF) return f;
  if (f == 0.f) return asfloat(1u);
  const uint bits = asuint(f);
  return asfloat(f > 0.f ? bits+1 : bits-1);
}
/*! next smaller float */
float nextDown(float f) { return -nextUp(-f); }

#if BARNEY_RTC_METAL
/*! metal does not have doubles. Each of the expressions that get passed
    to down() and up() has a single operation whose result gets rounded,
    which is off by at most half a unit in the last place; so stepping
    to the next float is still conservative */
typedef float real;
#else
typedef double real;
#endif
/*! conservative conversion to float */
float down(real x) { return nextDown(float(x)); }
float up(real x)   { return nextUp(float(x)); }

// Enclose the actual float inverse map, including subtraction, products,
// additions (fused or unfused), centering and clamping. Mapping only index
// blocks to world cells is not conservative under rotations or shear.
range1f scalarRange<BuildType : INanoVDBType>(uint *grid,
                                              vec3i indexLower,
                                              vec3i indexUpper,
                                              real worldLower[3],
                                              real worldUpper[3])
{
  pnanovdb_buf_t buf;
  buf.data = grid;
  const pnanovdb_map_handle_t map = getMap(buf);
  Interval translated[3];
  for (int j=0;j<3;j++) {
    const real ofs = real(pnanovdb_map_get_vecf(buf,map,uint(j)));
    translated[j].lower = down(real(down(worldLower[j])) - ofs);
    translated[j].upper = up(real(up(worldUpper[j])) - ofs);
  }
  vec3i lo, hi;
  for (int i=0;i<3;i++) {
    Interval sum = { 0.f, 0.f };
    for (int j=2;j>=0;--j) {
      const real m = real(pnanovdb_map_get_invmatf(buf,map,uint(3*i+j)));
      const real a = m * real(translated[j].lower);
      const real b = m * real(translated[j].upper);
      sum.lower = down(real(sum.lower) + real(down(min(a,b))));
      sum.upper = up(real(sum.upper) + real(up(max(a,b))));
    }
    const float lower = down(real(sum.lower) - real(.5f));
    const float upper = up(real(sum.upper) - real(.5f));
    // A whole-axis fallback handles overflow without a near-singular cutoff.
    lo[i] = indexLower[i];
    hi[i] = indexUpper[i];
    if (isFinite(lower) && isFinite(upper)) {
      const real minIndex = real(indexLower[i]);
      const real maxIndex = real(indexUpper[i]);
      const real l = max(minIndex,min(maxIndex,real(lower)));
      const real u = max(minIndex,min(maxIndex,real(upper)));
      lo[i] = int(floor(l));
      hi[i] = int(min(maxIndex,floor(u)+real(1.f)));
    }
  }

  // Accessors include stored inactive values, tiles and background;
  // active-only statistics cannot.
  NanoVDBAccessor<BuildType> acc = NanoVDBAccessor<BuildType>.create(grid);
  range1f range = range1f();
  // (loop over number of cells, to be safe with indices close to INT_MAX)
  const vec3i count = hi-lo+1;
  for (int iz=0;iz<count.z;iz++)
    for (int iy=0;iy<count.y;iy++)
      for (int ix=0;ix<count.x;ix++)
        range.extend(acc.getValue(lo+vec3i(ix,iy,iz)));

  // Three levels of float lerps can round slightly outside the convex hull.
  const real error
    = real(32.f * asfloat(0x34000000u)/*2^-23*/)
    * real(max(abs(range.lower),abs(range.upper)));
  return range1f(down(real(range.lower)-error),
                 up(real(range.upper)+error));
}

void computeMCs<BuildType : INanoVDBType>(int tid,
                                          MCGrid mcGrid,
                                          NanoVDBData data)
{
  if (tid >= mcGrid.numCells()) return;
  const vec3i mcID = mcGrid.cellID(tid);

  real lo[3], hi[3];
  for (int i=0;i<3;i++) {
    const real origin  = real(mcGrid.gridOrigin[i]);
    const real spacing = real(mcGrid.gridSpacing[i]);
    lo[i] = origin + real(mcID[i])   * spacing;
    hi[i] = origin + real(mcID[i]+1) * spacing;
#if BARNEY_RTC_METAL
    // the one place with two roundings, and possible cancellation
    const float error
      = (abs(origin) + abs(float(mcID[i]+1)*spacing)) * 2.4e-7f;
    lo[i] -= error;
    hi[i] += error;
#endif
  }
  mcGrid.scalarRanges[tid]
    = scalarRange<BuildType>(data.gridData,data.indexLower,data.indexUpper,
                             lo,hi);
}

#define DEFINE_KERNEL(name,BuildType)                                   \
  RTC_KERNEL_ARGS(name) { MCGrid mcGrid; NanoVDBData data; };           \
  RTC_KERNEL(name)                                                      \
  {                                                                     \
    RTC_KERNEL_BEGIN(name);                                             \
    computeMCs<BuildType>(int(ci.getLaunchIndex().x),                   \
                          args.mcGrid,args.data);                       \
  }

// names are what rtcore/vulkan/Compute.cpp turns the names of the
// respective C++ template instantiations into
DEFINE_KERNEL(NanoVDBData_computeMCs_float,NanoVDBFloat)
DEFINE_KERNEL(NanoVDBData_computeMCs_Fp4,  NanoVDBFp4)
DEFINE_KERNEL(NanoVDBData_computeMCs_Fp8,  NanoVDBFp8)
DEFINE_KERNEL(NanoVDBData_computeMCs_Fp16, NanoVDBFp16)
DEFINE_KERNEL(NanoVDBData_computeMCs_FpN,  NanoVDBFpN)
