#include "core/timer.h"

#include "core/savestate.h"

namespace {

constexpr u8 kTacEnable = 0x04;

}

bool Timer::selectedBit() const {
    static constexpr u8 bitForMode[4] = {9, 3, 5, 7};
    return (divCounter >> bitForMode[tac & 0x03]) & 1;
}

bool Timer::inputLine() const {
    return (tac & kTacEnable) && selectedBit();
}

void Timer::incrementTima() {
    ++tima;
    if(tima == 0) {
        reloading = 4;
    }
}

void Timer::tick(u32 tcycles, u8& intFlags) {
    for(u32 i = 0; i < tcycles; ++i) {
        // [particularitate hardware DMG] după overflow, TIMA rămâne 0 timp de 4 T-cicluri
        // înainte de reîncărcarea din TMA și de cererea întreruperii
        if(reloading) {
            --reloading;
            if(reloading == 0) {
                tima = tma;
                intFlags |= kIntTimer;
            }
        }
        bool before = inputLine();
        ++divCounter;
        if(before && !inputLine()) {
            incrementTima();
        }
    }
}

u8 Timer::read(u16 addr) const {
    switch(addr) {
        case kRegDiv: {
            return static_cast<u8>(divCounter >> 8);
        }
        case kRegTima: {
            return tima;
        }
        case kRegTma: {
            return tma;
        }
        case kRegTac: {
            return tac | 0xF8;
        }
        default: {
            return 0xFF;
        }
    }
}

void Timer::write(u16 addr, u8 value) {
    switch(addr) {
        case kRegDiv: {
            // [particularitate hardware DMG] resetarea DIV cu bitul selectat pe 1 produce
            // un front descrescător la intrarea lui TIMA, deci un increment fantomă
            bool before = inputLine();
            divCounter = 0;
            if(before && !inputLine()) {
                incrementTima();
            }
            break;
        }
        case kRegTima: {
            // [particularitate hardware DMG] scrierea în TIMA în fereastra de reîncărcare
            // anulează reîncărcarea din TMA și întreruperea
            tima = value;
            reloading = 0;
            break;
        }
        case kRegTma: {
            tma = value;
            break;
        }
        case kRegTac: {
            // [particularitate hardware DMG] dezactivarea timer-ului sau schimbarea frecvenței
            // cu bitul selectat pe 1 produce același increment fantomă
            bool before = inputLine();
            tac = value | 0xF8;
            if(before && !inputLine()) {
                incrementTima();
            }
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
