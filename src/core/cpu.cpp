#include "core/cpu.h"

#include <cstdio>
#include <stdexcept>

#include "core/bus.h"
#include "core/savestate.h"

namespace {

constexpr u16 kIntVectors[5] = {kVecVBlank, kVecStat, kVecTimer, kVecSerial, kVecJoypad};

}

Cpu::Cpu(Bus& bus) : bus(bus) {
}

u16 Cpu::bc() const {
    return static_cast<u16>((b << 8) | c);
}

u16 Cpu::de() const {
    return static_cast<u16>((d << 8) | e);
}

u16 Cpu::hl() const {
    return static_cast<u16>((h << 8) | l);
}

void Cpu::setBc(u16 value) {
    b = static_cast<u8>(value >> 8);
    c = static_cast<u8>(value);
}

void Cpu::setDe(u16 value) {
    d = static_cast<u8>(value >> 8);
    e = static_cast<u8>(value);
}

void Cpu::setHl(u16 value) {
    h = static_cast<u8>(value >> 8);
    l = static_cast<u8>(value);
}

u8 Cpu::fetch8() {
    u8 value = bus.read8(pc);
    if(haltBug) {  // [eroare hardware DMG] bug-ul HALT: octetul este recitit, PC nu este incrementat
        haltBug = false;
    } else {
        ++pc;
    }
    return value;
}

u16 Cpu::fetch16() {
    u16 value = bus.read16(pc);
    pc += 2;
    return value;
}

void Cpu::push16(u16 value) {
    bus.oamTrigger(sp);
    bus.tick(4);
    sp -= 2;
    bus.write16(sp, value);
}

u16 Cpu::pop16() {
    u16 value = bus.read16(sp);
    sp += 2;
    return value;
}

u8 Cpu::readR8(u8 index) {
    switch(index) {
        case 0: {
            return b;
        }
        case 1: {
            return c;
        }
        case 2: {
            return d;
        }
        case 3: {
            return e;
        }
        case 4: {
            return h;
        }
        case 5: {
            return l;
        }
        case 6: {
            return bus.read8(hl());
        }
        default: {
            return a;
        }
    }
}

void Cpu::writeR8(u8 index, u8 value) {
    switch(index) {
        case 0: {
            b = value;
            break;
        }
        case 1: {
            c = value;
            break;
        }
        case 2: {
            d = value;
            break;
        }
        case 3: {
            e = value;
            break;
        }
        case 4: {
            h = value;
            break;
        }
        case 5: {
            l = value;
            break;
        }
        case 6: {
            bus.write8(hl(), value);
            break;
        }
        default: {
            a = value;
            break;
        }
    }
}

void Cpu::addA(u8 value, bool withCarry) {
    u8 carry = (withCarry && (f & kFlagC)) ? 1 : 0;
    u32 result = a + value + carry;
    f = ((result & 0xFF) == 0 ? kFlagZ : 0)
      | (((a & 0x0F) + (value & 0x0F) + carry) > 0x0F ? kFlagH : 0)
      | (result > 0xFF ? kFlagC : 0);
    a = static_cast<u8>(result);
}

void Cpu::subA(u8 value, bool withCarry) {
    u8 carry = (withCarry && (f & kFlagC)) ? 1 : 0;
    i32 result = a - value - carry;
    f = kFlagN
      | ((result & 0xFF) == 0 ? kFlagZ : 0)
      | (((a & 0x0F) - (value & 0x0F) - carry) < 0 ? kFlagH : 0)
      | (result < 0 ? kFlagC : 0);
    a = static_cast<u8>(result);
}

void Cpu::aluA(u8 index, u8 value) {
    switch(index) {
        case 0: {
            addA(value, false);
            break;
        }
        case 1: {
            addA(value, true);
            break;
        }
        case 2: {
            subA(value, false);
            break;
        }
        case 3: {
            subA(value, true);
            break;
        }
        case 4: {
            a &= value;
            f = (a == 0 ? kFlagZ : 0) | kFlagH;
            break;
        }
        case 5: {
            a ^= value;
            f = (a == 0 ? kFlagZ : 0);
            break;
        }
        case 6: {
            a |= value;
            f = (a == 0 ? kFlagZ : 0);
            break;
        }
        default: {
            u8 saved = a;
            subA(value, false);
            a = saved;
            break;
        }
    }
}

u8 Cpu::inc8(u8 value) {
    u8 result = static_cast<u8>(value + 1);
    f = (f & kFlagC)
      | (result == 0 ? kFlagZ : 0)
      | ((result & 0x0F) == 0 ? kFlagH : 0);
    return result;
}

u8 Cpu::dec8(u8 value) {
    u8 result = static_cast<u8>(value - 1);
    f = (f & kFlagC) | kFlagN
      | (result == 0 ? kFlagZ : 0)
      | ((result & 0x0F) == 0x0F ? kFlagH : 0);
    return result;
}

void Cpu::addHl(u16 value) {
    u32 result = hl() + value;
    f = (f & kFlagZ)
      | (((hl() & 0x0FFF) + (value & 0x0FFF)) > 0x0FFF ? kFlagH : 0)
      | (result > 0xFFFF ? kFlagC : 0);
    setHl(static_cast<u16>(result));
}

u16 Cpu::spPlusE8() {
    u8 value = fetch8();
    f = (((sp & 0x0F) + (value & 0x0F)) > 0x0F ? kFlagH : 0)
      | (((sp & 0xFF) + value) > 0xFF ? kFlagC : 0);
    return static_cast<u16>(sp + static_cast<i8>(value));
}

u8 Cpu::rotShift(u8 index, u8 value) {
    u8 carryIn = (f & kFlagC) ? 1 : 0;
    u8 carryOut;
    u8 result;
    switch(index) {
        case 0: {
            carryOut = value >> 7;
            result = static_cast<u8>((value << 1) | carryOut);
            break;
        }
        case 1: {
            carryOut = value & 1;
            result = static_cast<u8>((value >> 1) | (carryOut << 7));
            break;
        }
        case 2: {
            carryOut = value >> 7;
            result = static_cast<u8>((value << 1) | carryIn);
            break;
        }
        case 3: {
            carryOut = value & 1;
            result = static_cast<u8>((value >> 1) | (carryIn << 7));
            break;
        }
        case 4: {
            carryOut = value >> 7;
            result = static_cast<u8>(value << 1);
            break;
        }
        case 5: {
            carryOut = value & 1;
            result = static_cast<u8>((value >> 1) | (value & 0x80));
            break;
        }
        case 6: {
            carryOut = 0;
            result = static_cast<u8>((value >> 4) | (value << 4));
            break;
        }
        default: {
            carryOut = value & 1;
            result = value >> 1;
            break;
        }
    }
    f = (result == 0 ? kFlagZ : 0) | (carryOut ? kFlagC : 0);
    return result;
}

void Cpu::daa() {
    u8 adjust = 0;
    bool carry = f & kFlagC;
    if(f & kFlagN) {
        if(f & kFlagH) {
            adjust |= 0x06;
        }
        if(carry) {
            adjust |= 0x60;
        }
        a -= adjust;
    } else {
        if((f & kFlagH) || (a & 0x0F) > 0x09) {
            adjust |= 0x06;
        }
        if(carry || a > 0x99) {
            adjust |= 0x60;
            carry = true;
        }
        a += adjust;
    }
    f = (f & kFlagN) | (a == 0 ? kFlagZ : 0) | (carry ? kFlagC : 0);
}

u32 Cpu::jrCc(bool condition) {
    i8 offset = static_cast<i8>(fetch8());
    if(condition) {
        pc = static_cast<u16>(pc + offset);
        return 12;
    }
    return 8;
}

u32 Cpu::jpCc(bool condition) {
    u16 addr = fetch16();
    if(condition) {
        pc = addr;
        return 16;
    }
    return 12;
}

u32 Cpu::callCc(bool condition) {
    u16 addr = fetch16();
    if(condition) {
        push16(pc);
        pc = addr;
        return 24;
    }
    return 12;
}

u32 Cpu::retCc(bool condition) {
    if(condition) {
        pc = pop16();
        return 20;
    }
    return 8;
}

u32 Cpu::step() {
    bus.stepCycles = 0;
    u32 total = dispatch();
    if(total > bus.stepCycles) {
        bus.tick(total - bus.stepCycles);
    }
    return total;
}

u32 Cpu::dispatch() {
    if(imeDelay > 0) {
        --imeDelay;
        if(imeDelay == 0) {
            ime = true;
        }
    }
    u8 pending = bus.intFlags & bus.intEnable & 0x1F;
    if(pending) {
        halted = false;
        if(ime) {
            return serviceInterrupt(pending);
        }
    }
    if(halted) {
        return 4;
    }
    return execute(fetch8());
}

u32 Cpu::serviceInterrupt(u8 pending) {
    ime = false;
    imeDelay = 0;
    u8 index = 0;
    while(!(pending & (1 << index))) {
        ++index;
    }
    bus.intFlags &= ~(1 << index);
    push16(pc);
    pc = kIntVectors[index];
    return 20;
}

u32 Cpu::execute(u8 opcode) {
    if(opcode == 0x76) {
        if(!ime && (bus.intFlags & bus.intEnable & 0x1F)) {
            haltBug = true;  // [eroare hardware DMG] HALT cu IME=0 și o întrerupere în așteptare declanșează bug-ul HALT
        } else {
            halted = true;
        }
        return 4;
    }
    if(opcode >= 0x40 && opcode < 0x80) {
        u8 src = opcode & 0x07;
        u8 dst = (opcode >> 3) & 0x07;
        writeR8(dst, readR8(src));
        return (src == 6 || dst == 6) ? 8 : 4;
    }
    if(opcode >= 0x80 && opcode < 0xC0) {
        u8 src = opcode & 0x07;
        aluA((opcode >> 3) & 0x07, readR8(src));
        return (src == 6) ? 8 : 4;
    }
    if((opcode & 0xC7) == 0xC6) {
        aluA((opcode >> 3) & 0x07, fetch8());
        return 8;
    }
    if((opcode & 0xC7) == 0xC7) {
        push16(pc);
        pc = opcode & 0x38;
        return 16;
    }
    switch(opcode) {
        case 0x00: {
            return 4;
        }
        case 0x01: {
            setBc(fetch16());
            return 12;
        }
        case 0x02: {
            bus.write8(bc(), a);
            return 8;
        }
        case 0x03: {
            bus.oamTrigger(bc());
            setBc(bc() + 1);
            return 8;
        }
        case 0x04: {
            b = inc8(b);
            return 4;
        }
        case 0x05: {
            b = dec8(b);
            return 4;
        }
        case 0x06: {
            b = fetch8();
            return 8;
        }
        case 0x07: {
            a = rotShift(0, a);
            f &= ~kFlagZ;
            return 4;
        }
        case 0x08: {
            bus.write16(fetch16(), sp);
            return 20;
        }
        case 0x09: {
            addHl(bc());
            return 8;
        }
        case 0x0A: {
            a = bus.read8(bc());
            return 8;
        }
        case 0x0B: {
            bus.oamTrigger(bc());
            setBc(bc() - 1);
            return 8;
        }
        case 0x0C: {
            c = inc8(c);
            return 4;
        }
        case 0x0D: {
            c = dec8(c);
            return 4;
        }
        case 0x0E: {
            c = fetch8();
            return 8;
        }
        case 0x0F: {
            a = rotShift(1, a);
            f &= ~kFlagZ;
            return 4;
        }
        case 0x10: {
            // [particularitate hardware DMG] STOP resetează divizorul intern (DIV)
            fetch8();
            bus.writeRaw(kRegDiv, 0);
            return 4;
        }
        case 0x11: {
            setDe(fetch16());
            return 12;
        }
        case 0x12: {
            bus.write8(de(), a);
            return 8;
        }
        case 0x13: {
            bus.oamTrigger(de());
            setDe(de() + 1);
            return 8;
        }
        case 0x14: {
            d = inc8(d);
            return 4;
        }
        case 0x15: {
            d = dec8(d);
            return 4;
        }
        case 0x16: {
            d = fetch8();
            return 8;
        }
        case 0x17: {
            a = rotShift(2, a);
            f &= ~kFlagZ;
            return 4;
        }
        case 0x18: {
            return jrCc(true);
        }
        case 0x19: {
            addHl(de());
            return 8;
        }
        case 0x1A: {
            a = bus.read8(de());
            return 8;
        }
        case 0x1B: {
            bus.oamTrigger(de());
            setDe(de() - 1);
            return 8;
        }
        case 0x1C: {
            e = inc8(e);
            return 4;
        }
        case 0x1D: {
            e = dec8(e);
            return 4;
        }
        case 0x1E: {
            e = fetch8();
            return 8;
        }
        case 0x1F: {
            a = rotShift(3, a);
            f &= ~kFlagZ;
            return 4;
        }
        case 0x20: {
            return jrCc(!(f & kFlagZ));
        }
        case 0x21: {
            setHl(fetch16());
            return 12;
        }
        case 0x22: {
            bus.write8(hl(), a);
            setHl(hl() + 1);
            return 8;
        }
        case 0x23: {
            bus.oamTrigger(hl());
            setHl(hl() + 1);
            return 8;
        }
        case 0x24: {
            h = inc8(h);
            return 4;
        }
        case 0x25: {
            h = dec8(h);
            return 4;
        }
        case 0x26: {
            h = fetch8();
            return 8;
        }
        case 0x27: {
            daa();
            return 4;
        }
        case 0x28: {
            return jrCc(f & kFlagZ);
        }
        case 0x29: {
            addHl(hl());
            return 8;
        }
        case 0x2A: {
            a = bus.read8(hl());
            setHl(hl() + 1);
            return 8;
        }
        case 0x2B: {
            bus.oamTrigger(hl());
            setHl(hl() - 1);
            return 8;
        }
        case 0x2C: {
            l = inc8(l);
            return 4;
        }
        case 0x2D: {
            l = dec8(l);
            return 4;
        }
        case 0x2E: {
            l = fetch8();
            return 8;
        }
        case 0x2F: {
            a = ~a;
            f |= kFlagN | kFlagH;
            return 4;
        }
        case 0x30: {
            return jrCc(!(f & kFlagC));
        }
        case 0x31: {
            sp = fetch16();
            return 12;
        }
        case 0x32: {
            bus.write8(hl(), a);
            setHl(hl() - 1);
            return 8;
        }
        case 0x33: {
            bus.oamTrigger(sp);
            ++sp;
            return 8;
        }
        case 0x34: {
            bus.write8(hl(), inc8(bus.read8(hl())));
            return 12;
        }
        case 0x35: {
            bus.write8(hl(), dec8(bus.read8(hl())));
            return 12;
        }
        case 0x36: {
            bus.write8(hl(), fetch8());
            return 12;
        }
        case 0x37: {
            f = (f & kFlagZ) | kFlagC;
            return 4;
        }
        case 0x38: {
            return jrCc(f & kFlagC);
        }
        case 0x39: {
            addHl(sp);
            return 8;
        }
        case 0x3A: {
            a = bus.read8(hl());
            setHl(hl() - 1);
            return 8;
        }
        case 0x3B: {
            bus.oamTrigger(sp);
            --sp;
            return 8;
        }
        case 0x3C: {
            a = inc8(a);
            return 4;
        }
        case 0x3D: {
            a = dec8(a);
            return 4;
        }
        case 0x3E: {
            a = fetch8();
            return 8;
        }
        case 0x3F: {
            f = (f & kFlagZ) | ((f & kFlagC) ^ kFlagC);
            return 4;
        }
        case 0xC0: {
            return retCc(!(f & kFlagZ));
        }
        case 0xC1: {
            setBc(pop16());
            return 12;
        }
        case 0xC2: {
            return jpCc(!(f & kFlagZ));
        }
        case 0xC3: {
            pc = fetch16();
            return 16;
        }
        case 0xC4: {
            return callCc(!(f & kFlagZ));
        }
        case 0xC5: {
            push16(bc());
            return 16;
        }
        case 0xC8: {
            return retCc(f & kFlagZ);
        }
        case 0xC9: {
            pc = pop16();
            return 16;
        }
        case 0xCA: {
            return jpCc(f & kFlagZ);
        }
        case 0xCB: {
            return executeCb();
        }
        case 0xCC: {
            return callCc(f & kFlagZ);
        }
        case 0xCD: {
            u16 addr = fetch16();
            push16(pc);
            pc = addr;
            return 24;
        }
        case 0xD0: {
            return retCc(!(f & kFlagC));
        }
        case 0xD1: {
            setDe(pop16());
            return 12;
        }
        case 0xD2: {
            return jpCc(!(f & kFlagC));
        }
        case 0xD4: {
            return callCc(!(f & kFlagC));
        }
        case 0xD5: {
            push16(de());
            return 16;
        }
        case 0xD8: {
            return retCc(f & kFlagC);
        }
        case 0xD9: {
            pc = pop16();
            ime = true;
            imeDelay = 0;
            return 16;
        }
        case 0xDA: {
            return jpCc(f & kFlagC);
        }
        case 0xDC: {
            return callCc(f & kFlagC);
        }
        case 0xE0: {
            bus.write8(kIoStart + fetch8(), a);
            return 12;
        }
        case 0xE1: {
            setHl(pop16());
            return 12;
        }
        case 0xE2: {
            bus.write8(kIoStart + c, a);
            return 8;
        }
        case 0xE5: {
            push16(hl());
            return 16;
        }
        case 0xE8: {
            sp = spPlusE8();
            return 16;
        }
        case 0xE9: {
            pc = hl();
            return 4;
        }
        case 0xEA: {
            bus.write8(fetch16(), a);
            return 16;
        }
        case 0xF0: {
            a = bus.read8(kIoStart + fetch8());
            return 12;
        }
        case 0xF1: {
            u16 value = pop16();
            a = static_cast<u8>(value >> 8);
            f = value & 0xF0;
            return 12;
        }
        case 0xF2: {
            a = bus.read8(kIoStart + c);
            return 8;
        }
        case 0xF3: {
            ime = false;
            imeDelay = 0;
            return 4;
        }
        case 0xF5: {
            push16(static_cast<u16>((a << 8) | f));
            return 16;
        }
        case 0xF8: {
            setHl(spPlusE8());
            return 12;
        }
        case 0xF9: {
            sp = hl();
            return 8;
        }
        case 0xFA: {
            a = bus.read8(fetch16());
            return 16;
        }
        case 0xFB: {
            imeDelay = 2;
            return 4;
        }
        default: {
            char msg[48];
            std::snprintf(msg, sizeof(msg), "illegal opcode %02X at %04X",
                          opcode, static_cast<u16>(pc - 1));
            throw std::runtime_error(msg);
        }
    }
}

u32 Cpu::executeCb() {
    u8 opcode = fetch8();
    u8 index = opcode & 0x07;
    u8 selector = (opcode >> 3) & 0x07;
    switch(opcode >> 6) {
        case 0: {
            writeR8(index, rotShift(selector, readR8(index)));
            return (index == 6) ? 16 : 8;
        }
        case 1: {
            f = (f & kFlagC) | kFlagH
              | ((readR8(index) & (1 << selector)) ? 0 : kFlagZ);
            return (index == 6) ? 12 : 8;
        }
        case 2: {
            writeR8(index, readR8(index) & ~(1 << selector));
            return (index == 6) ? 16 : 8;
        }
        default: {
            writeR8(index, readR8(index) | (1 << selector));
            return (index == 6) ? 16 : 8;
        }
    }
}

void Cpu::serialize(StateOut& s) const {
    s.put(a);
    s.put(f);
    s.put(b);
    s.put(c);
    s.put(d);
    s.put(e);
    s.put(h);
    s.put(l);
    s.put(sp);
    s.put(pc);
    s.put(ime);
    s.put(halted);
    s.put(imeDelay);
    s.put(haltBug);
}

void Cpu::deserialize(StateIn& s) {
    s.get(a);
    s.get(f);
    s.get(b);
    s.get(c);
    s.get(d);
    s.get(e);
    s.get(h);
    s.get(l);
    s.get(sp);
    s.get(pc);
    s.get(ime);
    s.get(halted);
    s.get(imeDelay);
    s.get(haltBug);
}
