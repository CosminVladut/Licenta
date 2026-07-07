#include "core/gameboy.h"

#include "debug/disasm.h"
#include "core/savestate.h"

GameBoy::GameBoy(std::vector<u8> rom, std::string savePath)
    : cart(std::move(rom), std::move(savePath)),
      bus(cart, ppu, apu, timer, joypad), cpu(bus) {
}

void GameBoy::saveRam() const {
    cart.saveRam();
}

u32 GameBoy::stepInstruction() {
    u32 cycles = cpu.step();
    totalCycles += cycles;
    return cycles;
}

void GameBoy::runFrame() {
    u32 guard = 0;
    while(guard < kCyclesPerFrame + 256) {
        guard += stepInstruction();
        if(ppu.frameReady()) {
            break;
        }
    }
}

const u32* GameBoy::framebuffer() const {
    return ppu.framebuffer();
}

std::vector<i16>& GameBoy::audioSamples() {
    return apu.samples();
}

void GameBoy::setButton(Button button, bool pressed) {
    joypad.setButton(button, pressed, bus.intFlags);
}

GbState GameBoy::snapshot() {
    GbState s;
    s.a = cpu.a;
    s.f = cpu.f;
    s.b = cpu.b;
    s.c = cpu.c;
    s.d = cpu.d;
    s.e = cpu.e;
    s.h = cpu.h;
    s.l = cpu.l;
    s.sp = cpu.sp;
    s.pc = cpu.pc;
    s.ime = cpu.ime;
    s.halted = cpu.halted;
    s.intFlags = bus.intFlags;
    s.intEnable = bus.intEnable;
    s.lcdc = bus.readRaw(kRegLcdc);
    s.stat = bus.readRaw(kRegStat);
    s.ly = bus.readRaw(kRegLy);
    s.scy = bus.readRaw(kRegScy);
    s.scx = bus.readRaw(kRegScx);
    s.cycles = totalCycles;
    return s;
}

u8 GameBoy::peek(u16 addr) {
    return bus.readRaw(addr);
}

void GameBoy::writeByte(u16 addr, u8 value) {
    bus.writeRaw(addr, value);
}

u16 GameBoy::disasmAt(u16 addr, char* out, u32 outSize) {
    return disassemble(bus, addr, out, outSize);
}

const char* GameBoy::title() const {
    return cart.title().c_str();
}

const std::string& GameBoy::serialText() const {
    return bus.serialText();
}

void GameBoy::saveState(StateOut& s) const {
    s.put(totalCycles);
    cpu.serialize(s);
    bus.serialize(s);
    ppu.serialize(s);
    apu.serialize(s);
    timer.serialize(s);
    joypad.serialize(s);
    cart.serialize(s);
}

bool GameBoy::loadState(const u8* data, size_t size) {
    StateIn s{data, size};
    s.get(totalCycles);
    cpu.deserialize(s);
    bus.deserialize(s);
    ppu.deserialize(s);
    apu.deserialize(s);
    timer.deserialize(s);
    joypad.deserialize(s);
    cart.deserialize(s);
    return s.ok;
}

u32 GameBoy::romHash() const {
    return cart.romHash();
}
