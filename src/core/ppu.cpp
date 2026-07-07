#include "core/ppu.h"

#include <algorithm>

#include "core/savestate.h"

namespace {

constexpr u32 kDotsPerLine = 456;
constexpr u32 kLinesPerFrame = 154;
constexpr u32 kMode2End = 80;
constexpr u32 kMode3End = kMode2End + 172;

// [eroare hardware DMG] coruperea OAM: o incrementare/decrementare pe 16 biți sau o scriere în OAM în timpul modului 2 corupe un rând. Algoritm reimplementat după comportamentul documentat și după SameBoy (MIT) Core/memory.c.
u16 glitch(u16 a, u16 b, u16 c) {
    return static_cast<u16>(((a ^ c) & (b ^ c)) ^ c);
}
u16 glitchRead(u16 a, u16 b, u16 c) {
    return static_cast<u16>(b | (a & c));
}
u16 glitchReadSecondary(u16 a, u16 b, u16 c, u16 d) {
    return static_cast<u16>((b & (a | c | d)) | (a & c & d));
}
u16 glitchTertiary1(u16 a, u16 b, u16 c, u16 d, u16 e) {
    return static_cast<u16>(c | (a & b & d & e));
}
u16 glitchTertiary2(u16 a, u16 b, u16 c, u16 d, u16 e) {
    return static_cast<u16>((c & (a | b | d | e)) | (a & b & d & e));
}
u16 glitchTertiary3(u16 a, u16 b, u16 c, u16 d, u16 e) {
    return static_cast<u16>((c & (a | b | d | e)) | (b & d & e));
}
u16 glitchQuaternary(u16 a, u16 b, u16 c, u16 d, u16 e, u16 f, u16 g, u16 h) {
    (void)a;
    return static_cast<u16>((e & (h | g | (static_cast<u16>(~d) & f) | c | b)) | (c & g & h));
}

}

void Ppu::tick(u32 tcycles, u8& intFlags) {
    if(!(lcdc & kLcdcEnable)) {
        return;
    }
    for(u32 i = 0; i < tcycles; ++i) {
        ++dot;
        if(ly < kLcdHeight && dot == kMode3End) {
            renderScanline();
        }
        if(dot == kDotsPerLine) {
            dot = 0;
            ++ly;
            if(ly == kLcdHeight) {
                intFlags |= kIntVBlank;
                frameDone = true;
            }
            if(ly == kLinesPerFrame) {
                ly = 0;
                windowLine = 0;
            }
        }
        updateStat(intFlags);
    }
}

void Ppu::updateStat(u8& intFlags) {
    u8 mode;
    if(ly >= kLcdHeight) {
        mode = 1;
    } else if(dot < kMode2End) {
        mode = 2;
    } else if(dot < kMode3End) {
        mode = 3;
    } else {
        mode = 0;
    }
    bool lycMatch = (ly == lyc);
    stat = 0x80 | (stat & 0x78) | (lycMatch ? kStatLycFlag : 0x00) | mode;
    bool line = ((stat & kStatMode0Int) && mode == 0)
             || ((stat & kStatMode1Int) && mode == 1)
             || ((stat & kStatMode2Int) && mode == 2)
             || ((stat & kStatLycInt) && lycMatch);
    if(line && !statLine) {
        intFlags |= kIntStat;
    }
    statLine = line;
}

u8 Ppu::fetchTilePixel(u8 tx, u8 ty, bool highMap) const {
    u16 mapBase = highMap ? 0x1C00 : 0x1800;
    u8 tileIndex = vram[mapBase + (ty / 8) * 32 + (tx / 8)];
    u16 tileAddr;
    if(lcdc & kLcdcTileData) {
        tileAddr = tileIndex * 16;
    } else {
        tileAddr = static_cast<u16>(0x1000 + static_cast<i8>(tileIndex) * 16);
    }
    u8 lo = vram[tileAddr + (ty & 7) * 2];
    u8 hi = vram[tileAddr + (ty & 7) * 2 + 1];
    u8 shift = 7 - (tx & 7);
    return static_cast<u8>((((hi >> shift) & 1) << 1) | ((lo >> shift) & 1));
}

void Ppu::renderScanline() {
    std::array<u8, kLcdWidth> bgIndex{};
    u32* line = fb.data() + static_cast<u32>(ly) * kLcdWidth;
    if(lcdc & kLcdcBgEnable) {
        u8 mapY = static_cast<u8>(ly + scy);
        for(u32 x = 0; x < kLcdWidth; ++x) {
            bgIndex[x] = fetchTilePixel(static_cast<u8>(x + scx), mapY, lcdc & kLcdcBgMap);
        }
        if((lcdc & kLcdcWindowEnable) && ly >= wy && wx <= 166) {
            i32 startX = wx - 7;
            for(i32 x = std::max(startX, 0); x < static_cast<i32>(kLcdWidth); ++x) {
                bgIndex[x] = fetchTilePixel(static_cast<u8>(x - startX), windowLine, lcdc & kLcdcWindowMap);
            }
            ++windowLine;
        }
    }
    for(u32 x = 0; x < kLcdWidth; ++x) {
        line[x] = shades[(bgp >> (bgIndex[x] * 2)) & 0x03];
    }
    if(lcdc & kLcdcObjEnable) {
        renderSprites(line, bgIndex.data());
    }
}

void Ppu::renderSprites(u32* line, const u8* bgIndex) {
    u8 height = (lcdc & kLcdcObjSize) ? 16 : 8;
    std::array<u8, 10> selected{};
    u32 count = 0;
    for(u8 i = 0; i < 40 && count < 10; ++i) {
        i32 sy = oam[i * 4] - 16;
        if(static_cast<i32>(ly) >= sy && static_cast<i32>(ly) < sy + height) {
            selected[count] = i;
            ++count;
        }
    }
    std::stable_sort(selected.begin(), selected.begin() + count,
                     [this](u8 lhs, u8 rhs) {
                         return oam[lhs * 4 + 1] < oam[rhs * 4 + 1];
                     });
    for(i32 s = static_cast<i32>(count) - 1; s >= 0; --s) {
        u8 i = selected[s];
        i32 sy = oam[i * 4] - 16;
        i32 sx = oam[i * 4 + 1] - 8;
        u8 tileIndex = oam[i * 4 + 2];
        u8 attr = oam[i * 4 + 3];
        u8 row = static_cast<u8>(ly - sy);
        if(attr & 0x40) {
            row = height - 1 - row;
        }
        if(height == 16) {
            tileIndex = (tileIndex & 0xFE) | (row >= 8 ? 1 : 0);
            row &= 7;
        }
        u16 tileAddr = tileIndex * 16 + row * 2;
        u8 lo = vram[tileAddr];
        u8 hi = vram[tileAddr + 1];
        u8 palette = (attr & 0x10) ? obp1 : obp0;
        for(u8 px = 0; px < 8; ++px) {
            i32 x = sx + px;
            if(x < 0 || x >= static_cast<i32>(kLcdWidth)) {
                continue;
            }
            u8 shift = (attr & 0x20) ? px : (7 - px);
            u8 color = static_cast<u8>((((hi >> shift) & 1) << 1) | ((lo >> shift) & 1));
            if(color == 0) {
                continue;
            }
            if((attr & 0x80) && bgIndex[x] != 0) {
                continue;
            }
            line[x] = shades[(palette >> (color * 2)) & 0x03];
        }
    }
}

u8 Ppu::readReg(u16 addr) const {
    switch(addr) {
        case kRegLcdc: {
            return lcdc;
        }
        case kRegStat: {
            return stat | 0x80;
        }
        case kRegScy: {
            return scy;
        }
        case kRegScx: {
            return scx;
        }
        case kRegLy: {
            return ly;
        }
        case kRegLyc: {
            return lyc;
        }
        case kRegBgp: {
            return bgp;
        }
        case kRegObp0: {
            return obp0;
        }
        case kRegObp1: {
            return obp1;
        }
        case kRegWy: {
            return wy;
        }
        case kRegWx: {
            return wx;
        }
        default: {
            return 0xFF;
        }
    }
}

void Ppu::writeReg(u16 addr, u8 value, u8& intFlags) {
    switch(addr) {
        case kRegLcdc: {
            bool wasOn = lcdc & kLcdcEnable;
            lcdc = value;
            bool isOn = lcdc & kLcdcEnable;
            if(!isOn) {
                ly = 0;
                dot = 0;
                windowLine = 0;
                stat &= 0xF8;
                statLine = false;
                fb.fill(shades[0]);
            } else if(!wasOn) {
                dot = 4;  // [particularitate hardware DMG] PPU repornește la dot 4 când LCD-ul este reactivat
                ly = 0;
                windowLine = 0;
                statLine = false;
            }
            break;
        }
        case kRegStat: {
            // [particularitate hardware DMG] orice scriere în STAT se comportă un ciclu ca și
            // cum s-ar fi scris 0xFF: în HBlank, VBlank sau la coincidența LY=LYC apare o
            // întrerupere STAT falsă (Road Rash depinde de acest defect)
            u8 mode = stat & 0x03;
            if((lcdc & kLcdcEnable) && !statLine && (mode == 0 || mode == 1 || (stat & kStatLycFlag))) {
                intFlags |= kIntStat;
                statLine = true;
            }
            stat = (stat & 0x87) | (value & 0x78);
            break;
        }
        case kRegScy: {
            scy = value;
            break;
        }
        case kRegScx: {
            scx = value;
            break;
        }
        case kRegLyc: {
            lyc = value;
            break;
        }
        case kRegBgp: {
            bgp = value;
            break;
        }
        case kRegObp0: {
            obp0 = value;
            break;
        }
        case kRegObp1: {
            obp1 = value;
            break;
        }
        case kRegWy: {
            wy = value;
            break;
        }
        case kRegWx: {
            wx = value;
            break;
        }
        default: {
            break;
        }
    }
}

u8 Ppu::readVram(u16 addr) const {
    return vram[addr & 0x1FFF];
}

void Ppu::writeVram(u16 addr, u8 value) {
    vram[addr & 0x1FFF] = value;
}

i32 Ppu::oamAccessedRow() const {
    if(!(lcdc & kLcdcEnable) || ly >= kLcdHeight || dot >= kMode2End) {
        return -1;
    }
    return static_cast<i32>(dot / 4 + 1) * 8;
}

void Ppu::oamBugWrite() {  // [eroare hardware DMG] corupe rândul din OAM parcurs în acel moment de PPU
    i32 ar = oamAccessedRow();
    if(ar < 8) {
        return;
    }
    auto W = [this](i32 o) -> u16 { return static_cast<u16>(oam[o] | (oam[o + 1] << 8)); };
    auto SW = [this](i32 o, u16 v) { oam[o] = static_cast<u8>(v); oam[o + 1] = static_cast<u8>(v >> 8); };
    SW(ar, glitch(W(ar), W(ar - 8), W(ar - 4)));
    for(i32 i = 2; i < 8; ++i) {
        oam[ar + i] = oam[ar - 8 + i];
    }
}

void Ppu::oamBugRead() {
    i32 ar = oamAccessedRow();
    if(ar < 8) {
        return;
    }
    auto W = [this](i32 o) -> u16 { return static_cast<u16>(oam[o] | (oam[o + 1] << 8)); };
    auto SW = [this](i32 o, u16 v) { oam[o] = static_cast<u8>(v); oam[o + 1] = static_cast<u8>(v >> 8); };
    if((ar & 0x18) == 0x10) {
        if(ar < 0x98) {
            SW(ar - 8, glitchReadSecondary(W(ar - 16), W(ar - 8), W(ar), W(ar - 4)));
            for(i32 i = 0; i < 8; ++i) {
                oam[ar - 0x10 + i] = oam[ar - 0x08 + i];
            }
        }
    } else if((ar & 0x18) == 0x00) {
        if(ar < 0x98) {
            if(ar == 0x40) {
                SW(ar - 8, glitchQuaternary(W(0), W(ar), W(ar - 4), W(ar - 6),
                                            W(ar - 8), W(ar - 14), W(ar - 16), W(ar - 32)));
            } else if(ar == 0x20) {
                SW(ar - 8, glitchTertiary2(W(ar), W(ar - 4), W(ar - 8), W(ar - 16), W(ar - 32)));
            } else if(ar == 0x60) {
                SW(ar - 8, glitchTertiary3(W(ar), W(ar - 4), W(ar - 8), W(ar - 16), W(ar - 32)));
            } else {
                SW(ar - 8, glitchTertiary1(W(ar), W(ar - 4), W(ar - 8), W(ar - 16), W(ar - 32)));
            }
            for(i32 i = 0; i < 8; ++i) {
                oam[ar - 0x10 + i] = oam[ar - 0x20 + i] = oam[ar - 0x08 + i];
            }
        }
    } else {
        u16 g = glitchRead(W(ar), W(ar - 8), W(ar - 4));
        SW(ar - 8, g);
        SW(ar, g);
    }
    for(i32 i = 0; i < 8; ++i) {
        oam[ar + i] = oam[ar - 8 + i];
    }
    if(ar == 0x80) {
        for(i32 i = 0; i < 8; ++i) {
            oam[i] = oam[ar + i];
        }
    }
}

u8 Ppu::readOam(u16 addr) const {
    return oam[addr & 0xFF];
}

void Ppu::writeOam(u16 addr, u8 value) {
    oam[addr & 0xFF] = value;
}

const u32* Ppu::framebuffer() const {
    return fb.data();
}

bool Ppu::frameReady() {
    bool ready = frameDone;
    frameDone = false;
    return ready;
}

void Ppu::serialize(StateOut& s) const {
    s.put(vram);
    s.put(oam);
    s.put(dot);
    s.put(ly);
    s.put(windowLine);
    s.put(statLine);
    s.put(frameDone);
    s.put(lcdc);
    s.put(stat);
    s.put(scy);
    s.put(scx);
    s.put(lyc);
    s.put(bgp);
    s.put(obp0);
    s.put(obp1);
    s.put(wy);
    s.put(wx);
}

void Ppu::deserialize(StateIn& s) {
    s.get(vram);
    s.get(oam);
    s.get(dot);
    s.get(ly);
    s.get(windowLine);
    s.get(statLine);
    s.get(frameDone);
    s.get(lcdc);
    s.get(stat);
    s.get(scy);
    s.get(scx);
    s.get(lyc);
    s.get(bgp);
    s.get(obp0);
    s.get(obp1);
    s.get(wy);
    s.get(wx);
}
