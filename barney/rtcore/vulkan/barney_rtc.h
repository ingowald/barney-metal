// SPDX-FileCopyrightText: Copyright (c) 2025-2026 Ingo Wald
//
// Created, with assistance from Claude, from files that came with the
// following original copyright:
//
// SPDX-FileCopyrightText: Copyright (c) 2025-2026 NVIDIA
// CORPORATION & AFFILIATES. All rights reserved.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include "rtcore/vulkan/vulkan-common.h"
#include "rtcore/vulkan/AppInterface.h"
#include "rtcore/vulkan/ComputeInterface.h"
#include "rtcore/vulkan/TraceInterface.h"

/*! tells the barney/native/ and barney/anari/ components that use this
    backend which kind of backend it is */
#define BARNEY_RTC_VULKAN 1
/*! device code is in slang, not in the .cu files */
#define BARNEY_RTC_SLANG 1

inline void rtc_check() {}
