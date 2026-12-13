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

struct MetalRecord { HitGroupRecord rec; };
struct MetalWorld { uint *instRecordOffset; HitGroupRecord *records; };
[[vk::binding(1)]] RaytracingAccelerationStructure accel;
[[vk::binding(2)]] ConstantBuffer<MetalWorld> mw;

[shader("compute")][numthreads(64,1,1)]
void traceRays(uint3 id : SV_DispatchThreadID)
{
  OptixGlobals *lp = getGlobals();
  if (id.x >= uint(lp->numRays)) return;
  Ray *ray = lp->rays + id.x;
  RayDesc r; r.Origin = ray->org; r.Direction = ray->dir; r.TMin = 0.f; r.TMax = min(ray->tMax,1e30f);
  if (!(r.TMax >= 0.f)) return;
  RayQuery<RAY_FLAG_NONE> q;
  q.TraceRayInline(accel,RAY_FLAG_NONE,0xff,r);
  rtcState.launchIndex = id.x;
  rtcState.worldOrg = r.Origin; rtcState.worldDir = r.Direction; rtcState.tMin = 0.f;
  while (q.Proceed()) {
    rtcState.instanceIndex  = q.CandidateInstanceIndex();
    rtcState.geometryIndex  = q.CandidateGeometryIndex();
    rtcState.primitiveIndex = q.CandidatePrimitiveIndex();
    rtcState.objOrg = q.CandidateObjectRayOrigin();
    rtcState.objDir = q.CandidateObjectRayDirection();
    rtcState.o2w = q.CandidateObjectToWorld3x4();
    rtcState.w2o = q.CandidateWorldToObject3x4();
    const HitGroupRecord rec = mw.records[mw.instRecordOffset[rtcState.instanceIndex]+rtcState.geometryIndex];
    if (q.CandidateType()==CANDIDATE_NON_OPAQUE_TRIANGLE) {
      rtcState.tCurrent = q.CandidateTriangleRayT();
      rtcState.barycentrics = q.CandidateTriangleBarycentrics();
      rtcState.accepted = true;
      Triangles_anyHit(rec);
      if (rtcState.accepted) q.CommitNonOpaqueTriangleHit();
    } else {
      rtcState.tCurrent = q.CommittedStatus()==COMMITTED_NOTHING ? r.TMax : q.CommittedRayT();
      rtcState.accepted = false;
      switch (uint(rec.pad[0])) {
      case 1: Spheres_intersect(rec); break;
      case 2: Cylinders_intersect(rec); break;
      case 3: Capsules_intersect(rec); break;
      case 4: Cones_intersect(rec); break;
      case 5: StructuredMC_intersect(rec); break;
      case 6: StructuredMC_Iso_intersect(rec); break;
      case 7: UMeshMC_intersect(rec); break;
      case 8: UMeshMC_Iso_intersect(rec); break;
      case 9: NanoVDBMC_float_intersect(rec); break;
      case 10: NanoVDBMC_fp4_intersect(rec); break;
      case 11: NanoVDBMC_fp8_intersect(rec); break;
      case 12: NanoVDBMC_fp16_intersect(rec); break;
      case 13: NanoVDBMC_fpn_intersect(rec); break;
      case 14: BlockStructuredMC_intersect(rec); break;
      case 15: BlockStructuredMC_Iso_intersect(rec); break;
      }
      if (rtcState.accepted) q.CommitProceduralPrimitiveHit(rtcState.hitT);
    }
  }
}
