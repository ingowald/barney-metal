// SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
//
// Created, with assistance from Claude, from files that came with the
// following original copyright:
//
// SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
// CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0


#pragma once
/*! \file native/slang/ray.slang.h Slang equivalent of
    native/render/{Ray,Hits,HitIDs,RayQueue}.h and
    native/common/PackedNormal.h (the latter is in bsdf.slang.h). All
    structs in here other than MergedRay are shared with the host, and
    MUST have the same memory layout as their C++ counterparts. This
    includes explicit members for any padding at the end of a struct,
    because slang - unlike C++ - would place the next member of an
    enclosing struct into that padding. The
    BARNEY_BUILD_VULKAN_LAYOUT_TESTS test checks all that; any new
    shared struct has to be added to layouts.inl */

#include "native/slang/bsdf.slang.h"

#ifndef BARNEY_MAX_TRANSPARENCY_STEPS
# error "BARNEY_MAX_TRANSPARENCY_STEPS has to be set by the build"
#endif
/*! how many semi-transparent surfaces a 'straight visibility' path can
    pass through with proper blending; see native/render/Ray.h */
static const int maxTransparencySteps = BARNEY_MAX_TRANSPARENCY_STEPS;
/*! surfaces with less opacity than this count as fully transparent */
static const float minOpacity = 1e-3f;

/*! MUST match the bitfield in native::Ray. MergedRay uses the same
    bits */
static const uint RAY_IN_MEDIUM                = (1<<0);
static const uint RAY_IS_SHADOW_RAY            = (1<<1);
static const uint RAY_DBG                      = (1<<2);
static const uint RAY_CROSSHAIR                = (1<<3);
static const uint RAY_IS_STRAIGHT              = (1<<4);
static const uint RAY_CAN_REPORT_TRANSPARENCY  = (1<<5);
static const uint RAY_IS_TRANSPARENCY_RAY      = (1<<6);
static const uint RAY_WRITES_AUX_CHANNELS      = (1<<7);

vec3f normalizeSurfaceNormal(vec3f n)
{
  const float scale = reduce_max(abs(n));
  if (scale == 0.f) return n;
  return normalize(n/scale);
}

struct PathState {
  vec3f throughput;
  int   pixelID;
  float misWeight;
  vec3f missColor;
  float missAlpha;
  int   numDiffuseBounces;
  int   numVolumeBounces;
  int   numTransparencySteps;
  int   generation;
  /*! C++ bool isFirstSample, plus the padding after it. Only the
      lowest byte counts */
  uint  isFirstSampleAndPad;

  bool isFirstSample() { return (isFirstSampleAndPad & 0xff) != 0; }
  [mutating] void setFirstSample(bool b) { isFirstSampleAndPad = b ? 1 : 0; }
};

/*! what gets traced; native::Ray */
struct Ray {
  vec3f   org;
  vec3f   dir;
  float   tMax;
  uint    flags;
  RNGSeed rngSeed;

  bool getFlag(uint flag) { return (flags & flag) != 0; }
  bool isShadowRay() { return getFlag(RAY_IS_SHADOW_RAY); }
  bool canReportTransparency() { return getFlag(RAY_CAN_REPORT_TRANSPARENCY); }
  bool writesAuxChannels() { return getFlag(RAY_WRITES_AUX_CHANNELS); }
};

/*! native::HitIDs */
struct HitIDs {
  int primID;
  int instID;
  int objID;

  static HitIDs none()
  { HitIDs ids; ids.primID = -1; ids.instID = -1; ids.objID = -1; return ids; }
};

/*! MUST match native::HitFeatures */
static const uint HIT_HAS_MAPPED_NORMAL = (1<<0);
static const uint HIT_HAS_TRANSMISSION  = (1<<1);
static const uint HIT_HAS_CLEARCOAT     = (1<<2);
static const uint HIT_HAS_SHEEN         = (1<<3);
static const uint HIT_HAS_IRIDESCENCE   = (1<<4);
static const uint HIT_HAS_EMISSION      = (1<<5);
static const int  HITS_NUM_BASE_WORDS   = 11;

/*! a ray along with its hit, which is what all device programs operate
    on; native::MergedRay. Only ever lives in registers, so does not
    have to match anything on the host. Flags are the same as in Ray */
struct MergedRay {
  vec3f   org;
  vec3f   dir;
  float   tMax;
  RNGSeed rngSeed;
  vec3f   P;
  /*! PackedNormals */
  uint    shadingNormal;
  uint    geometricNormal;
  uint    flags;
  uint    bsdfType;
  float   hitOpacity;
  PackedBSDFData hitBSDF;

  bool getFlag(uint flag) { return (flags & flag) != 0; }
  [mutating] void setFlag(uint flag, bool value)
  { flags = value ? (flags | flag) : (flags & ~flag); }
  bool isShadowRay()           { return getFlag(RAY_IS_SHADOW_RAY); }
  bool isInMedium()            { return getFlag(RAY_IN_MEDIUM); }
  bool dbg()                   { return getFlag(RAY_DBG); }
  bool isStraight()            { return getFlag(RAY_IS_STRAIGHT); }
  bool canReportTransparency() { return getFlag(RAY_CAN_REPORT_TRANSPARENCY); }
  bool writesAuxChannels()     { return getFlag(RAY_WRITES_AUX_CHANNELS); }

  bool hadHit() { return bsdfType != BSDF_INVALID; }
  [mutating] void clearHit(float newTMax)
  { bsdfType = BSDF_INVALID; tMax = newTMax; }
  [mutating] void markAsInvalid() { tMax = -1.f; }
  bool valid() { return tMax > 0.f; }
  vec3f getShadingNormal()   { return unpackNormal(shadingNormal); }
  vec3f getGeometricNormal() { return unpackNormal(geometricNormal); }
  PackedBSDF getBSDF()
  {
    PackedBSDF bsdf;
    bsdf.data = hitBSDF;
    bsdf.type = bsdfType;
    return bsdf;
  }
  [mutating] void setHit(vec3f P, vec3f N, float t, PackedBSDF packedBSDF,
                         vec3f geometricNormal)
  {
    shadingNormal = packNormal(normalizeSurfaceNormal(N));
    const vec3f ng = normalizeSurfaceNormal(geometricNormal);
    this.geometricNormal
      = packNormal(dot(ng,ng) > 0.f ? ng : normalizeSurfaceNormal(N));
    hitBSDF    = packedBSDF.data;
    bsdfType   = packedBSDF.type;
    tMax       = t;
    this.P     = P;
    hitOpacity = 1.f;
  }
};

/*! the ray part of a merged ray; with the merged ray's _current_
    tMax. native::getRay() */
Ray getRay(MergedRay mr)
{
  Ray ray;
  ray.org     = mr.org;
  ray.dir     = mr.dir;
  ray.tMax    = mr.tMax;
  ray.flags   = mr.flags & 0xff;
  ray.rngSeed = mr.rngSeed;
  return ray;
}

/*! a merged ray for the given ray, with no hit yet */
MergedRay makeMergedRay(Ray ray)
{
  MergedRay mr = {};
  mr.org        = ray.org;
  mr.dir        = ray.dir;
  mr.rngSeed    = ray.rngSeed;
  mr.flags      = ray.flags & 0xff;
  mr.hitOpacity = 1.f;
  mr.clearHit(ray.tMax);
  return mr;
}

void makeShadowRay(inout MergedRay ray, inout PathState state,
                   vec3f tp, vec3f org, vec3f dir, float len)
{
  ray.bsdfType = BSDF_INVALID;
  // only keeps isInMedium
  ray.flags = (ray.flags & RAY_IN_MEDIUM) | RAY_IS_SHADOW_RAY;
  ray.dir  = dir;
  ray.org  = org;
  ray.tMax = len;
  state.throughput = tp;
  state.misWeight  = 1.f;
}

/*! an array of hits, in a layout that depends on which features those
    need to have; native::Hits, see there for the layout */
struct Hits {
  /*! a uint8_t pointer on the host */
  uint64_t data;
  uint     features;
  int      stride;

  uint *wordsOf(int i) { return (uint *)(data + uint64_t(i)*uint64_t(stride)); }
  bool isNull() { return data == 0; }

  float getDistance(int i) { return asfloat(wordsOf(i)[0]); }
  bool isMiss(int i) { return (wordsOf(i)[6] & 0xffff) == BSDF_INVALID; }
  void setMiss(int i, float tMax)
  {
    uint *words = wordsOf(i);
    words[0] = asuint(tMax);
    words[6] = BSDF_INVALID;
  }

  /*! write the hit part of a merged ray (after trace) */
  void store(int i, MergedRay ray)
  {
    if (!ray.hadHit()) {
      setMiss(i,ray.tMax);
      return;
    }
    uint *words = wordsOf(i);
    words[0] = asuint(ray.tMax);
    words[1] = asuint(ray.P.x);
    words[2] = asuint(ray.P.y);
    words[3] = asuint(ray.P.z);
    words[4] = ray.shadingNormal;
    words[5] = ray.geometricNormal;
    words[6] = ray.bsdfType | (uint(ray.hitOpacity * 65535.f + .5f) << 16);
    for (int w=0;w<4;w++)
      words[7+w] = ray.hitBSDF.words[w];
    if (features == 0) return;
    int ofs = HITS_NUM_BASE_WORDS;
    const bool isPBR = ray.bsdfType == BSDF_PhysicallyBased;
    /* order and offsets are those of the parts of PhysicallyBased */
    const uint partFeature[6] = {
      HIT_HAS_MAPPED_NORMAL, HIT_HAS_TRANSMISSION, HIT_HAS_CLEARCOAT,
      HIT_HAS_SHEEN, HIT_HAS_IRIDESCENCE, HIT_HAS_EMISSION };
    const int partOfs[6]   = { 4,5,7,9,11,13 };
    const int partCount[6] = { 1,2,2,2,2,3 };
    for (int p=0;p<6;p++) {
      if ((features & partFeature[p]) == 0) continue;
      if (isPBR)
        for (int w=0;w<partCount[p];w++)
          words[ofs+w] = ray.hitBSDF.words[partOfs[p]+w];
      ofs += partCount[p];
    }
    if ((features & HIT_HAS_EMISSION) != 0
        && ray.bsdfType == BSDF_HGPhase)
      for (int w=0;w<3;w++)
        words[ofs-3+w] = ray.hitBSDF.words[4+w];
  }

  /*! read a hit into the hit part of given merged ray */
  void load(int i, inout MergedRay ray)
  {
    uint *words = wordsOf(i);
    ray.tMax       = asfloat(words[0]);
    ray.bsdfType   = words[6] & 0xf;
    ray.hitOpacity = 1.f;
    if (!ray.hadHit())
      return;
    ray.P = vec3f(asfloat(words[1]),asfloat(words[2]),asfloat(words[3]));
    ray.shadingNormal   = words[4];
    ray.geometricNormal = words[5];
    ray.hitOpacity = (words[6] >> 16) / 65535.f;
    for (int w=0;w<4;w++)
      ray.hitBSDF.words[w] = words[7+w];
    if (ray.bsdfType == BSDF_HGPhase) {
      const int emission = stride/4 - 3;
      for (int w=0;w<3;w++)
        ray.hitBSDF.words[4+w]
          = ((features & HIT_HAS_EMISSION) != 0) ? words[emission+w] : 0;
    }
    if (ray.bsdfType != BSDF_PhysicallyBased)
      return;
    /* anything this doesn't have has no effect if it's zero, except for
       the normal, and for ior (which must not be) */
    int ofs = HITS_NUM_BASE_WORDS;
    const uint partFeature[6] = {
      HIT_HAS_MAPPED_NORMAL, HIT_HAS_TRANSMISSION, HIT_HAS_CLEARCOAT,
      HIT_HAS_SHEEN, HIT_HAS_IRIDESCENCE, HIT_HAS_EMISSION };
    const int partOfs[6]   = { 4,5,7,9,11,13 };
    const int partCount[6] = { 1,2,2,2,2,3 };
    for (int p=0;p<6;p++) {
      const bool haveIt = (features & partFeature[p]) != 0;
      for (int w=0;w<partCount[p];w++)
        ray.hitBSDF.words[partOfs[p]+w] = haveIt ? words[ofs+w] : 0;
      if (haveIt) ofs += partCount[p];
    }
    // PhysicallyBased::normal, clearcoatNormal, and ior; see bsdf.slang.h
    if ((features & HIT_HAS_MAPPED_NORMAL) == 0)
      ray.hitBSDF.words[4] = ray.shadingNormal;
    if ((features & HIT_HAS_CLEARCOAT) == 0)
      ray.hitBSDF.words[8] = ray.shadingNormal;
    if ((features & HIT_HAS_TRANSMISSION) == 0)
      ray.hitBSDF.words[6] = packHalf2(0.f,1.5f);
  }
};

/*! native::QueueCounters */
struct QueueCounters {
  int numActive;
  int sumWeights;
};

static const int weightOfBounceRay = 2;
int weightOfStraightRay(int numStepsLeft) { return 2*(numStepsLeft+1); }

struct RayQueueEmit {
  Ray           *rays;
  PathState     *states;
  QueueCounters *counters;
};
/*! RayQueue::DD */
struct RayQueue {
  Ray       *rays;
  Hits       hits;
  HitIDs    *hitIDs;
  PathState *states;
  int        numRays;
  int        _pad;
  RayQueueEmit emit;
};
