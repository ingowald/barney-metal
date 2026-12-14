// SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
//
// Created, with assistance from Claude, from files that came with the
// following original copyright:
//
// SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
// CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

/*! \file native/slang/structuredData.slang Slang version of
    native/volume/StructuredData.dev.cu */

#include "native/slang/mcAccel.slang.h"
#include "native/slang/structuredData.slang.h"

EXPORT_MC_VOLUME(StructuredMC,StructuredDataSampler)
EXPORT_MC_ISOSURFACE(StructuredMC_Iso,StructuredDataSampler)
