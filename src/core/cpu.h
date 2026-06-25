#pragma once

#include "common.h"

class Bus;
struct StateOut;
struct StateIn;

class Cpu {
public:
    explicit Cpu(Bus& bus);

    u32 step();
    void serialize(StateOut& s) const;
    void deserialize(StateIn& s);

    u8 a = 0x01;
    u8 f = 0xB0;
    u8 b = 0x00;
    u8 c = 0x13;
    u8 d = 0x00;
    u8 e = 0xD8;
    u8 h = 0x01;
    u8 l = 0x4D;
    u16 sp = 0xFFFE;
    u16 pc = 0x0100;

    bool ime = false;
    bool halted = false;

private:
    static constexpr u8 kFlagZ = 0x80;
    static constexpr u8 kFlagN = 0x40;
    static constexpr u8 kFlagH = 0x20;
    static constexpr u8 kFlagC = 0x10;

    Bus& bus;
    u8 imeDelay = 0;
    bool haltBug = false;

    u16 bc() const;
    u16 de() const;
    u16 hl() const;
    void setBc(u16 value);
    void setDe(u16 value);
    void setHl(u16 value);

    u8 fetch8();
    u16 fetch16();
    void push16(u16 value);
    u16 pop16();

    u8 readR8(u8 index);
    void writeR8(u8 index, u8 value);

    void aluA(u8 index, u8 value);
    void addA(u8 value, bool withCarry);
    void subA(u8 value, bool withCarry);
    u8 inc8(u8 value);
    u8 dec8(u8 value);
    void addHl(u16 value);
    u16 spPlusE8();
    u8 rotShift(u8 index, u8 value);
    void daa();

    u32 jrCc(bool condition);
    u32 jpCc(bool condition);
    u32 callCc(bool condition);
    u32 retCc(bool condition);

    u32 dispatch();
    u32 serviceInterrupt(u8 pending);
    u32 execute(u8 opcode);
    u32 executeCb();
};
