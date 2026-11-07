// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
enum class GpuReadbacksMode { Disabled, Precise };
struct TestSettings {
 GpuReadbacksMode mode=GpuReadbacksMode::Precise;
 GpuReadbacksMode GetReadbacksMode() const {return mode;}
};
inline TestSettings EmulatorSettings;
