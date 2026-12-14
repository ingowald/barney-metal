// SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
//
// Created, with assistance from Claude, from files that came with the
// following original copyright:
//
// SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
// CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#pragma once

/*! \file rtcore/vulkan/slang/compute.slang.h Slang equivalent of what
    the other backends have in ComputeInterface.h

    A compute kernel 'foo(ComputeInterface, int a, float *b)' in barney
    is written in slang as

      RTC_KERNEL_ARGS(foo) { int a; float *b; };
      RTC_KERNEL(foo) {
        RTC_KERNEL_BEGIN(foo);
        ... args.a ... ci.getLaunchIndex() ...
      }

    The args struct must have exactly the same members, in the same
    order, as the parameters of the C++ kernel. */

#include "rtcore/vulkan/slang/common.slang.h"

/*! number of threads in a vulkan work group. Has nothing to do with
    the block size the kernel gets launched with (which is a runtime
    value, whereas this is not); MUST match WORKGROUP_SIZE in
    VulkanContext.cpp */
#define RTC_WORKGROUP_SIZE 64

/*! MUST match ComputeLaunchConstants in VulkanContext.h */
struct LaunchConstants {
  uint64_t args;
  uint3    numBlocks;
  uint3    blockSize;
  uint     numGroupsX;
  uint     pad;
};

[[vk::push_constant]] LaunchConstants launchConstants;

struct ComputeInterface {
  uint3 threadIdx;
  uint3 blockIdx;
  uint3 blockDim;

  uint3 getThreadIdx()   { return threadIdx; }
  uint3 getBlockIdx()    { return blockIdx; }
  uint3 getBlockDim()    { return blockDim; }
  uint3 getLaunchIndex() { return threadIdx + blockIdx * blockDim; }
};

/*! compute thread and block index for given vulkan thread; returns
    false if this thread is beyond what was asked for, which can happen
    if the launch size isn't a multiple of the work group size */
bool initComputeInterface(out ComputeInterface ci, uint3 threadID)
{
  const uint3 bs = launchConstants.blockSize;
  const uint3 nb = launchConstants.numBlocks;
  const uint linearIdx
    = threadID.x + threadID.y * launchConstants.numGroupsX * RTC_WORKGROUP_SIZE;
  const uint threadsPerBlock = bs.x*bs.y*bs.z;
  const uint block  = linearIdx / threadsPerBlock;
  const uint thread = linearIdx % threadsPerBlock;
  ci.blockDim    = bs;
  ci.threadIdx.x = thread % bs.x;
  ci.threadIdx.y = (thread / bs.x) % bs.y;
  ci.threadIdx.z = thread / (bs.x*bs.y);
  ci.blockIdx.x  = block % nb.x;
  ci.blockIdx.y  = (block / nb.x) % nb.y;
  ci.blockIdx.z  = block / (nb.x*nb.y);
  return block < nb.x*nb.y*nb.z;
}

#define RTC_KERNEL_ARGS(name) struct name##_Args

#define RTC_KERNEL(name)                                \
  [shader("compute")]                                   \
  [numthreads(RTC_WORKGROUP_SIZE,1,1)]                  \
  void name(uint3 _threadID : SV_DispatchThreadID)

#define RTC_KERNEL_BEGIN(name)                                  \
  rtcEnableInfAndNan();                                         \
  ComputeInterface ci;                                          \
  if (!initComputeInterface(ci,_threadID)) return;              \
  const name##_Args args = *(name##_Args *)launchConstants.args

// ------------------------------------------------------------------
// atomics
// ------------------------------------------------------------------

int atomicAdd(int *ptr, int inc)
{
  int old;
  InterlockedAdd(*ptr,inc,old);
  return old;
}

#if BARNEY_RTC_METAL
/*! metal does have float atomics; and the compare-exchange loop below
    would not work, because metal's 'weak' compare-exchange may fail even
    if found==expected */
void atomicAdd(float *ptr, float inc)
{
  __target_switch {
  case metal:
    __intrinsic_asm "atomic_fetch_add_explicit((device atomic_float *)($0),$1,memory_order_relaxed)";
  }
}
#else
/*! device might not support float atomics, so do this with atomic
    compare-exchange */
void atomicAdd(float *ptr, float inc)
{
  uint *bits = (uint *)ptr;
  uint expected = *bits;
  while (true) {
    uint found;
    InterlockedCompareExchange(*bits,expected,
                               asuint(asfloat(expected)+inc),found);
    if (found == expected) return;
    expected = found;
  }
}
#endif

void fatomicMin(float *ptr, float value)
{
  uint *bits = (uint *)ptr;
  uint expected = *bits;
  while (value < asfloat(expected)) {
    uint found;
    InterlockedCompareExchange(*bits,expected,asuint(value),found);
#if BARNEY_RTC_METAL
    // metal only has a 'weak' compare-exchange, which may fail even if
    // found==expected; so have to look at what is in there now
    InterlockedOr(*bits,0u,expected);
#else
    if (found == expected) return;
    expected = found;
#endif
  }
}

void fatomicMax(float *ptr, float value)
{
  uint *bits = (uint *)ptr;
  uint expected = *bits;
  while (value > asfloat(expected)) {
    uint found;
    InterlockedCompareExchange(*bits,expected,asuint(value),found);
#if BARNEY_RTC_METAL
    // metal only has a 'weak' compare-exchange, which may fail even if
    // found==expected; so have to look at what is in there now
    InterlockedOr(*bits,0u,expected);
#else
    if (found == expected) return;
    expected = found;
#endif
  }
}

/*! atomically extend given box */
void atomicExtend(box3f *ptr, box3f box)
{
  // do not use &ptr->lower.x etc: when compiling to metal, slang turns
  // that into the address of a temporary copy
  float *values = (float *)ptr;
  for (int i=0;i<3;i++) {
    fatomicMin(values+i,  box.lower[i]);
    fatomicMax(values+3+i,box.upper[i]);
  }
}
