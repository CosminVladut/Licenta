#include "core/bus.h"

#include "core/savestate.h"

#include <cstdio>

#include "core/apu.h"
#include "core/cartridge.h"
#include "core/joypad.h"
#include "core/ppu.h"
#include "core/timer.h"

Bus::Bus(Cartridge& cart, Ppu& ppu, Apu& apu, Timer& timer, Joypad& joypad)
    : cart(cart), ppu(ppu), apu(apu), timer(timer), joypad(joypad) {
}

void Bus::tick(u32 tcycles) {
    ppu.tick(tcycles, intFlags);
    timer.tick(tcycles, intFlags);
    apu.tick(tcycles);
    stepCycles += tcycles;
}

u8 Bus::read8(u16 addr) {
    if(addr >= 0xFE00 && addr <= 0xFEFF) {
        ppu.oamBugRead();
    }
    tick(4);
    return readRaw(addr);
}

void Bus::write8(u16 addr, u8 value) {
    if(addr >= 0xFE00 && addr <= 0xFEFF) {
        ppu.oamBugWrite();
    }
    tick(4);
    writeRaw(addr, value);
}

void Bus::oamTrigger(u16 value) {
    if(value >= 0xFE00 && value <= 0xFEFF) {
        ppu.oamBugWrite();
    }
}

u8 Bus::readRaw(u16 addr) {
    if(addr < 0x8000) {
        return cart.readRom(addr);
    }
    if(addr < 0xA000) {
        return ppu.readVram(addr);
    }
    if(addr < 0xC000) {
        return cart.readRam(addr);
    }
    if(addr < 0xE000) {
        return wram[addr - 0xC000];
    }
    if(addr < 0xFE00) {
        return wram[addr - 0xE000];
    }
    if(addr < 0xFEA0) {
        return ppu.readOam(addr);
    }
    if(addr < 0xFF00) {
        return 0xFF;
    }
    if(addr < 0xFF80) {
        return readIo(addr);
    }
    if(addr < 0xFFFF) {
        return hram[addr - 0xFF80];
    }
    return intEnable;
}

void Bus::writeRaw(u16 addr, u8 value) {
    if(addr < 0x8000) {
        cart.writeRom(addr, value);
        return;
    }
    if(addr < 0xA000) {
        ppu.writeVram(addr, value);
        return;
    }
    if(addr < 0xC000) {
        cart.writeRam(addr, value);
        return;
    }
    if(addr < 0xE000) {
        wram[addr - 0xC000] = value;
        return;
    }
    if(addr < 0xFE00) {
        wram[addr - 0xE000] = value;
        return;
    }
    if(addr < 0xFEA0) {
        ppu.writeOam(addr, value);
        return;
    }
    if(addr < 0xFF00) {
        return;
    }
    if(addr < 0xFF80) {
        writeIo(addr, value);
        return;
    }
    if(addr < 0xFFFF) {
        hram[addr - 0xFF80] = value;
        return;
    }
    intEnable = value;
}

u16 Bus::read16(u16 addr) {
    return static_cast<u16>(read8(addr) | (read8(addr + 1) << 8));
}

void Bus::write16(u16 addr, u16 value) {
    write8(addr, static_cast<u8>(value));
    write8(addr + 1, static_cast<u8>(value >> 8));
}

u8 Bus::readIo(u16 addr) {
    if(addr == 0xFF00) {
        return joypad.read();
    }
    if(addr == 0xFF01) {
        return serialData;
    }
    if(addr == 0xFF02) {
        return 0x7E;
    }
    if(addr >= 0xFF04 && addr <= 0xFF07) {
        return timer.read(addr);
    }
    if(addr == 0xFF0F) {
        return intFlags | 0xE0;
    }
    if(addr >= 0xFF10 && addr < 0xFF40) {
        return apu.read(addr);
    }
    if(addr >= 0xFF40 && addr <= 0xFF4B) {
        return ppu.readReg(addr);
    }
    return 0xFF;
}

void Bus::writeIo(u16 addr, u8 value) {
    if(addr == 0xFF00) {
        joypad.write(value);
        return;
    }
    if(addr == 0xFF01) {
        serialData = value;
        return;
    }
    if(addr == 0xFF02) {
        if(value & 0x80) {
            serialLog.push_back(static_cast<char>(serialData));
            std::putchar(serialData);
            std::fflush(stdout);
        }
        return;
    }
    if(addr >= 0xFF04 && addr <= 0xFF07) {
        timer.write(addr, value);
        return;
    }
    if(addr == 0xFF0F) {
        intFlags = value | 0xE0;
        return;
    }
    if(addr >= 0xFF10 && addr < 0xFF40) {
        apu.write(addr, value);
        return;
    }
    if(addr == 0xFF46) {
        oamDma(value);
        return;
    }
    if(addr >= 0xFF40 && addr <= 0xFF4B) {
        ppu.writeReg(addr, value);
        return;
    }
}

void Bus::oamDma(u8 source) {
    u16 base = static_cast<u16>(source) << 8;
    for(u16 i = 0; i < 0xA0; ++i) {
        ppu.writeOam(0xFE00 + i, readRaw(base + i));
    }
}

void Bus::serialize(StateOut& s) const {
    s.put(wram);
    s.put(hram);
    s.put(serialData);
    s.put(intFlags);
    s.put(intEnable);
}

void Bus::deserialize(StateIn& s) {
    s.get(wram);
    s.get(hram);
    s.get(serialData);
    s.get(intFlags);
    s.get(intEnable);
}
