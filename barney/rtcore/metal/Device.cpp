// SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
//
// Created, with assistance from Claude, from files that came with the
// following original copyright:
//
// SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
// CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "rtcore/metal/AppInterface.h"
#include "rtcore/metal/MetalContext.h"

namespace BARNEY_NS {
  namespace rtc {

    int physicalDeviceCount()
    {
      // we only ever use the system's default GPU
      return MetalContext::unusableReason().empty() ? 1 : 0;
    }

    std::string unusableReason()
    { return MetalContext::unusableReason(); }

    size_t getPhysicalDeviceHash(int gpuID)
    { return (size_t)gpuID; }

    // ------------------------------------------------------------------
    // trace kernel
    // ------------------------------------------------------------------
    TraceKernel2D::TraceKernel2D(Device *device, size_t sizeOfLP)
      : device(device), sizeOfLP(sizeOfLP)
    {}

    void TraceKernel2D::launch(vec2i launchDims,
                               const void *kernelData)
    { device->context->launchRays(launchDims,kernelData,sizeOfLP); }

    // ------------------------------------------------------------------
    // device
    // ------------------------------------------------------------------
    Device::Device(int physicalGPU)
      : context(MetalContext::get()),
        physicalID(physicalGPU)
    {}

    Device::~Device()
    {}

    std::string Device::toString() const
    { return "rtc::metal::Device("+context->deviceName+")"; }

    void Device::copyAsync(void *d_dst, const void *d_src, size_t numBytes)
    { context->copy(d_dst,d_src,numBytes); }

    void Device::uploadAsync(void *d_dst, const void *h_src, size_t numBytes)
    { context->upload(d_dst,h_src,numBytes); }

    void Device::downloadAsync(void *h_dst, const void *d_src, size_t numBytes)
    { context->download(h_dst,d_src,numBytes); }

    void Device::memsetAsync(void *mem, int value, size_t numBytes)
    { context->memset(mem,value,numBytes); }

    void *Device::allocHost(size_t numBytes)
    { return numBytes ? malloc(numBytes) : nullptr; }

    void Device::freeHost(void *mem)
    { ::free(mem); }

    void *Device::allocMem(size_t numBytes)
    { return context->alloc(numBytes); }

    void Device::freeMem(void *mem)
    { context->free(mem); }

    Buffer *Device::createBuffer(size_t numBytes, const void *initValues)
    { return new Buffer(this,numBytes,initValues); }

    void Device::freeBuffer(Buffer *buffer)
    { delete buffer; }

    TextureData *Device::createTextureData(vec3i dims,
                                           rtc::DataType format,
                                           const void *texels)
    { return new TextureData(this,dims,format,texels); }

    void Device::freeTextureData(TextureData *td)
    { delete td; }

    void Device::freeTexture(Texture *tex)
    { delete tex; }

    void Device::sync()
    { context->sync(); }

    void Device::buildPipeline()
    {/* there's only one, and that always has all geometry types */}

    void Device::buildSBT()
    {/* each instance group has its own records, see there */}

    void Device::freeGeomType(GeomType *gt)
    { delete gt; }

    void Device::freeGeom(Geom *geom)
    { delete geom; }

    Group *Device::createTrianglesGroup(const std::vector<Geom *> &geoms)
    { return new GeomGroup(this,GeomType::TRIANGLES,geoms); }

    Group *Device::createUserGeomsGroup(const std::vector<Geom *> &geoms)
    { return new GeomGroup(this,GeomType::USER,geoms); }

    Group *
    Device::createInstanceGroup(const std::vector<Group *>  &groups,
                                const std::vector<int>      &instIDs,
                                const std::vector<affine3f> &xfms)
    { return new InstanceGroup(this,groups,instIDs,xfms); }

    void Device::freeGroup(Group *group)
    { delete group; }

  }
}
