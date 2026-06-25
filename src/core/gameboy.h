#pragma once

#include <string>
#include <vector>

#include "common.h"
#include "core/apu.h"
#include "core/bus.h"
#include "core/cartridge.h"
#include "core/cpu.h"
#include "core/joypad.h"
#include "core/ppu.h"
#include "core/timer.h"

struct StateOut;
struct StateIn;

struct GbState {
    u8 a, f, b, c, d, e, h, l;
    u16 sp, pc;
    bool ime, halted;
    u8 intFlags, intEnable;
    u8 lcdc, stat, ly, scy, scx;
    u64 cycles;
};

class GameBoy {
public:
    GameBoy(std::vector<u8> rom, std::string savePath);

    void runFrame();
    u32 stepInstruction();
    void saveRam() const;

    const u32* framebuffer() const;
    std::vector<i16>& audioSamples();
    void setButton(Button button, bool pressed);

    GbState snapshot();
    u8 peek(u16 addr);
    void writeByte(u16 addr, u8 value);
    u16 disasmAt(u16 addr, char* out, u32 outSize);
    const char* title() const;
    const std::string& serialText() const;

    void saveState(StateOut& s) const;
    bool loadState(const u8* data, size_t size);
    u32 romHash() const;

private:
    Cartridge cart;
    Ppu ppu;
    Apu apu;
    Timer timer;
    Joypad joypad;
    Bus bus;
    Cpu cpu;
    u64 totalCycles = 0;
};
