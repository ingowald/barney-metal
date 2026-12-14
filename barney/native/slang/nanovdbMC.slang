// SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
//
// Created, with assistance from Claude, from files that came with the
// following original copyright:
//
// SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
// CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

/*! \file native/slang/nanovdbMC.slang Slang version of
    native/volume/NanoVDB.dev.cu */

#include "native/slang/mcAccel.slang.h"
#include "native/slang/nanovdb.slang.h"

EXPORT_MC_VOLUME(NanoVDBMC_float,NanoVDBSampler<NanoVDBFloat>)
EXPORT_MC_VOLUME(NanoVDBMC_fp4,  NanoVDBSampler<NanoVDBFp4>)
EXPORT_MC_VOLUME(NanoVDBMC_fp8,  NanoVDBSampler<NanoVDBFp8>)
EXPORT_MC_VOLUME(NanoVDBMC_fp16, NanoVDBSampler<NanoVDBFp16>)
EXPORT_MC_VOLUME(NanoVDBMC_fpn,  NanoVDBSampler<NanoVDBFpN>)
