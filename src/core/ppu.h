#pragma once

#include <array>

#include "common.h"

struct StateOut;
struct StateIn;

class Ppu {
public:
    void tick(u32 tcycles, u8& intFlags);
    void serialize(StateOut& s) const;
    void deserialize(StateIn& s);

    u8 readReg(u16 addr) const;
    void writeReg(u16 addr, u8 value);
    u8 readVram(u16 addr) const;
    void writeVram(u16 addr, u8 value);
    u8 readOam(u16 addr) const;
    void writeOam(u16 addr, u8 value);
    void oamBugWrite();
    void oamBugRead();

    const u32* framebuffer() const;
    bool frameReady();

private:
    std::array<u8, 0x2000> vram{};
    std::array<u8, 0x100> oam{};
    std::array<u32, kLcdWidth * kLcdHeight> fb{};
    static constexpr u32 shades[4] = {0xFFFFFFFF, 0xFFAAAAAA, 0xFF555555, 0xFF000000};

    u32 dot = 0;
    u8 ly = 0;
    u8 windowLine = 0;
    bool statLine = false;
    bool frameDone = false;

    u8 lcdc = 0x91;
    u8 stat = 0x85;
    u8 scy = 0;
    u8 scx = 0;
    u8 lyc = 0;
    u8 bgp = 0xFC;
    u8 obp0 = 0;
    u8 obp1 = 0;
    u8 wy = 0;
    u8 wx = 0;

    void renderScanline();
    void renderSprites(u32* line, const u8* bgIndex);
    u8 fetchTilePixel(u8 tx, u8 ty, bool highMap) const;
    void updateStat(u8& intFlags);
    i32 oamAccessedRow() const;
};
