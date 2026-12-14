// SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
//
// Created, with assistance from Claude, from files that came with the
// following original copyright:
//
// SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
// CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "rtcore/metal/Device.h"
#include "rtcore/metal/Geom.h"
#include <memory>

namespace BARNEY_NS {
  namespace rtc {

    struct MetalAccel;
    struct HitGroupRecord;

    struct Group {
      Group(Device *device) : device(device) {}
      virtual ~Group() = default;

      virtual rtc::AccelHandle getDD() const { return 0; }
      virtual void buildAccel() = 0;
      void refitAccel() { buildAccel(); }
      virtual void setTransforms(const std::vector<affine3f> &xfms)
      { assert(0); }

      Device *const device;
    };

    /*! bottom-level accel over either triangles or user geometries */
    struct GeomGroup : public Group {
      GeomGroup(Device *device,
                GeomType::Kind kind,
                const std::vector<Geom *> &geoms);

      void buildAccel() override;

      GeomType::Kind      const kind;
      std::vector<Geom *> const geoms;
      /*! null if there are no non-empty geoms in this group */
      std::shared_ptr<MetalAccel>  accel;
      /*! one for each geometry in the accel */
      std::vector<HitGroupRecord>  records;
    };

    /*! what a rtc::AccelHandle points to. MUST match TraversableWorld in
        rtcore/vulkan/slang/trace.slang.h */
    struct TraversableWorld {
      /*! address of the accel's resource ID */
      uint64_t traversable;
      /*! the IDs that were passed to createInstanceGroup() */
      uint64_t instIDs;
      /*! for each instance, index of its first geometry's record */
      uint64_t firstRecord;
      uint64_t records;
    };

    struct InstanceGroup : public Group {
      InstanceGroup(Device *device,
                    const std::vector<Group *>  &groups,
                    const std::vector<int>      &instIDs,
                    const std::vector<affine3f> &xfms);
      ~InstanceGroup() override;

      rtc::AccelHandle getDD() const override
      { return (rtc::AccelHandle)d_world; }
      void buildAccel() override;
      void setTransforms(const std::vector<affine3f> &xfms) override;

      std::vector<Group *> const groups;
      std::vector<int>     const instIDs;
      std::vector<affine3f> xfms;
      std::shared_ptr<MetalAccel> accel;
      /*! device copy of a TraversableWorld, and what that points to; all
          null if world is empty */
      void *d_world       = 0;
      void *d_resourceID  = 0;
      void *d_instIDs     = 0;
      void *d_firstRecord = 0;
      void *d_records     = 0;
    private:
      void releaseAccel();
    };

  }
}
