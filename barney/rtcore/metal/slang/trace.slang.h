// SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
//
// Created, with assistance from Claude, from files that came with the
// following original copyright:
//
// SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
// CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#pragma once

/*! \file rtcore/metal/slang/trace.slang.h What is different in metal
    from rtcore/vulkan/slang/trace.slang.h (which includes this).

    Metal has no ray tracing pipelines like Vulkan and OptiX do. Instead,
    a single compute kernel (native/slang/traceRaysMetal.slang) traces
    the rays with inline ray queries, and calls intersection and any-hit
    programs as plain functions. What those usually get from the ray
    tracing built-ins is in rtcState, which that kernel fills in before
    calling them. */

/*! what the traversal kernel and a program tell each other */
struct RTCState {
  uint     launchIndex;
  uint     instanceIndex;
  uint     geometryIndex;
  uint     primitiveIndex;
  float3   worldOrigin;
  float3   worldDirection;
  float3   objectOrigin;
  float3   objectDirection;
  float    tMin;
  /*! for intersection programs, distance to closest hit so far; for
      any-hit programs, distance to the hit that's being tested */
  float    tCurrent;
  float3x4 objectToWorld;
  float3x4 worldToObject;
  float2   barycentrics;
  /*! set by the program: whether to accept the hit, and where it is */
  bool     accepted;
  float    tHit;
};
static RTCState rtcState;

#define InstanceID()         rtcState.instanceIndex
#define GeometryIndex()      rtcState.geometryIndex
#define PrimitiveIndex()     rtcState.primitiveIndex
#define WorldRayOrigin()     rtcState.worldOrigin
#define WorldRayDirection()  rtcState.worldDirection
#define ObjectRayOrigin()    rtcState.objectOrigin
#define ObjectRayDirection() rtcState.objectDirection
#define RayTMin()            rtcState.tMin
#define RayTCurrent()        rtcState.tCurrent
#define ObjectToWorld3x4()   rtcState.objectToWorld
#define WorldToObject3x4()   rtcState.worldToObject

/*! note that - unlike the built-in - this does return to the caller */
void IgnoreHit() { rtcState.accepted = false; }

/*! to be called from intersection programs */
void reportIntersection(float t)
{
  if (t < rtcState.tMin || t > rtcState.tCurrent) return;
  rtcState.accepted = true;
  rtcState.tHit     = t;
}

int getLinearLaunchIndex() { return int(rtcState.launchIndex); }

/*! address is that of an acceleration structure's resource ID */
RaytracingAccelerationStructure toAccelStruct(uint64_t address)
{
  __target_switch {
  case metal:
    __intrinsic_asm "(*(reinterpret_cast<device metal::raytracing::acceleration_structure<metal::raytracing::instancing>*>($0)))";
  }
}

/*! launch params of a bounds program point to its BoundsConstants */
#define RTC_EXPORT_BOUNDS(typeName,DD,fct)                              \
  [shader("compute")]                                                   \
  [numthreads(64,1,1)]                                                  \
  void typeName##_bounds(uint3 threadID : SV_DispatchThreadID)          \
  {                                                                     \
    const BoundsConstants args                                          \
      = *(BoundsConstants *)traceConstants.launchParams;                \
    const int primID = int(threadID.x);                                 \
    if (primID < args.primCount)                                        \
      args.primBounds[primID]                                           \
        = fct((DD *)args.record->programData,primID);                   \
  }

#define RTC_EXPORT_INTERSECT(typeName,DD,fct)                           \
  void typeName##_intersect(HitGroupRecord record)                      \
  { fct((DD *)record.programData); }

#define RTC_TRIANGLES_ANYHIT(typeName)                                  \
  void typeName##_anyHit(HitGroupRecord record)
#define RTC_BARYCENTRICS rtcState.barycentrics
