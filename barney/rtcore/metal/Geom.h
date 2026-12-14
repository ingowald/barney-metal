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
#include "rtcore/metal/Buffer.h"

namespace BARNEY_NS {
  namespace rtc {

    struct GeomType {
      typedef enum { TRIANGLES, USER } Kind;

      GeomType(Device *device,
               Kind kind,
               const std::string &typeName,
               size_t sizeOfDD,
               bool has_ah, bool has_ch);

      Geom *createGeom();

      Device *const device;
      Kind    const kind;
      size_t  const sizeOfDD;
      std::string const typeName;
      /*! how device code knows which programs to call, see
          native/slang/userGeomTypes.inl */
      int     const typeID;
    };

    /*! describes a geometry; acceleration structures are in the GeomGroups */
    struct Geom {
      Geom(GeomType *gt);
      virtual ~Geom();

      void setDD(const void *dd);

      /*! only for user geoms */
      void setPrimCount(int primCount);
      /*! only for triangle geoms */
      void setVertices(Buffer *vertices, int numVertices);
      void setIndices(Buffer *indices, int numIndices);

      /*! whether there is anything in this geometry that we could build
          an acceleration structure over */
      bool isEmpty() const;

      GeomType *const gt;
      /*! device copy of the program data */
      void *d_programData = 0;
      int   numPrims      = 0;
      void *d_vertices    = 0;
      int   numVertices   = 0;
      void *d_indices     = 0;
    };

  }
}
