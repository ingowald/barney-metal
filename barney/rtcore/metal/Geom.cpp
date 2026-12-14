// SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
//
// Created, with assistance from Claude, from files that came with the
// following original copyright:
//
// SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
// CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#include "rtcore/metal/Geom.h"
#include "rtcore/metal/MetalContext.h"

namespace BARNEY_NS {
  namespace rtc {

    static int findUserGeomTypeID(const std::string &name)
    {
#define USER_GEOM_TYPE(ID,typeName) if (name == #typeName) return ID;
#include "native/slang/userGeomTypes.inl"
#undef USER_GEOM_TYPE
      throw std::runtime_error
        ("#barney.metal: there is no slang implementation of geometry type '"
         +name+"' (this feature is not supported on the metal backend)");
    }

    GeomType::GeomType(Device *device,
                       Kind kind,
                       const std::string &typeName,
                       size_t sizeOfDD,
                       bool has_ah, bool has_ch)
      : device(device),
        kind(kind),
        sizeOfDD(sizeOfDD),
        typeName(typeName),
        typeID(kind == USER ? findUserGeomTypeID(typeName) : 0)
    {
      if (kind == TRIANGLES && typeName != "Triangles")
        throw std::runtime_error
          ("#barney.metal: unknown type of triangles geometry '"+typeName+"'");
    }

    Geom *GeomType::createGeom()
    { return new Geom(this); }

    Geom::Geom(GeomType *gt)
      : gt(gt),
        d_programData(gt->device->context->alloc(gt->sizeOfDD))
    {}

    Geom::~Geom()
    { gt->device->context->free(d_programData); }

    void Geom::setDD(const void *dd)
    { gt->device->upload(d_programData,dd,gt->sizeOfDD); }

    void Geom::setPrimCount(int primCount)
    {
      assert(gt->kind == GeomType::USER);
      this->numPrims = primCount;
    }

    void Geom::setVertices(Buffer *vertices, int numVertices)
    {
      assert(gt->kind == GeomType::TRIANGLES);
      this->d_vertices  = vertices ? vertices->getDD() : 0;
      this->numVertices = numVertices;
    }

    void Geom::setIndices(Buffer *indices, int numIndices)
    {
      assert(gt->kind == GeomType::TRIANGLES);
      this->d_indices = indices ? indices->getDD() : 0;
      this->numPrims  = numIndices;
    }

    bool Geom::isEmpty() const
    {
      return numPrims <= 0
        || (gt->kind == GeomType::TRIANGLES
            && (numVertices <= 0 || !d_vertices || !d_indices));
    }

  }
}
