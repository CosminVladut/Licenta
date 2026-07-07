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
    divApuPrev = timer.divApuBit();
}

void Bus::tick(u32 tcycles) {
    ppu.tick(tcycles, intFlags);
    timer.tick(tcycles, intFlags);
    // [particularitate hardware DMG] secvențiatorul de cadre al APU este derivat din
    // contorul DIV (front descrescător al bitului 12), nu dintr-un ceas propriu
    bool divApuBit = timer.divApuBit();
    if(divApuPrev && !divApuBit) {
        apu.clockFrameSequencer();
    }
    divApuPrev = divApuBit;
    apu.tick(tcycles);
    if(serialCounter > 0) {
        serialCounter -= static_cast<i32>(tcycles);
        if(serialCounter <= 0) {
            serialData = 0xFF;
            serialCtrl &= 0x01;
            intFlags |= kIntSerial;
        }
    }
    stepCycles += tcycles;
}

u8 Bus::read8(u16 addr) {
    if(addr >= kOamStart && addr <= kUnusableEnd) {
        ppu.oamBugRead();
    }
    tick(4);
    return readRaw(addr);
}

void Bus::write8(u16 addr, u8 value) {
    if(addr >= kOamStart && addr <= kUnusableEnd) {
        ppu.oamBugWrite();
    }
    tick(4);
    writeRaw(addr, value);
}

void Bus::oamTrigger(u16 value) {
    if(value >= kOamStart && value <= kUnusableEnd) {
        ppu.oamBugWrite();
    }
}

u8 Bus::readRaw(u16 addr) {
    if(addr < kVramStart) {
        return cart.readRom(addr);
    }
    if(addr < kCartRamStart) {
        return ppu.readVram(addr);
    }
    if(addr < kWramStart) {
        return cart.readRam(addr);
    }
    if(addr < kEchoStart) {
        return wram[addr - kWramStart];
    }
    if(addr < kOamStart) {
        return wram[addr - kEchoStart];
    }
    if(addr <= kOamEnd) {
        return ppu.readOam(addr);
    }
    if(addr < kIoStart) {
        return 0xFF;
    }
    if(addr < kHramStart) {
        return readIo(addr);
    }
    if(addr < kRegIe) {
        return hram[addr - kHramStart];
    }
    return intEnable;
}

void Bus::writeRaw(u16 addr, u8 value) {
    if(addr < kVramStart) {
        cart.writeRom(addr, value);
        return;
    }
    if(addr < kCartRamStart) {
        ppu.writeVram(addr, value);
        return;
    }
    if(addr < kWramStart) {
        cart.writeRam(addr, value);
        return;
    }
    if(addr < kEchoStart) {
        wram[addr - kWramStart] = value;
        return;
    }
    if(addr < kOamStart) {
        wram[addr - kEchoStart] = value;
        return;
    }
    if(addr <= kOamEnd) {
        ppu.writeOam(addr, value);
        return;
    }
    if(addr < kIoStart) {
        return;
    }
    if(addr < kHramStart) {
        writeIo(addr, value);
        return;
    }
    if(addr < kRegIe) {
        hram[addr - kHramStart] = value;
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
    if(addr == kRegJoyp) {
        return joypad.read();
    }
    if(addr == kRegSb) {
        return serialData;
    }
    if(addr == kRegSc) {
        return serialCtrl | 0x7E;
    }
    if(addr >= kRegDiv && addr <= kRegTac) {
        return timer.read(addr);
    }
    if(addr == kRegIf) {
        return intFlags | 0xE0;
    }
    if(addr >= kRegNr10 && addr < kRegLcdc) {
        return apu.read(addr);
    }
    if(addr >= kRegLcdc && addr <= kRegWx) {
        return ppu.readReg(addr);
    }
    return 0xFF;
}

void Bus::writeIo(u16 addr, u8 value) {
    if(addr == kRegJoyp) {
        joypad.write(value);
        return;
    }
    if(addr == kRegSb) {
        serialData = value;
        return;
    }
    if(addr == kRegSc) {
        serialCtrl = value & 0x81;
        if(value & 0x80) {
            serialLog.push_back(static_cast<char>(serialData));
            std::putchar(serialData);
            std::fflush(stdout);
            if(value & 0x01) {
                serialCounter = 4096;
            }
        }
        return;
    }
    if(addr >= kRegDiv && addr <= kRegTac) {
        timer.write(addr, value);
        return;
    }
    if(addr == kRegIf) {
        intFlags = value | 0xE0;
        return;
    }
    if(addr >= kRegNr10 && addr < kRegLcdc) {
        apu.write(addr, value);
        return;
    }
    if(addr == kRegDma) {
        oamDma(value);
        return;
    }
    if(addr >= kRegLcdc && addr <= kRegWx) {
        ppu.writeReg(addr, value, intFlags);
        return;
    }
}

void Bus::oamDma(u8 source) {
    u16 base = static_cast<u16>(source) << 8;
    for(u16 i = 0; i < 0xA0; ++i) {
        ppu.writeOam(kOamStart + i, readRaw(base + i));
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
