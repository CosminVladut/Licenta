#pragma once

#include <array>
#include <vector>

#include "common.h"

struct StateOut;
struct StateIn;

class Apu {
public:
    void tick(u32 tcycles);
    u8 read(u16 addr) const;
    void write(u16 addr, u8 value);
    void serialize(StateOut& s) const;
    void deserialize(StateIn& s);

    std::vector<i16>& samples();
    void clockFrameSequencer();

private:
    struct Square {
        bool enabled = false;
        bool dacOn = false;
        u8 duty = 0;
        u8 dutyPos = 0;
        i32 timer = 0;
        u16 freq = 0;
        u16 lengthCounter = 0;
        bool lengthEnable = false;
        u8 volume = 0;
        u8 envVolume = 0;
        bool envUp = false;
        u8 envPeriod = 0;
        u8 envTimer = 0;
    };

    struct Wave {
        bool enabled = false;
        bool dacOn = false;
        i32 timer = 0;
        u16 freq = 0;
        u8 pos = 0;
        u8 volCode = 0;
        u16 lengthCounter = 0;
        bool lengthEnable = false;
        bool justRead = false;
    };

    struct Noise {
        bool enabled = false;
        bool dacOn = false;
        i32 timer = 0;
        u8 shift = 0;
        bool width7 = false;
        u8 divCode = 0;
        u16 lfsr = 0x7FFF;
        u16 lengthCounter = 0;
        bool lengthEnable = false;
        u8 volume = 0;
        u8 envVolume = 0;
        bool envUp = false;
        u8 envPeriod = 0;
        u8 envTimer = 0;
    };

    Square ch1;
    Square ch2;
    Wave ch3;
    Noise ch4;

    u8 sweepPeriod = 0;
    bool sweepNegate = false;
    u8 sweepShift = 0;
    u8 sweepTimer = 0;
    bool sweepEnabled = false;
    bool sweepNegateUsed = false;
    u16 shadowFreq = 0;

    bool powerOn = true;
    u8 nr50 = 0x77;
    u8 nr51 = 0xF3;
    std::array<u8, 0x16> regs{};
    std::array<u8, 0x10> waveRam{};

    u32 frameTimer = 0;
    u8 frameStep = 0;
    double sampleCounter = 0.0;
    std::vector<i16> sampleBuf;

    void applyWrite(u16 addr, u8 value);
    void triggerSquare(Square& ch, bool withSweep);
    void triggerWave();
    void triggerNoise();
    u16 sweepCalc();
    void lengthQuirk(bool& lengthEnable, u16& lengthCounter, bool& enabled, u8 value, u16 maxLen);
    void stepFrameSequencer();
    void clockLength();
    void clockEnvelope(u8& volume, bool envUp, u8 envPeriod, u8& envTimer);
    void mixSample();
    void powerOff();
};
