// SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
//
// Created, with assistance from Claude, from files that came with the
// following original copyright:
//
// SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
// CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

/*! \file native/slang/userGeomTypes.inl All user geometry types that the
    metal backend can trace; gets included by both slang and C++. The IDs
    are what is in pad[0] of a geometry's HitGroupRecord; 0 is for
    triangles. No include guard, this is supposed to be included with
    different macros */
USER_GEOM_TYPE( 1,Spheres)
USER_GEOM_TYPE( 2,Cylinders)
USER_GEOM_TYPE( 3,Capsules)
USER_GEOM_TYPE( 4,Cones)
USER_GEOM_TYPE( 5,StructuredMC)
USER_GEOM_TYPE( 6,StructuredMC_Iso)
USER_GEOM_TYPE( 7,UMeshMC)
USER_GEOM_TYPE( 8,UMeshMC_Iso)
USER_GEOM_TYPE( 9,BlockStructuredMC)
USER_GEOM_TYPE(10,BlockStructuredMC_Iso)
USER_GEOM_TYPE(11,NanoVDBMC_float)
USER_GEOM_TYPE(12,NanoVDBMC_fp4)
USER_GEOM_TYPE(13,NanoVDBMC_fp8)
USER_GEOM_TYPE(14,NanoVDBMC_fp16)
USER_GEOM_TYPE(15,NanoVDBMC_fpn)
