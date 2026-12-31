// SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
//
// Created, with assistance from Claude, from files that came with the
// following original copyright:
//
// SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
// CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

/*! \file native/slang/traceRaysMetal.slang The metal backend's version of
    traceRays.slang: a compute kernel that traces rays with inline ray
    queries, and that contains the programs of all geometry types. See
    rtcore/metal/slang/trace.slang.h */

#include "native/slang/trace.slang.h"
#include "native/slang/triangles.slang"
#include "native/slang/spheres.slang"
#include "native/slang/cylinders.slang"
#include "native/slang/capsules.slang"
#include "native/slang/cones.slang"
#include "native/slang/structuredData.slang"
#include "native/slang/nanovdbMC.slang"
#include "native/slang/umeshMC.slang"
#include "native/slang/blockStructuredMC.slang"

/*! same as in traceRays.slang */
static const float MAX_RAY_LENGTH = 1e30f;

void callIntersect(HitGroupRecord record)
{
  switch (uint(record.pad[0])) {
#define USER_GEOM_TYPE(ID,typeName)                     \
  case ID: typeName##_intersect(record); break;
#include "native/slang/userGeomTypes.inl"
#undef USER_GEOM_TYPE
  }
}

[shader("compute")]
[numthreads(64,1,1)]
void traceRays(uint3 threadID : SV_DispatchThreadID)
{
  rtcEnableInfAndNan();
  OptixGlobals *lp = getGlobals();
  const uint rayID = threadID.x;
  if (rayID >= uint(lp->numRays))
    return;

  /* same as in traceRays.slang: programs write hits directly into
     lp->hits, so start with the hit they will compare against: either
     none, or the closest one found in a previous trace */
  const Ray ray = lp->rays[rayID];
  if (lp->initHits != 0) {
    lp->hits.setMiss(int(rayID),ray.tMax);
    if (lp->hitIDs != nullptr && ray.writesAuxChannels())
      lp->hitIDs[rayID] = HitIDs.none();
  }
  const vec3f org = ray.org;
  vec3f dir = ray.dir;
  if (dir.x == 0.f) dir.x = 1e-6f;
  if (dir.y == 0.f) dir.y = 1e-6f;
  if (dir.z == 0.f) dir.z = 1e-6f;
  const float tMax = min(lp->hits.getDistance(int(rayID)),MAX_RAY_LENGTH);
  if (lp->accel == 0 || !(tMax >= 0.f)
      || !isFinite(dot(org,org)) || !isFinite(dot(dir,dir)))
    return;

  RayDesc desc;
  desc.Origin    = org;
  desc.Direction = dir;
  desc.TMin      = 0.f;
  desc.TMax      = tMax;

  rtcState.launchIndex    = rayID;
  rtcState.worldOrigin    = org;
  rtcState.worldDirection = dir;
  rtcState.tMin           = 0.f;

  const AccelHandle world = (AccelHandle)lp->accel;
  float tClosest = tMax;
  RayQuery<RAY_FLAG_NONE> query;
  query.TraceRayInline(toAccelStruct(world->traversable),
                       RAY_FLAG_NONE,0xff,desc);
  while (query.Proceed()) {
    rtcState.instanceIndex   = query.CandidateInstanceIndex();
    rtcState.geometryIndex   = query.CandidateGeometryIndex();
    rtcState.primitiveIndex  = query.CandidatePrimitiveIndex();
    rtcState.objectOrigin    = query.CandidateObjectRayOrigin();
    rtcState.objectDirection = query.CandidateObjectRayDirection();
    rtcState.objectToWorld   = query.CandidateObjectToWorld3x4();
    rtcState.worldToObject   = query.CandidateWorldToObject3x4();
    const HitGroupRecord record
      = world->records[world->firstRecord[rtcState.instanceIndex]
                       + rtcState.geometryIndex];
    if (query.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE) {
      rtcState.tCurrent     = query.CandidateTriangleRayT();
      rtcState.barycentrics = query.CandidateTriangleBarycentrics();
      rtcState.accepted     = true;
      Triangles_anyHit(record);
      if (rtcState.accepted) {
        tClosest = rtcState.tCurrent;
        query.CommitNonOpaqueTriangleHit();
      }
    } else {
      rtcState.tCurrent = tClosest;
      rtcState.accepted = false;
      callIntersect(record);
      if (rtcState.accepted) {
        tClosest = rtcState.tHit;
        query.CommitProceduralPrimitiveHit(rtcState.tHit);
      }
    }
  }
}
