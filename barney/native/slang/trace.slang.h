// SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
//
// Created, with assistance from Claude, from files that came with the
// following original copyright:
//
// SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
// CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0


#pragma once

/*! \file native/slang/trace.slang.h What all of our ray tracing programs
    have in common; slang equivalent of native/render/OptixGlobals.h and
    of the device code in native/geometry/Geometry.h */

#include "rtcore/vulkan/slang/trace.slang.h"
#include "native/slang/geometries.slang.h"

[[vk::push_constant]] TraceLaunchConstants traceConstants;

OptixGlobals *getGlobals()
{ return (OptixGlobals *)traceConstants.launchParams; }

/*! user-supplied ID of instance that we're currently in; same as
    getInstanceID() on other backends */
int getInstanceID()
{ return ((AccelHandle)getGlobals()->accel)->instIDs[InstanceID()]; }

/*! Returns true if a hit at parameter hit_t is on the invisible side of
    the cutting plane and should be rejected. */
bool hitOnInvisibleSide(float hit_t)
{
  const vec4f cp = getGlobals()->cutPlane;
  if (cp.w <= -1e28f) return false;
  const vec3f hitPos = WorldRayOrigin() + hit_t * WorldRayDirection();
  return dot(cp.xyz,hitPos) + cp.w < 0.f;
}

/*! all programs operate on the ray with the same index as the launch,
    and write hits directly into the hits array: unlike in the other
    backends there is no MergedRay that programs could pass around,
    because intersection programs cannot access the payload. So
    whatever a MergedRay has from the ray (flags, origin, ...) comes
    from getRay(), and the closest hit so far (tMax) from the hits */
int getRayID() { return getLinearLaunchIndex(); }

/*! programs may change this ray's rngSeed, but nothing else */
Ray *getRay() { return getGlobals()->rays + getRayID(); }

/*! distance to the closest hit found so far; or the ray's tMax if
    there is none (yet). Same as MergedRay::tMax during trace */
float getCurrentTMax() { return getGlobals()->hits.getDistance(getRayID()); }

/*! write given hit as the current ray's closest one */
void storeHit(MergedRay hit) { getGlobals()->hits.store(getRayID(),hit); }

/*! OptixGlobals::recordHitIDs(); has to be called for every hit that
    gets stored, to also record that hit's IDs (if this ray needs
    them) */
void recordHitIDs(int primID, int instID, int objID)
{
  OptixGlobals *globals = getGlobals();
  if (globals->hitIDs == nullptr || !getRay()->writesAuxChannels()) return;
  HitIDs *hitIDs = globals->hitIDs + getRayID();
  int *instIDToUserInstID = globals->world.instIDToUserInstID;
  hitIDs->primID = primID;
  hitIDs->instID
    = (instIDToUserInstID != nullptr)
    ? instIDToUserInstID[instID]
    : instID;
  hitIDs->objID  = objID;
}

/*! TrianglesPrograms::acceptCoverage(): whether a surface with given
    coverage should count as hit, or get ignored. Rays that can report
    transparency accept everything that isn't fully transparent; all
    others decide randomly */
bool acceptCoverage(float coverage, bool canReportTransparency,
                    vec3f objectPosition)
{
  if (coverage < minOpacity)
    return false;
  if (coverage >= 1.f || canReportTransparency)
    return true;
  Ray *ray = getRay();
  RNGSeed seed = ray->rngSeed;
  seed.next(asuint(objectPosition.x));
  seed.next(asuint(objectPosition.y));
  seed.next(asuint(objectPosition.z));
  Random rng = Random.create(seed,290374u);
  ray->rngSeed = seed;
  return !(rng.get() > coverage);
}

/*! how to interpolate per-vertex attributes for a given type of
    geometry */
interface IInterpolator {
  vec4f interpolate(GeometryAttribute *attribute, bool faceVarying);
};

void setHitAttribute<Interpolator : IInterpolator>
(inout vec4f result,
 GeometryAttribute *attribute,
 vec4f *instanceAttribute,
 int primID, int instID,
 Interpolator interpolator)
{
  const int scope = attribute->scope;
  switch (scope) {
  case SCOPE_INVALID:
    // if the _geometry_ doesn't have an attribute set, it can still
    // come from an instance
    if (instanceAttribute != nullptr)
      result = instanceAttribute[instID];
    break;
  case SCOPE_CONSTANT:
    result = attribute->value;
    break;
  case SCOPE_PER_PRIM:
    result = attribute->fromArray.valueAt(primID);
    break;
  case SCOPE_PER_VERTEX:
  case SCOPE_FACE_VARYING:
    result = interpolator.interpolate(attribute,scope == SCOPE_FACE_VARYING);
    break;
  }
}

/*! Geometry::DD::setHitAttributes() */
void setHitAttributes<Interpolator : IInterpolator>
(inout HitAttributes hit,
 Geometry *geometry,
 Interpolator interpolator)
{
  World *world = &getGlobals()->world;
  for (int i=0;i<numAttributes;i++)
    setHitAttribute(hit.attribute[i],&geometry->attributes.attribute[i],
                    world->instanceAttributes[i],
                    hit.primID,hit.instID,interpolator);
  setHitAttribute(hit.color,&geometry->attributes.colorAttribute,
                  world->instanceAttributes[4],
                  hit.primID,hit.instID,interpolator);
  setHitAttribute(hit.objectNormal,&geometry->attributes.normalAttribute,
                  (vec4f *)nullptr,
                  hit.primID,hit.instID,interpolator);
  setHitAttribute(hit.objectTangent,&geometry->attributes.tangentAttribute,
                  (vec4f *)nullptr,
                  hit.primID,hit.instID,interpolator);
}
