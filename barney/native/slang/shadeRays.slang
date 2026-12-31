// SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
//
// Created, with assistance from Claude, from files that came with the
// following original copyright:
//
// SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
// CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0


/*! \file native/slang/shadeRays.slang Slang version of the device code
    in native/kernels/shadeRays.cu; see there for explanations */

#include "rtcore/vulkan/slang/compute.slang.h"
#include "native/slang/frame.slang.h"
#include "native/slang/bounce.slang.h"

vec2f reprojectPoint(float m[16], vec3f p)
{
  const float x = m[0]*p.x + m[4]*p.y + m[ 8]*p.z + m[12];
  const float y = m[1]*p.x + m[5]*p.y + m[ 9]*p.z + m[13];
  const float w = m[3]*p.x + m[7]*p.y + m[11]*p.z + m[15];
  const float invW = w != 0.f ? 1.f/w : 0.f;
  return vec2f(x*invW,y*invW);
}

/*! MUST match DO_AUX_CHANNELS_ONLY_ON_FIRST_FRAME in fb/FrameBuffer.h */
#define DO_AUX_CHANNELS_ONLY_ON_FIRST_FRAME 1

RTC_KERNEL_ARGS(_shadeRays) {
  World      world;
  Renderer   renderer;
  Camera     camera;
  vec2i      fbSize;
  AccumTile *accumTiles;
  AuxTiles   auxTiles;
  RayQueue   rayQueue;
};

RTC_KERNEL(_shadeRays)
{
  RTC_KERNEL_BEGIN(_shadeRays);
  const int tid = int(ci.getLaunchIndex().x);
  const RayQueue rayQueue = args.rayQueue;
  if (tid >= rayQueue.numRays)
    return;
  /* shading operates on merged rays; build one from this ray and the
     hit that trace found for it */
  const Ray tracedRay = rayQueue.rays[tid];
  MergedRay ray = makeMergedRay(tracedRay);
  rayQueue.hits.load(tid,ray);
  PathState state = rayQueue.states[tid];
  const int   generation        = state.generation;
  const bool  hadHit            = ray.hadHit();
  const bool  writesAuxChannels = ray.writesAuxChannels();
  const float opacity           = hadHit ? ray.hitOpacity : 1.f;
  /*! value to be added to the alpha channel; only straight-visibility
      rays ever contribute to that. Throughput of those is always gray,
      since all they ever do is pass through transparent surfaces. */
  const float alpha
    = !ray.isStraight()
    ? 0.f
    : (state.throughput.x
       * (hadHit
          ? opacity
          /* if not hit, alpha comes from what is behind: either a
             visible env map (always opaque), or the background */
          : ((args.world.envMapLight.isValid() && args.world.envMapLight.visible != 0)
             ? 1.f
             : state.missAlpha)));
  const float incomingZ = ray.tMax;
  const vec3f incomingN = hadHit ? ray.getShadingNormal() : vec3f(0.f);
  const vec3f incomingP = ray.P;

  vec3f fragment = vec3f(0.f);
  MergedRay shadowRay = {};
  PathState shadowState = {};
  shadowRay.tMax = -1.f;

  /* if this is a semi-transparent hit, continue behind that surface
     with whatever it lets through, and weigh everything bounce() does
     with its opacity. Note this can't use tMax to tell if there is such
     a ray: one clipped by a cut plane may be left with length 0, but
     still has to come back as a miss */
  MergedRay transparencyRay = {};
  PathState transparencyState = {};
  const bool haveTransparencyRay = maxTransparencySteps > 0 && opacity < 1.f;
  if (haveTransparencyRay) {
    makeTransparencyRay(transparencyRay,transparencyState,
                        ray,state,tracedRay.tMax);
    state.throughput = state.throughput * opacity;
  }

  bounce(args.world,args.renderer,fragment,
         ray,state,shadowRay,shadowState,generation);

  const bool haveShadowRay = shadowRay.valid();
  const bool haveBounceRay = ray.valid();
  const int  numRaysToWrite
    = (haveShadowRay?1:0) + (haveBounceRay?1:0) + (haveTransparencyRay?1:0);
  if (numRaysToWrite > 0) {
    const int numTransparencyStepsLeft = maxTransparencySteps - (generation+1);
    const int sumWeights
      = (haveBounceRay ? weightOfBounceRay : 0)
      + (haveTransparencyRay
         ? weightOfStraightRay(numTransparencyStepsLeft) : 0);
    const RayQueueEmit emit = rayQueue.emit;
    int writePos = atomicAdd(&emit.counters->numActive,numRaysToWrite);
    if (sumWeights > 0)
      atomicAdd(&emit.counters->sumWeights,sumWeights);
    if (haveShadowRay) {
      shadowState.generation = generation+1;
      emit.rays[writePos]   = getRay(shadowRay);
      emit.states[writePos] = shadowState;
      ++writePos;
    }
    if (haveBounceRay) {
      state.generation = generation+1;
      emit.rays[writePos]   = getRay(ray);
      emit.states[writePos] = state;
      ++writePos;
    }
    if (haveTransparencyRay) {
      transparencyState.generation = generation+1;
      emit.rays[writePos]   = getRay(transparencyRay);
      emit.states[writePos] = transparencyState;
    }
  }

  const int tileID  = state.pixelID / pixelsPerTile;
  const int tileOfs = state.pixelID % pixelsPerTile;
  AccumTile *accumTile = args.accumTiles + tileID;
  /* tiles got cleared before the first sample, and waves can mix
     different samples of the same pixel, so this always has to
     accumulate */
  float *out_ = (float *)&accumTile->accum[tileOfs];
  if (fragment.x > 0.f) atomicAdd(out_+0,fragment.x);
  if (fragment.y > 0.f) atomicAdd(out_+1,fragment.y);
  if (fragment.z > 0.f) atomicAdd(out_+2,fragment.z);
  /* 'averaging' doesn't really make sense for alpha, so that only comes
     from the first sample; but has to include whatever that sample's
     path finds behind transparent surfaces */
  if (alpha > 0.f
      && (state.isFirstSample() || DO_AUX_CHANNELS_ONLY_ON_FIRST_FRAME == 0))
    atomicAdd(out_+3,alpha);

  if (writesAuxChannels) {
    // aux tiles only get written by the first ray through each pixel
    const HitIDs hitIDs
      = (rayQueue.hitIDs != nullptr)
      ? rayQueue.hitIDs[tid]
      : HitIDs.none();
    accumTile->normal[tileOfs] = incomingN;
    const AuxTiles auxTiles = args.auxTiles;
    if (auxTiles.depth != nullptr)
      auxTiles.depth[tileID].ui[tileOfs]
        = asuint(hadHit ? incomingZ : BARNEY_INF);
    if (auxTiles.primID != nullptr)
      auxTiles.primID[tileID].ui[tileOfs] = uint(hitIDs.primID);
    if (auxTiles.objID != nullptr)
      auxTiles.objID[tileID].ui[tileOfs]  = uint(hitIDs.objID);
    if (auxTiles.instID != nullptr)
      auxTiles.instID[tileID].ui[tileOfs] = uint(hitIDs.instID);
    if (auxTiles.motion != nullptr && args.camera.haveMotionMatrices != 0
        && hadHit) {
      const int instID = hitIDs.instID;
      const vec3f prevP
        = (args.world.motionDeltas != nullptr
           && instID >= 0 && instID < args.world.numMotionDeltas)
        ? xfmPoint(args.world.motionDeltas[instID],incomingP)
        : incomingP;
      const vec2f delta = .5f
        * (reprojectPoint(args.camera.currViewProj,incomingP)
           - reprojectPoint(args.camera.prevViewProj,prevP));
      auxTiles.motion[tileID].mv[tileOfs] = delta * vec2f(args.fbSize);
    }
  }
}

/*! native/kernels/traceRays.cu: for worlds that have nothing to trace,
    the rays still need valid hits */
RTC_KERNEL_ARGS(initHits) {
  Ray    *rays;
  Hits    hits;
  HitIDs *hitIDs;
  int     numRays;
};

RTC_KERNEL(initHits)
{
  RTC_KERNEL_BEGIN(initHits);
  const int tid = int(ci.getLaunchIndex().x);
  if (tid >= args.numRays) return;
  args.hits.setMiss(tid,args.rays[tid].tMax);
  if (args.hitIDs != nullptr)
    args.hitIDs[tid] = HitIDs.none();
}
