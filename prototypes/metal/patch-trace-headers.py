import re
p='rtcore/vulkan/slang/trace.slang.h'; s=open(p).read()
# split: keep launch structs + transforms; replace stage-specific parts
s=s.replace('''RaytracingAccelerationStructure toAccelStruct(uint64_t address)''','''//CUT
RaytracingAccelerationStructure toAccelStruct(uint64_t address)''')
a=s.index('//CUT'); b=s.index('int getLinearLaunchIndex()')
state='''
/*! state of the program being run; replaces HLSL's ray tracing built-ins */
struct RTCState {
  uint launchIndex, instanceIndex, geometryIndex, primitiveIndex;
  float3 worldOrg, worldDir, objOrg, objDir;
  float tMin, tCurrent, hitT;
  bool accepted;
  float3x4 o2w, w2o;
  float2 barycentrics;
};
static RTCState rtcState;
#define InstanceID()         rtcState.instanceIndex
#define GeometryIndex()      rtcState.geometryIndex
#define PrimitiveIndex()     rtcState.primitiveIndex
#define WorldRayOrigin()     rtcState.worldOrg
#define WorldRayDirection()  rtcState.worldDir
#define ObjectRayOrigin()    rtcState.objOrg
#define ObjectRayDirection() rtcState.objDir
#define RayTMin()            rtcState.tMin
#define RayTCurrent()        rtcState.tCurrent
#define ObjectToWorld3x4()   rtcState.o2w
#define WorldToObject3x4()   rtcState.w2o
#define IgnoreHit()          { rtcState.accepted = false; }
'''
s=s[:a]+state+s[b:]
s=re.sub(r'return int\(DispatchRaysIndex.*?\);','return int(rtcState.launchIndex);',s,flags=re.S)
s=re.sub(r'  \[shader\("intersection"\)\]\s*\\\n  void typeName##_intersect\(uniform HitGroupRecord record\)\s*\\','  void typeName##_intersect(HitGroupRecord record) \\\\',s)
s=re.sub(r'  RTCHitAttributes attributes = \{\};\n  ReportHit\(t,0,attributes\);','  if (t >= rtcState.tMin && t <= rtcState.tCurrent) { rtcState.accepted = true; rtcState.hitT = t; }',s)
open(p,'w').write(s)
p='native/slang/triangles.slang'; s=open(p).read()
s=re.sub(r'\[shader\("anyhit"\)\]\nvoid Triangles_anyHit\(.*?\)\n\{','void Triangles_anyHit(HitGroupRecord record)\n{',s,flags=re.S)
s=s.replace('attributes.barycentrics','rtcState.barycentrics'); open(p,'w').write(s)
