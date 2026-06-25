#include "core/timer.h"

#include "core/savestate.h"

bool Timer::selectedBit() const {
    static constexpr u8 bitForMode[4] = {9, 3, 5, 7};
    return (divCounter >> bitForMode[tac & 0x03]) & 1;
}

void Timer::tick(u32 tcycles, u8& intFlags) {
    for(u32 i = 0; i < tcycles; ++i) {
        bool before = selectedBit();
        ++divCounter;
        bool after = selectedBit();
        if((tac & 0x04) && before && !after) {
            ++tima;
            if(tima == 0) {
                tima = tma;
                intFlags |= kIntTimer;
            }
        }
    }
}

u8 Timer::read(u16 addr) const {
    switch(addr) {
        case 0xFF04: {
            return static_cast<u8>(divCounter >> 8);
        }
        case 0xFF05: {
            return tima;
        }
        case 0xFF06: {
            return tma;
        }
        case 0xFF07: {
            return tac | 0xF8;
        }
        default: {
            return 0xFF;
        }
    }
}

void Timer::write(u16 addr, u8 value) {
    switch(addr) {
        case 0xFF04: {
            divCounter = 0;
            break;
        }
        case 0xFF05: {
            tima = value;
            break;
        }
        case 0xFF06: {
            tma = value;
            break;
        }
        case 0xFF07: {
            tac = value | 0xF8;
            break;
        }
        default: {
            break;
        }
    }
}

void Timer::serialize(StateOut& s) const {
    s.put(divCounter);
    s.put(tima);
    s.put(tma);
    s.put(tac);
}

void Timer::deserialize(StateIn& s) {
    s.get(divCounter);
    s.get(tima);
    s.get(tma);
    s.get(tac);
}
