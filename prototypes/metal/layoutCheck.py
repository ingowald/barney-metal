import sys,struct,Metal,ctypes
from Foundation import NSURL
S=sys.argv[1]; exp=[l.split(' ',1) for l in open(S+'/lay-cpp.txt').read().splitlines()]
d=Metal.MTLCreateSystemDefaultDevice(); l,e=d.newLibraryWithURL_error_(NSURL.fileURLWithPath_(S+'/mt/out2/layoutCheckM.metallib'),None)
p,e=d.newComputePipelineStateWithFunction_error_(l.newFunctionWithName_('_layoutCheck'),None); assert p,e
n=len(exp); out=d.newBufferWithLength_options_(4*n+64,0)
args=d.newBufferWithBytes_length_options_(struct.pack('Q',out.gpuAddress()),8,0)
# u64 args; uint3 numBlocks @16; uint3 blockSize @32; numGroupsX, pad (metal alignment of uint3 is 16)
lc=struct.pack('QQ4I4I4I',args.gpuAddress(),0,1,1,1,0,1,1,1,0,1,0,0,0)
if len(sys.argv)>2: lc=struct.pack('Q3I3III',args.gpuAddress(),1,1,1,1,1,1,1,0)+bytes(16)
q=d.newCommandQueue(); cb=q.commandBuffer(); e=cb.computeCommandEncoder(); e.setComputePipelineState_(p); e.setBytes_length_atIndex_(lc,len(lc),0)
e.useResource_usage_(out,3); e.useResource_usage_(args,1)
e.dispatchThreadgroups_threadsPerThreadgroup_(Metal.MTLSizeMake(1,1,1),Metal.MTLSizeMake(64,1,1)); e.endEncoding(); cb.commit(); cb.waitUntilCompleted(); print('status',cb.status(),cb.error())
g=struct.unpack(f'{n}I',b''.join(out.contents()[0:4*n]))
bad=[(w,int(v),x) for (v,w),x in zip(exp,g) if int(v)!=x]
print(n,'checked,',len(bad),'mismatches; nonzero on gpu:',sum(x!=0 for x in g)); [print('  ',*b) for b in bad[:40]]
