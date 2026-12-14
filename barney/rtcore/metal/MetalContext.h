// SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
//
// Created, with assistance from Claude, from files that came with the
// following original copyright:
//
// SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
// CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#pragma once

/*! \file rtcore/metal/MetalContext.h Thin C++ wrapper around everything
    that barney needs from metal; this is the only thing in this backend
    that talks to metal. It plays the role that owl has for optix, and
    vulkanite for vulkan, but is a lot smaller because there are no
    pipelines and shader binding tables.

    There is one context per process, for the system's default GPU. All
    memory addresses are what metal calls 'GPU addresses', and cannot be
    dereferenced on the host. */

#include "rtcore/metal/metal-common.h"
#include <memory>
#include <mutex>
#include <string>

namespace BARNEY_NS {
  namespace rtc {

    /*! MUST match LaunchConstants in slang/compute.slang.h; in metal,
        uint3's are 16-byte aligned */
    struct ComputeLaunchConstants {
      uint64_t args;
      alignas(16) uint32_t numBlocks[4];
      alignas(16) uint32_t blockSize[4];
      uint32_t numGroupsX;
      uint32_t pad;
    };

    /*! MUST match TraceLaunchConstants in slang/trace.slang.h */
    struct TraceLaunchConstants {
      uint64_t launchParams;
      uint64_t pad[15];
    };

    /*! MUST match HitGroupRecord in slang/trace.slang.h */
    struct HitGroupRecord {
      uint64_t programData;
      uint64_t geomTypeID;
      uint64_t pad[2];
    };

    /*! MUST match BoundsConstants in slang/trace.slang.h */
    struct BoundsConstants {
      uint64_t primBounds;
      uint64_t record;
      int      primCount;
    };

    struct MetalAccel;
    typedef std::shared_ptr<MetalAccel> MetalAccelRef;

    struct MetalContext {
      /*! an embedded .metallib */
      struct DeviceModule {
        const char          *name;
        const unsigned char *begin;
        size_t               size;
      };

      struct TrianglesDesc {
        const void *vertices;
        const void *indices;
        int         numTriangles;
      };
      struct BoxesDesc {
        /*! array of box3f's */
        const void *boxes;
        int         numBoxes;
      };
      struct InstanceDesc {
        MetalAccelRef accel;
        affine3f      xfm;
      };

      static MetalContext *get();
      /*! empty string if metal can be used on this machine */
      static std::string unusableReason();

      // ------------------------------------------------------------------
      // memory
      // ------------------------------------------------------------------
      /*! initData, if given, is a host address */
      void *alloc(size_t numBytes, const void *initData = 0);
      void  free(void *ptr);
      /*! h_... are host addresses, d_... are device ones. There is no
          way of telling which one a given address is, so callers have
          to say so by using the right one of these. */
      void  copy(void *d_dst, const void *d_src, size_t numBytes);
      void  upload(void *d_dst, const void *h_src, size_t numBytes);
      void  download(void *h_dst, const void *d_src, size_t numBytes);
      void  memset(void *d_dst, int value, size_t numBytes);

      // ------------------------------------------------------------------
      // launches; these are asynchronous, but execute in order, and
      // everything that accesses memory from the host waits for them
      // ------------------------------------------------------------------
      void launchKernel(const std::string &entryPoint,
                        vec3ui numBlocks, vec3ui blockSize,
                        const void *args, size_t sizeOfArgs);
      void launchRays(vec2i launchDims,
                      const void *launchParams, size_t sizeOfLP);
      void launchBounds(const std::string &entryPoint,
                        const BoundsConstants &args);
      /*! wait for everything that got launched. throws if any of that
          failed on the device */
      void sync();

      // ------------------------------------------------------------------
      // acceleration structures
      // ------------------------------------------------------------------
      MetalAccelRef buildAccel(const std::vector<TrianglesDesc> &geoms);
      MetalAccelRef buildAccel(const std::vector<BoxesDesc> &geoms);
      MetalAccelRef buildAccel(const std::vector<InstanceDesc> &instances);
      /*! what a device program needs to refer to this accel */
      static uint64_t getResourceID(const MetalAccelRef &accel);

      std::string deviceName;

      struct Impl;
    private:
      MetalContext();
      std::unique_ptr<Impl> impl;
      std::recursive_mutex  mutex;
    };

    /*! all embedded modules; list ends with one whose name is null */
    extern const MetalContext::DeviceModule deviceModules[];
  }
}
