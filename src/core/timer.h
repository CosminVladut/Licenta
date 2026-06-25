#pragma once

#include "common.h"

struct StateOut;
struct StateIn;

class Timer {
public:
    void tick(u32 tcycles, u8& intFlags);

    u8 read(u16 addr) const;
    void write(u16 addr, u8 value);
    void serialize(StateOut& s) const;
    void deserialize(StateIn& s);

private:
    u16 divCounter = 0xAB00;
    u8 tima = 0;
    u8 tma = 0;
    u8 tac = 0xF8;

    bool selectedBit() const;
};
