#pragma once

#include <array>
#include <string>

#include "common.h"

class Cartridge;
class Ppu;
class Apu;
class Timer;
class Joypad;
struct StateOut;
struct StateIn;

class Bus {
public:
    Bus(Cartridge& cart, Ppu& ppu, Apu& apu, Timer& timer, Joypad& joypad);

    u8 read8(u16 addr);
    void write8(u16 addr, u8 value);
    u16 read16(u16 addr);
    void write16(u16 addr, u16 value);
    u8 readRaw(u16 addr);
    void writeRaw(u16 addr, u8 value);
    void oamTrigger(u16 value);
    void tick(u32 tcycles);
    void serialize(StateOut& s) const;
    void deserialize(StateIn& s);

    const std::string& serialText() const {
        return serialLog;
    }

    u8 intFlags = 0xE1;
    u8 intEnable = 0x00;
    u32 stepCycles = 0;

private:
    u8 readIo(u16 addr);
    void writeIo(u16 addr, u8 value);
    void oamDma(u8 source);

    Cartridge& cart;
    Ppu& ppu;
    Apu& apu;
    Timer& timer;
    Joypad& joypad;

    std::array<u8, 0x2000> wram{};
    std::array<u8, 0x7F> hram{};
    u8 serialData = 0;
    u8 serialCtrl = 0;
    i32 serialCounter = 0;
    bool divApuPrev = false;
    std::string serialLog;
};
