#pragma once

#include <cstdint>

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using u64 = std::uint64_t;
using i8 = std::int8_t;
using i16 = std::int16_t;
using i32 = std::int32_t;
using i64 = std::int64_t;

inline constexpr u32 kLcdWidth = 160;
inline constexpr u32 kLcdHeight = 144;
inline constexpr u32 kCyclesPerFrame = 70224;

inline constexpr u8 kIntVBlank = 1 << 0;
inline constexpr u8 kIntStat = 1 << 1;
inline constexpr u8 kIntTimer = 1 << 2;
inline constexpr u8 kIntSerial = 1 << 3;
inline constexpr u8 kIntJoypad = 1 << 4;
