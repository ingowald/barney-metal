// SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
//
// Created, with assistance from Claude, from files that came with the
// following original copyright:
//
// SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
// CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "rtcore/metal/Group.h"
#include "rtcore/metal/MetalContext.h"
#include <map>

namespace BARNEY_NS {
  namespace rtc {

    rtc::AccelHandle getAccelHandle(Group *ig)
    { return ig->getDD(); }

    // ==================================================================
    // geom group
    // ==================================================================

    GeomGroup::GeomGroup(Device *device,
                         GeomType::Kind kind,
                         const std::vector<Geom *> &geoms)
      : Group(device), kind(kind), geoms(geoms)
    {}

    void GeomGroup::buildAccel()
    {
      auto context = device->context;
      accel = {};
      records.clear();

      std::vector<Geom *> nonEmpty;
      for (auto geom : geoms)
        if (geom && !geom->isEmpty()) {
          nonEmpty.push_back(geom);
          HitGroupRecord record = {};
          record.programData = (uint64_t)geom->d_programData;
          record.geomTypeID  = geom->gt->typeID;
          records.push_back(record);
        }
      if (nonEmpty.empty())
        return;

      if (kind == GeomType::TRIANGLES) {
        std::vector<MetalContext::TrianglesDesc> descs;
        for (auto geom : nonEmpty)
          descs.push_back({geom->d_vertices,geom->d_indices,geom->numPrims});
        accel = context->buildAccel(descs);
        return;
      }

      std::vector<MetalContext::BoxesDesc> descs;
      std::vector<void *> tmpMem;
      for (size_t i=0;i<nonEmpty.size();i++) {
        auto geom     = nonEmpty[i];
        void *d_boxes = context->alloc(geom->numPrims*sizeof(box3f));
        void *d_record = context->alloc(sizeof(records[i]),&records[i]);
        tmpMem.push_back(d_boxes);
        tmpMem.push_back(d_record);
        BoundsConstants args;
        args.primBounds = (uint64_t)d_boxes;
        args.record     = (uint64_t)d_record;
        args.primCount  = geom->numPrims;
        context->launchBounds(geom->gt->typeName+"_bounds",args);
        descs.push_back({d_boxes,geom->numPrims});
      }
      accel = context->buildAccel(descs);
      // (this won't get re-used before the build is done)
      for (auto mem : tmpMem)
        context->free(mem);
    }

    // ==================================================================
    // instance group
    // ==================================================================

    InstanceGroup::InstanceGroup(Device *device,
                                 const std::vector<Group *>  &groups,
                                 const std::vector<int>      &instIDs,
                                 const std::vector<affine3f> &xfms)
      : Group(device), groups(groups), instIDs(instIDs), xfms(xfms)
    {
      assert(groups.size() == instIDs.size());
      assert(groups.size() == xfms.size());
    }

    InstanceGroup::~InstanceGroup()
    { releaseAccel(); }

    void InstanceGroup::releaseAccel()
    {
      accel = {};
      for (auto mem : { &d_world, &d_resourceID, &d_instIDs,
                        &d_firstRecord, &d_records }) {
        device->context->free(*mem);
        *mem = 0;
      }
    }

    void InstanceGroup::setTransforms(const std::vector<affine3f> &xfms)
    {
      assert(xfms.size() == groups.size());
      this->xfms = xfms;
    }

    void InstanceGroup::buildAccel()
    {
      auto context = device->context;
      releaseAccel();

      std::vector<MetalContext::InstanceDesc> instances;
      std::vector<int>            activeInstIDs;
      std::vector<uint32_t>       firstRecord;
      std::vector<HitGroupRecord> records;
      // groups that get instantiated several times can share records
      std::map<GeomGroup *,uint32_t> firstRecordOf;
      for (size_t i=0;i<groups.size();i++) {
        GeomGroup *gg = dynamic_cast<GeomGroup *>(groups[i]);
        if (!gg || !gg->accel) continue;
        auto it = firstRecordOf.find(gg);
        if (it == firstRecordOf.end()) {
          it = firstRecordOf.insert({gg,uint32_t(records.size())}).first;
          records.insert(records.end(),gg->records.begin(),gg->records.end());
        }
        firstRecord.push_back(it->second);
        activeInstIDs.push_back(instIDs[i]);
        instances.push_back({gg->accel,xfms[i]});
      }
      if (instances.empty()) return;

      accel = context->buildAccel(instances);

      const uint64_t resourceID = MetalContext::getResourceID(accel);
      d_resourceID  = context->alloc(sizeof(resourceID),&resourceID);
      d_instIDs     = context->alloc(activeInstIDs.size()*sizeof(int),
                                     activeInstIDs.data());
      d_firstRecord = context->alloc(firstRecord.size()*sizeof(uint32_t),
                                     firstRecord.data());
      d_records     = context->alloc(records.size()*sizeof(HitGroupRecord),
                                     records.data());
      TraversableWorld world;
      world.traversable = (uint64_t)d_resourceID;
      world.instIDs     = (uint64_t)d_instIDs;
      world.firstRecord = (uint64_t)d_firstRecord;
      world.records     = (uint64_t)d_records;
      d_world = context->alloc(sizeof(world),&world);
    }

  }
}
