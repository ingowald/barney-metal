// SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
//
// Created, with assistance from Claude, from files that came with the
// following original copyright:
//
// SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
// CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "rtcore/metal/MetalContext.h"
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include <map>
#include <unordered_map>
#include <sys/mman.h>

#if !__has_feature(objc_arc)
# error "this file has to be compiled with -fobjc-arc"
#endif

namespace BARNEY_NS {
  namespace rtc {

    typedef std::lock_guard<std::recursive_mutex> Lock;

    static std::string toString(NSError *error)
    {
      return error
        ? std::string([[error localizedDescription] UTF8String])
        : std::string("unknown error");
    }

    struct Allocation {
      uint64_t      begin;
      size_t        numBytes;
      id<MTLBuffer> buffer;
    };

    /*! errors of command buffers get reported on some other thread */
    struct LaunchErrors {
      std::mutex  mutex;
      std::string first;
    };

    struct MetalContext::Impl {
      id<MTLDevice>       device;
      id<MTLCommandQueue> queue;
      /*! everything we ever allocate is always resident, because device
          programs access it through pointers metal doesn't know about */
      id<MTLResidencySet> residencySet;
      bool                residencyDirty = false;

      std::map<uint64_t,Allocation> allocations;
      /*! resources that got freed, but that commands that are still
          running may be using */
      std::vector<id<MTLResource>>  freeUponSync;

      std::map<std::string,id<MTLFunction>>             functions;
      std::map<std::string,id<MTLComputePipelineState>> pipelines;

      // commands
      id<MTLCommandBuffer>         commands;
      id<MTLComputeCommandEncoder> encoder;
      id<MTLCommandBuffer>         lastCommitted;
      int                          numInCommands = 0;
      /*! metal doesn't know what we access, so may run different command
          buffers at the same time; this makes them run in order */
      id<MTLEvent> orderEvent;
      uint64_t     orderValue = 0;
      std::shared_ptr<LaunchErrors> errors = std::make_shared<LaunchErrors>();

      /*! memory for kernel arguments and launch params, until next sync */
      enum { ARGS_CAPACITY = 4*1024*1024, ARGS_ALIGNMENT = 64 };
      id<MTLBuffer> argsBuffer;
      size_t        argsUsed = 0;

      void addResident(id<MTLResource> resource)
      {
        [residencySet addAllocation:resource];
        residencyDirty = true;
      }

      id<MTLBuffer> newBuffer(size_t numBytes, MTLResourceOptions options)
      {
        id<MTLBuffer> buffer
          = [device newBufferWithLength:numBytes options:options];
        if (!buffer)
          throw std::runtime_error
            ("#barney.metal: could not allocate "
             +std::to_string(numBytes)+" bytes of device memory");
        addResident(buffer);
        return buffer;
      }

      const Allocation *find(const void *ptr) const
      {
        const uint64_t addr = (uint64_t)ptr;
        auto it = allocations.upper_bound(addr);
        if (it == allocations.begin()) return nullptr;
        --it;
        const Allocation &alloc = it->second;
        return (addr < alloc.begin+alloc.numBytes) ? &alloc : nullptr;
      }

      const Allocation *findOrThrow(const void *ptr, size_t numBytes,
                                    size_t &offset) const
      {
        const Allocation *alloc = find(ptr);
        if (!alloc)
          throw std::runtime_error("#barney.metal: invalid device address");
        offset = (uint64_t)ptr - alloc->begin;
        if (numBytes > alloc->numBytes - offset)
          throw std::runtime_error
            ("#barney.metal: access beyond end of device buffer");
        return alloc;
      }

      /*! host address for given device address, or null if ptr is not a
          device address. */
      uint8_t *map(const void *ptr, size_t numBytes) const
      {
        if (!find(ptr)) return nullptr;
        size_t offset;
        const Allocation *alloc = findOrThrow(ptr,numBytes,offset);
        return (uint8_t *)[alloc->buffer contents] + offset;
      }

      // ------------------------------------------------------------------
      void beginCommands()
      {
        if (commands) return;
        if (residencyDirty) {
          [residencySet commit];
          residencyDirty = false;
        }
        commands = [queue commandBuffer];
        [commands encodeWaitForEvent:orderEvent value:orderValue];
        std::shared_ptr<LaunchErrors> errors = this->errors;
        [commands addCompletedHandler:^(id<MTLCommandBuffer> done) {
            if (done.status != MTLCommandBufferStatusError) return;
            std::lock_guard<std::mutex> lock(errors->mutex);
            if (errors->first.empty()) errors->first = toString(done.error);
          }];
      }

      id<MTLComputeCommandEncoder> beginCompute()
      {
        // resources that were created since then aren't resident yet
        if (residencyDirty) commit();
        beginCommands();
        if (!encoder) encoder = [commands computeCommandEncoder];
        return encoder;
      }

      void endEncoder()
      {
        if (encoder) [encoder endEncoding];
        encoder = nil;
      }

      /*! hand all commands to the GPU, but don't wait for them */
      void commit()
      {
        if (!commands) return;
        endEncoder();
        [commands encodeSignalEvent:orderEvent value:++orderValue];
        [commands commit];
        lastCommitted = commands;
        commands      = nil;
        numInCommands = 0;
      }

      void sync()
      {
        commit();
        if (lastCommitted) [lastCommitted waitUntilCompleted];
        lastCommitted = nil;
        argsUsed = 0;
        if (!freeUponSync.empty()) {
          for (id<MTLResource> resource : freeUponSync)
            [residencySet removeAllocation:resource];
          residencyDirty = true;
          freeUponSync.clear();
        }
        std::lock_guard<std::mutex> lock(errors->mutex);
        if (!errors->first.empty()) {
          const std::string error = errors->first;
          errors->first.clear();
          throw std::runtime_error("#barney.metal: launch failed: "+error);
        }
      }

      /*! returns device address of a copy of given data, which is valid
          for anything that gets launched before the next sync */
      uint64_t uploadArgs(const void *data, size_t numBytes)
      {
        const size_t size
          = (numBytes + ARGS_ALIGNMENT-1) & ~size_t(ARGS_ALIGNMENT-1);
        if (size > ARGS_CAPACITY)
          throw std::runtime_error("#barney.metal: too many kernel arguments");
        if (argsUsed + size > ARGS_CAPACITY) sync();
        const size_t offset = argsUsed;
        argsUsed += size;
        memcpy((uint8_t *)[argsBuffer contents]+offset,data,numBytes);
        return [argsBuffer gpuAddress]+offset;
      }

      id<MTLComputePipelineState> getPipeline(const std::string &entryPoint)
      {
        auto it = pipelines.find(entryPoint);
        if (it != pipelines.end()) return it->second;
        auto fct = functions.find(entryPoint);
        if (fct == functions.end())
          throw std::runtime_error
            ("#barney.metal: there is no slang implementation of '"
             +entryPoint+"' (this feature is not supported on the metal backend)");
        NSError *error = nil;
        id<MTLComputePipelineState> pipeline
          = [device newComputePipelineStateWithFunction:fct->second error:&error];
        if (!pipeline)
          throw std::runtime_error
            ("#barney.metal: could not create pipeline for '"
             +entryPoint+"': "+toString(error));
        pipelines[entryPoint] = pipeline;
        return pipeline;
      }

      /*! all our kernels have this many threads in a threadgroup */
      enum { THREADGROUP_SIZE = 64 };

      void dispatch(const std::string &entryPoint,
                    const void *constants, size_t sizeOfConstants,
                    size_t numThreads)
      {
        id<MTLComputePipelineState> pipeline = getPipeline(entryPoint);
        id<MTLComputeCommandEncoder> encoder = beginCompute();
        [encoder setComputePipelineState:pipeline];
        [encoder setBytes:constants length:sizeOfConstants atIndex:0];
        [encoder dispatchThreadgroups:
                   MTLSizeMake((numThreads+THREADGROUP_SIZE-1)/THREADGROUP_SIZE,1,1)
                threadsPerThreadgroup:MTLSizeMake(THREADGROUP_SIZE,1,1)];
        // the next kernel may well need what this one wrote
        [encoder memoryBarrierWithScope:MTLBarrierScopeBuffers];
        // don't let the GPU idle until somebody calls sync()
        if (++numInCommands >= 16) commit();
      }

      MetalAccelRef buildAccel(MTLAccelerationStructureDescriptor *desc);
    };

    struct MetalAccel {
      ~MetalAccel()
      {
        Lock lock(*mutex);
        context->freeUponSync.push_back(accel);
      }
      id<MTLAccelerationStructure> accel;
      MetalContext::Impl          *context;
      std::recursive_mutex        *mutex;
    };

    // ==================================================================
    // init
    // ==================================================================

    static id<MTLDevice> getDevice()
    {
      static id<MTLDevice> device = MTLCreateSystemDefaultDevice();
      return device;
    }

    std::string MetalContext::unusableReason()
    {
      @autoreleasepool {
        id<MTLDevice> device = getDevice();
        if (!device) return "no metal device found";
        if (![device supportsRaytracing])
          return "this GPU does not support ray tracing in metal";
        if (@available(macOS 15.0,*)) {
          // device code needs apple silicon for 64-bit integers, and
          // for pointers to acceleration structures
          if ([device supportsFamily:MTLGPUFamilyApple7]) return "";
          return "this requires an apple silicon GPU";
        }
        return "this requires macOS 15 or newer";
      }
    }

    MetalContext *MetalContext::get()
    {
      // intentionally never freed, so static objects can still free
      // their memory upon program exit
      static MetalContext *singleton = new MetalContext;
      return singleton;
    }

    /*! copy() has to be able to tell host and device addresses apart, so
        make sure that the host never uses the range of addresses that
        metal uses for buffers. That only takes up address space, no
        memory. */
    static void reserveHostAddresses(uint64_t begin, size_t numBytes)
    {
      void *mem = mmap((void *)begin,numBytes,PROT_NONE,
                       MAP_PRIVATE|MAP_ANON|MAP_NORESERVE,-1,0);
      if (mem == MAP_FAILED) return;
      if (mem != (void *)begin) {
        munmap(mem,numBytes);
        std::cerr << "#barney.metal: warning - could not reserve the address"
                  << " range that metal uses for its buffers" << std::endl;
      }
    }

    MetalContext::MetalContext()
      : impl(new Impl)
    {
      const std::string reason = unusableReason();
      if (!reason.empty())
        throw std::runtime_error("#barney.metal: cannot use metal: "+reason);
      @autoreleasepool {
        NSError *error = nil;
        impl->device = getDevice();
        deviceName   = [[impl->device name] UTF8String];
        impl->queue  = [impl->device newCommandQueue];

        MTLResidencySetDescriptor *rsDesc = [MTLResidencySetDescriptor new];
        impl->residencySet
          = [impl->device newResidencySetWithDescriptor:rsDesc error:&error];
        if (!impl->residencySet)
          throw std::runtime_error
            ("#barney.metal: could not create residency set: "+toString(error));
        [impl->queue addResidencySet:impl->residencySet];

        impl->orderEvent = [impl->device newEvent];
        impl->argsBuffer
          = impl->newBuffer(Impl::ARGS_CAPACITY,MTLResourceStorageModeShared);
        reserveHostAddresses([impl->argsBuffer gpuAddress] & ~((1ull<<36)-1),
                             size_t(1)<<38);

        for (const DeviceModule *module=deviceModules;module->name;module++) {
          // modules are static data, so don't need to be copied or freed
          dispatch_data_t data
            = dispatch_data_create(module->begin,module->size,
                                   dispatch_get_main_queue(),^{});
          id<MTLLibrary> library
            = [impl->device newLibraryWithData:data error:&error];
          if (!library)
            throw std::runtime_error
              (std::string("#barney.metal: could not load device module ")
               +module->name+": "+toString(error));
          for (NSString *name in [library functionNames])
            impl->functions[[name UTF8String]]
              = [library newFunctionWithName:name];
        }
      }
    }

    // ==================================================================
    // memory
    // ==================================================================

    void *MetalContext::alloc(size_t numBytes, const void *initData)
    {
      if (numBytes == 0) return nullptr;
      Lock lock(mutex);
      @autoreleasepool {
        Allocation alloc;
        alloc.numBytes = numBytes;
        alloc.buffer   = impl->newBuffer((numBytes+15) & ~size_t(15),
                                         MTLResourceStorageModeShared);
        alloc.begin    = [alloc.buffer gpuAddress];
        impl->allocations[alloc.begin] = alloc;
        if (initData) {
          // nobody can be using this buffer yet, so no need to sync -
          // unless what we copy from is on the device, too
          if (impl->find(initData))
            copy((void *)alloc.begin,initData,numBytes);
          else
            memcpy([alloc.buffer contents],initData,numBytes);
        }
        return (void *)alloc.begin;
      }
    }

    void MetalContext::free(void *ptr)
    {
      if (!ptr) return;
      Lock lock(mutex);
      auto it = impl->allocations.find((uint64_t)ptr);
      if (it == impl->allocations.end())
        throw std::runtime_error
          ("#barney.metal: trying to free an invalid device address");
      impl->freeUponSync.push_back(it->second.buffer);
      impl->allocations.erase(it);
    }

    void MetalContext::copy(void *dst, const void *src, size_t numBytes)
    {
      if (numBytes == 0 || dst == src) return;
      Lock lock(mutex);
      @autoreleasepool {
        // memory is shared between host and device, so there's no need
        // for staging buffers or copy kernels
        impl->sync();
        uint8_t       *d = impl->map(dst,numBytes);
        const uint8_t *s = impl->map(src,numBytes);
        memmove(d ? d : (uint8_t *)dst, s ? s : (const uint8_t *)src,numBytes);
      }
    }

    void MetalContext::memset(void *dst, int value, size_t numBytes)
    {
      if (numBytes == 0) return;
      Lock lock(mutex);
      @autoreleasepool {
        impl->sync();
        uint8_t *d = impl->map(dst,numBytes);
        ::memset(d ? d : (uint8_t *)dst,value,numBytes);
      }
    }

    // ==================================================================
    // launches
    // ==================================================================

    void MetalContext::sync()
    {
      Lock lock(mutex);
      @autoreleasepool { impl->sync(); }
    }

    void MetalContext::launchKernel(const std::string &entryPoint,
                                    vec3ui numBlocks, vec3ui blockSize,
                                    const void *args, size_t sizeOfArgs)
    {
      const size_t numThreads
        = size_t(numBlocks.x)*size_t(numBlocks.y)*size_t(numBlocks.z)
        * size_t(blockSize.x)*size_t(blockSize.y)*size_t(blockSize.z);
      if (numThreads == 0) return;
      if (numThreads > 0xffffffffull-Impl::THREADGROUP_SIZE)
        throw std::runtime_error("#barney.metal: launch is too large");
      Lock lock(mutex);
      @autoreleasepool {
        ComputeLaunchConstants constants = {};
        constants.args = impl->uploadArgs(args,sizeOfArgs);
        for (int i=0;i<3;i++) {
          constants.numBlocks[i] = numBlocks[i];
          constants.blockSize[i] = blockSize[i];
        }
        constants.numGroupsX = 
          uint32_t((numThreads+Impl::THREADGROUP_SIZE-1)/Impl::THREADGROUP_SIZE);
        impl->dispatch(entryPoint,&constants,sizeof(constants),numThreads);
      }
    }

    void MetalContext::launchRays(vec2i launchDims,
                                  const void *launchParams, size_t sizeOfLP)
    {
      const size_t numRays = size_t(launchDims.x)*size_t(launchDims.y);
      if (numRays == 0) return;
      Lock lock(mutex);
      @autoreleasepool {
        TraceLaunchConstants constants = {};
        constants.launchParams = impl->uploadArgs(launchParams,sizeOfLP);
        impl->dispatch("traceRays",&constants,sizeof(constants),numRays);
        // that's a lot of work, so have the GPU start on it already
        impl->commit();
      }
    }

    void MetalContext::launchBounds(const std::string &entryPoint,
                                    const BoundsConstants &args)
    {
      if (args.primCount <= 0) return;
      Lock lock(mutex);
      @autoreleasepool {
        TraceLaunchConstants constants = {};
        constants.launchParams = impl->uploadArgs(&args,sizeof(args));
        impl->dispatch(entryPoint,&constants,sizeof(constants),
                       (size_t)args.primCount);
      }
    }

    // ==================================================================
    // acceleration structures
    // ==================================================================

    MetalAccelRef
    MetalContext::Impl::buildAccel(MTLAccelerationStructureDescriptor *desc)
    {
      const MTLAccelerationStructureSizes sizes
        = [device accelerationStructureSizesWithDescriptor:desc];
      id<MTLAccelerationStructure> accel
        = [device newAccelerationStructureWithSize:sizes.accelerationStructureSize];
      // only needed during the build, and kept alive by the command buffer
      id<MTLBuffer> scratch
        = [device newBufferWithLength:std::max(sizes.buildScratchBufferSize,
                                               NSUInteger(16))
                              options:MTLResourceStorageModePrivate];
      if (!accel || !scratch)
        throw std::runtime_error
          ("#barney.metal: could not allocate acceleration structure");
      addResident(accel);

      commit();
      beginCommands();
      id<MTLAccelerationStructureCommandEncoder> builder
        = [commands accelerationStructureCommandEncoder];
      [builder buildAccelerationStructure:accel
                               descriptor:desc
                            scratchBuffer:scratch
                      scratchBufferOffset:0];
      [builder endEncoding];
      commit();

      auto result = std::make_shared<MetalAccel>();
      result->accel   = accel;
      result->context = this;
      return result;
    }

    MetalAccelRef
    MetalContext::buildAccel(const std::vector<TrianglesDesc> &geoms)
    {
      Lock lock(mutex);
      @autoreleasepool {
        NSMutableArray *geomDescs = [NSMutableArray array];
        for (auto &geom : geoms) {
          size_t vtxOffset, idxOffset;
          auto vertices = impl->findOrThrow(geom.vertices,0,vtxOffset);
          auto indices
            = impl->findOrThrow(geom.indices,
                                geom.numTriangles*sizeof(vec3i),idxOffset);
          auto desc
            = [MTLAccelerationStructureTriangleGeometryDescriptor descriptor];
          desc.vertexBuffer       = vertices->buffer;
          desc.vertexBufferOffset = vtxOffset;
          desc.vertexFormat       = MTLAttributeFormatFloat3;
          desc.vertexStride       = sizeof(vec3f);
          desc.indexBuffer        = indices->buffer;
          desc.indexBufferOffset  = idxOffset;
          desc.indexType          = MTLIndexTypeUInt32;
          desc.triangleCount      = geom.numTriangles;
          desc.opaque             = NO;
          // any-hit programs draw random numbers, and modify the ray
          desc.allowDuplicateIntersectionFunctionInvocation = NO;
          [geomDescs addObject:desc];
        }
        auto desc = [MTLPrimitiveAccelerationStructureDescriptor descriptor];
        desc.geometryDescriptors = geomDescs;
        MetalAccelRef result = impl->buildAccel(desc);
        result->mutex = &mutex;
        return result;
      }
    }

    MetalAccelRef
    MetalContext::buildAccel(const std::vector<BoxesDesc> &geoms)
    {
      Lock lock(mutex);
      @autoreleasepool {
        NSMutableArray *geomDescs = [NSMutableArray array];
        for (auto &geom : geoms) {
          size_t offset;
          auto boxes = impl->findOrThrow(geom.boxes,
                                         geom.numBoxes*sizeof(box3f),offset);
          auto desc
            = [MTLAccelerationStructureBoundingBoxGeometryDescriptor descriptor];
          desc.boundingBoxBuffer       = boxes->buffer;
          desc.boundingBoxBufferOffset = offset;
          desc.boundingBoxStride       = sizeof(box3f);
          desc.boundingBoxCount        = geom.numBoxes;
          desc.opaque                  = NO;
          desc.allowDuplicateIntersectionFunctionInvocation = NO;
          [geomDescs addObject:desc];
        }
        auto desc = [MTLPrimitiveAccelerationStructureDescriptor descriptor];
        desc.geometryDescriptors = geomDescs;
        MetalAccelRef result = impl->buildAccel(desc);
        result->mutex = &mutex;
        return result;
      }
    }

    MetalAccelRef
    MetalContext::buildAccel(const std::vector<InstanceDesc> &instances)
    {
      Lock lock(mutex);
      @autoreleasepool {
        typedef MTLAccelerationStructureInstanceDescriptor Instance;
        NSMutableArray *accels = [NSMutableArray array];
        std::unordered_map<MetalAccel *,uint32_t> accelIndex;

        id<MTLBuffer> buffer
          = [impl->device newBufferWithLength:instances.size()*sizeof(Instance)
                                      options:MTLResourceStorageModeShared];
        if (!buffer)
          throw std::runtime_error
            ("#barney.metal: could not allocate instance descriptors");
        Instance *out = (Instance *)[buffer contents];
        for (auto &instance : instances) {
          auto it = accelIndex.find(instance.accel.get());
          if (it == accelIndex.end()) {
            it = accelIndex.insert
              ({instance.accel.get(),uint32_t(accelIndex.size())}).first;
            [accels addObject:instance.accel->accel];
          }
          Instance desc = {};
          const vec3f columns[4] = { instance.xfm.l.vx, instance.xfm.l.vy,
                                     instance.xfm.l.vz, instance.xfm.p };
          for (int c=0;c<4;c++)
            desc.transformationMatrix.columns[c]
              = MTLPackedFloat3Make(columns[c].x,columns[c].y,columns[c].z);
          desc.options = MTLAccelerationStructureInstanceOptionNonOpaque;
          desc.mask    = 0xff;
          desc.accelerationStructureIndex = it->second;
          *out++ = desc;
        }
        auto desc = [MTLInstanceAccelerationStructureDescriptor descriptor];
        desc.instancedAccelerationStructures = accels;
        desc.instanceDescriptorBuffer        = buffer;
        desc.instanceCount                   = instances.size();
        MetalAccelRef result = impl->buildAccel(desc);
        result->mutex = &mutex;
        return result;
      }
    }

    uint64_t MetalContext::getResourceID(const MetalAccelRef &accel)
    {
      static_assert(sizeof(MTLResourceID) == sizeof(uint64_t),"unexpected size");
      const MTLResourceID resourceID = [accel->accel gpuResourceID];
      uint64_t result;
      memcpy(&result,&resourceID,sizeof(result));
      return result;
    }

  }
}
