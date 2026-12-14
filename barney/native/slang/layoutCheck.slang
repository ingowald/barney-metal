// SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
//
// Created, with assistance from Claude, from files that came with the
// following original copyright:
//
// SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
// CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0


/*! \file native/slang/layoutCheck.slang Computes size and member
    offsets of all structs in layouts.inl, as seen by the device; see
    tests/vulkan_layouts.cpp.

    Note that slang (at least up to 2026.1.1) does not consider tail
    padding to be part of a struct: array strides do match those of C++,
    but if a struct is used as member of another struct then the next
    member gets placed into that struct's tail padding. We thus need to
    have explicit padding members in all shared structs, and check both
    array stride _and_ sizeof() to make sure there aren't any missing. */

#include "rtcore/vulkan/slang/compute.slang.h"
#include "native/slang/frame.slang.h"
#include "native/slang/geometries.slang.h"
#include "native/slang/structuredData.slang.h"
#include "native/slang/nanovdb.slang.h"
#include "native/slang/umesh.slang.h"
#include "native/slang/blockStructured.slang.h"

RTC_KERNEL_ARGS(_layoutCheck) { uint *offsets; };
RTC_KERNEL(_layoutCheck)
{
  RTC_KERNEL_BEGIN(_layoutCheck);
  if (ci.getLaunchIndex().x != 0) return;
  int n = 0;
  /* note these never actually get dereferenced (and metal does not allow
     for doing this with null pointers) */
  const uint64_t base = uint64_t(args.offsets);
#define LAYOUT_STRUCT(S,CppType)                                        \
  { S *p = (S *)base; args.offsets[n++] = uint(uint64_t(&p[1])-base);   \
    args.offsets[n++] = uint(sizeof(S)); }
#define LAYOUT_MEMBER(S,member,CppType,cppMember)                       \
  { S *p = (S *)base;                                                   \
    args.offsets[n++] = uint(uint64_t(&p->member)-base); }
#include "native/slang/layouts.inl"
}
