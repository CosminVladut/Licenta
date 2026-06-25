#include "debug/disasm.h"

#include <cstdio>
#include <cstring>

#include "core/bus.h"

namespace {

const char* kR8[8] = {"B", "C", "D", "E", "H", "L", "(HL)", "A"};
const char* kAlu[8] = {"ADD A,", "ADC A,", "SUB ", "SBC A,", "AND ", "XOR ", "OR ", "CP "};
const char* kRot[8] = {"RLC", "RRC", "RL", "RR", "SLA", "SRA", "SWAP", "SRL"};

const char* kLow[0x40] = {
    "NOP", "LD BC,#", "LD (BC),A", "INC BC",
    "INC B", "DEC B", "LD B,@", "RLCA",
    "LD (#),SP", "ADD HL,BC", "LD A,(BC)", "DEC BC",
    "INC C", "DEC C", "LD C,@", "RRCA",
    "STOP", "LD DE,#", "LD (DE),A", "INC DE",
    "INC D", "DEC D", "LD D,@", "RLA",
    "JR %", "ADD HL,DE", "LD A,(DE)", "DEC DE",
    "INC E", "DEC E", "LD E,@", "RRA",
    "JR NZ,%", "LD HL,#", "LD (HL+),A", "INC HL",
    "INC H", "DEC H", "LD H,@", "DAA",
    "JR Z,%", "ADD HL,HL", "LD A,(HL+)", "DEC HL",
    "INC L", "DEC L", "LD L,@", "CPL",
    "JR NC,%", "LD SP,#", "LD (HL-),A", "INC SP",
    "INC (HL)", "DEC (HL)", "LD (HL),@", "SCF",
    "JR C,%", "ADD HL,SP", "LD A,(HL-)", "DEC SP",
    "INC A", "DEC A", "LD A,@", "CCF"
};

const char* kHigh[0x40] = {
    "RET NZ", "POP BC", "JP NZ,#", "JP #",
    "CALL NZ,#", "PUSH BC", "ADD A,@", "RST 00",
    "RET Z", "RET", "JP Z,#", "PREFIX",
    "CALL Z,#", "CALL #", "ADC A,@", "RST 08",
    "RET NC", "POP DE", "JP NC,#", "???",
    "CALL NC,#", "PUSH DE", "SUB @", "RST 10",
    "RET C", "RETI", "JP C,#", "???",
    "CALL C,#", "???", "SBC A,@", "RST 18",
    "LDH (@),A", "POP HL", "LD (C),A", "???",
    "???", "PUSH HL", "AND @", "RST 20",
    "ADD SP,@", "JP HL", "LD (#),A", "???",
    "???", "???", "XOR @", "RST 28",
    "LDH A,(@)", "POP AF", "LD A,(C)", "DI",
    "???", "PUSH AF", "OR @", "RST 30",
    "LD HL,SP+@", "LD SP,HL", "LD A,(#)", "EI",
    "???", "???", "CP @", "RST 38"
};

}

u16 disassemble(Bus& bus, u16 addr, char* out, u32 outSize) {
    u8 op = bus.readRaw(addr);
    u16 next = static_cast<u16>(addr + 1);
    char text[32];
    if(op == 0x76) {
        std::snprintf(text, sizeof(text), "HALT");
    } else if(op >= 0x40 && op < 0x80) {
        std::snprintf(text, sizeof(text), "LD %s,%s", kR8[(op >> 3) & 7], kR8[op & 7]);
    } else if(op >= 0x80 && op < 0xC0) {
        std::snprintf(text, sizeof(text), "%s%s", kAlu[(op >> 3) & 7], kR8[op & 7]);
    } else if(op == 0xCB) {
        u8 cb = bus.readRaw(next);
        ++next;
        u8 sel = (cb >> 3) & 7;
        const char* reg = kR8[cb & 7];
        switch(cb >> 6) {
            case 0: {
                std::snprintf(text, sizeof(text), "%s %s", kRot[sel], reg);
                break;
            }
            case 1: {
                std::snprintf(text, sizeof(text), "BIT %d,%s", sel, reg);
                break;
            }
            case 2: {
                std::snprintf(text, sizeof(text), "RES %d,%s", sel, reg);
                break;
            }
            default: {
                std::snprintf(text, sizeof(text), "SET %d,%s", sel, reg);
                break;
            }
        }
    } else {
        const char* tmpl = (op < 0x40) ? kLow[op] : kHigh[op - 0xC0];
        char* p = text;
        char* end = text + sizeof(text) - 6;
        for(const char* t = tmpl; *t && p < end; ++t) {
            if(*t == '@') {
                p += std::snprintf(p, 6, "$%02X", bus.readRaw(next));
                ++next;
            } else if(*t == '#') {
                u16 lo = bus.readRaw(next);
                u16 hi = bus.readRaw(static_cast<u16>(next + 1));
                p += std::snprintf(p, 6, "$%04X", static_cast<u16>(lo | (hi << 8)));
                next += 2;
            } else if(*t == '%') {
                i8 offset = static_cast<i8>(bus.readRaw(next));
                ++next;
                p += std::snprintf(p, 6, "$%04X", static_cast<u16>(next + offset));
            } else {
                *p = *t;
                ++p;
            }
        }
        *p = 0;
    }
    char bytes[12];
    char* bp = bytes;
    for(u16 i = addr; i != next; ++i) {
        bp += std::snprintf(bp, 4, "%02X ", bus.readRaw(i));
    }
    std::snprintf(out, outSize, "%04X:  %-9s %s", addr, bytes, text);
    return next;
}
