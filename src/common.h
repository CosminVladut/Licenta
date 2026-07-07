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

inline constexpr u16 kVecVBlank = 0x0040;
inline constexpr u16 kVecStat = 0x0048;
inline constexpr u16 kVecTimer = 0x0050;
inline constexpr u16 kVecSerial = 0x0058;
inline constexpr u16 kVecJoypad = 0x0060;

inline constexpr u16 kVramStart = 0x8000;
inline constexpr u16 kCartRamStart = 0xA000;
inline constexpr u16 kWramStart = 0xC000;
inline constexpr u16 kEchoStart = 0xE000;
inline constexpr u16 kOamStart = 0xFE00;
inline constexpr u16 kOamEnd = 0xFE9F;
inline constexpr u16 kUnusableEnd = 0xFEFF;
inline constexpr u16 kIoStart = 0xFF00;
inline constexpr u16 kHramStart = 0xFF80;

inline constexpr u16 kRegJoyp = 0xFF00;
inline constexpr u16 kRegSb = 0xFF01;
inline constexpr u16 kRegSc = 0xFF02;
inline constexpr u16 kRegDiv = 0xFF04;
inline constexpr u16 kRegTima = 0xFF05;
inline constexpr u16 kRegTma = 0xFF06;
inline constexpr u16 kRegTac = 0xFF07;
inline constexpr u16 kRegIf = 0xFF0F;
inline constexpr u16 kRegNr10 = 0xFF10;
inline constexpr u16 kRegNr11 = 0xFF11;
inline constexpr u16 kRegNr12 = 0xFF12;
inline constexpr u16 kRegNr13 = 0xFF13;
inline constexpr u16 kRegNr14 = 0xFF14;
inline constexpr u16 kRegNr21 = 0xFF16;
inline constexpr u16 kRegNr22 = 0xFF17;
inline constexpr u16 kRegNr23 = 0xFF18;
inline constexpr u16 kRegNr24 = 0xFF19;
inline constexpr u16 kRegNr30 = 0xFF1A;
inline constexpr u16 kRegNr31 = 0xFF1B;
inline constexpr u16 kRegNr32 = 0xFF1C;
inline constexpr u16 kRegNr33 = 0xFF1D;
inline constexpr u16 kRegNr34 = 0xFF1E;
inline constexpr u16 kRegNr41 = 0xFF20;
inline constexpr u16 kRegNr42 = 0xFF21;
inline constexpr u16 kRegNr43 = 0xFF22;
inline constexpr u16 kRegNr44 = 0xFF23;
inline constexpr u16 kRegNr50 = 0xFF24;
inline constexpr u16 kRegNr51 = 0xFF25;
inline constexpr u16 kRegNr52 = 0xFF26;
inline constexpr u16 kWaveRamStart = 0xFF30;
inline constexpr u16 kWaveRamEnd = 0xFF3F;
inline constexpr u16 kRegLcdc = 0xFF40;
inline constexpr u16 kRegStat = 0xFF41;
inline constexpr u16 kRegScy = 0xFF42;
inline constexpr u16 kRegScx = 0xFF43;
inline constexpr u16 kRegLy = 0xFF44;
inline constexpr u16 kRegLyc = 0xFF45;
inline constexpr u16 kRegDma = 0xFF46;
inline constexpr u16 kRegBgp = 0xFF47;
inline constexpr u16 kRegObp0 = 0xFF48;
inline constexpr u16 kRegObp1 = 0xFF49;
inline constexpr u16 kRegWy = 0xFF4A;
inline constexpr u16 kRegWx = 0xFF4B;
inline constexpr u16 kRegIe = 0xFFFF;
