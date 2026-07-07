#include "core/apu.h"

#include "core/savestate.h"

namespace {

constexpr double kCyclesPerSample = 4194304.0 / 44100.0;

constexpr u8 kDuty[4] = {0x01, 0x81, 0x87, 0x7E};

constexpr u16 kNoiseDivisor[8] = {8, 16, 32, 48, 64, 80, 96, 112};

constexpr u8 kReadMask[0x16] = {
    0x80, 0x3F, 0x00, 0xFF, 0xBF,
    0xFF, 0x3F, 0x00, 0xFF, 0xBF,
    0x7F, 0xFF, 0x9F, 0xFF, 0xBF,
    0xFF, 0xFF, 0x00, 0x00, 0xBF,
    0x00, 0x00
};

}

std::vector<i16>& Apu::samples() {
    return sampleBuf;
}

void Apu::clockFrameSequencer() {
    if(powerOn) {
        stepFrameSequencer();
    }
}

void Apu::tick(u32 tcycles) {
    if(powerOn) {
        if(ch1.enabled) {
            ch1.timer -= static_cast<i32>(tcycles);
            while(ch1.timer <= 0) {
                ch1.timer += (2048 - ch1.freq) * 4;
                ch1.dutyPos = (ch1.dutyPos + 1) & 7;
            }
        }
        if(ch2.enabled) {
            ch2.timer -= static_cast<i32>(tcycles);
            while(ch2.timer <= 0) {
                ch2.timer += (2048 - ch2.freq) * 4;
                ch2.dutyPos = (ch2.dutyPos + 1) & 7;
            }
        }
        if(ch3.enabled) {
            for(u32 c = 0; c < tcycles; ++c) {
                ch3.justRead = false;
                if(--ch3.timer <= 0) {
                    ch3.timer += (2048 - ch3.freq) * 2;
                    ch3.pos = (ch3.pos + 1) & 31;
                    ch3.justRead = true;  // [particularitate hardware DMG] memoria de undă e accesibilă doar în ciclul în care se citește un eșantion
                }
            }
        }
        if(ch4.enabled) {
            ch4.timer -= static_cast<i32>(tcycles);
            while(ch4.timer <= 0) {
                ch4.timer += kNoiseDivisor[ch4.divCode] << ch4.shift;
                u16 bit = (ch4.lfsr ^ (ch4.lfsr >> 1)) & 1;
                ch4.lfsr >>= 1;
                ch4.lfsr |= bit << 14;
                if(ch4.width7) {
                    ch4.lfsr = (ch4.lfsr & ~0x40) | (bit << 6);
                }
            }
        }
    }
    sampleCounter += tcycles;
    while(sampleCounter >= kCyclesPerSample) {
        sampleCounter -= kCyclesPerSample;
        mixSample();
    }
}

void Apu::stepFrameSequencer() {
    if((frameStep & 1) == 0) {
        clockLength();
    }
    if(frameStep == 2 || frameStep == 6) {
        if(sweepTimer > 0) {
            --sweepTimer;
        }
        if(sweepTimer == 0) {
            sweepTimer = sweepPeriod ? sweepPeriod : 8;
            if(sweepEnabled && sweepPeriod) {
                u16 newFreq = sweepCalc();
                if(newFreq <= 2047 && sweepShift) {
                    shadowFreq = newFreq;
                    ch1.freq = newFreq;
                    sweepCalc();
                }
            }
        }
    }
    if(frameStep == 7) {
        clockEnvelope(ch1.volume, ch1.envUp, ch1.envPeriod, ch1.envTimer);
        clockEnvelope(ch2.volume, ch2.envUp, ch2.envPeriod, ch2.envTimer);
        clockEnvelope(ch4.volume, ch4.envUp, ch4.envPeriod, ch4.envTimer);
    }
    frameStep = (frameStep + 1) & 7;
}

u16 Apu::sweepCalc() {
    u16 delta = shadowFreq >> sweepShift;
    u16 newFreq = sweepNegate ? (shadowFreq - delta) : (shadowFreq + delta);
    if(sweepNegate) {
        sweepNegateUsed = true;
    }
    if(newFreq > 2047) {
        ch1.enabled = false;
    }
    return newFreq;
}

void Apu::clockLength() {
    if(ch1.lengthEnable && ch1.lengthCounter > 0) {
        --ch1.lengthCounter;
        if(ch1.lengthCounter == 0) {
            ch1.enabled = false;
        }
    }
    if(ch2.lengthEnable && ch2.lengthCounter > 0) {
        --ch2.lengthCounter;
        if(ch2.lengthCounter == 0) {
            ch2.enabled = false;
        }
    }
    if(ch3.lengthEnable && ch3.lengthCounter > 0) {
        --ch3.lengthCounter;
        if(ch3.lengthCounter == 0) {
            ch3.enabled = false;
        }
    }
    if(ch4.lengthEnable && ch4.lengthCounter > 0) {
        --ch4.lengthCounter;
        if(ch4.lengthCounter == 0) {
            ch4.enabled = false;
        }
    }
}

void Apu::clockEnvelope(u8& volume, bool envUp, u8 envPeriod, u8& envTimer) {
    if(envPeriod == 0) {
        return;
    }
    if(envTimer > 0) {
        --envTimer;
    }
    if(envTimer == 0) {
        envTimer = envPeriod;
        if(envUp && volume < 15) {
            ++volume;
        }
        if(!envUp && volume > 0) {
            --volume;
        }
    }
}

void Apu::mixSample() {
    float out[4] = {0, 0, 0, 0};
    if(ch1.dacOn) {
        u8 level = ch1.enabled && ((kDuty[ch1.duty] >> ch1.dutyPos) & 1) ? ch1.volume : 0;
        out[0] = level / 7.5f - 1.0f;
    }
    if(ch2.dacOn) {
        u8 level = ch2.enabled && ((kDuty[ch2.duty] >> ch2.dutyPos) & 1) ? ch2.volume : 0;
        out[1] = level / 7.5f - 1.0f;
    }
    if(ch3.dacOn) {
        u8 raw = waveRam[ch3.pos >> 1];
        u8 nibble = (ch3.pos & 1) ? (raw & 0x0F) : (raw >> 4);
        u8 level = (ch3.enabled && ch3.volCode) ? (nibble >> (ch3.volCode - 1)) : 0;
        out[2] = level / 7.5f - 1.0f;
    }
    if(ch4.dacOn) {
        u8 level = (ch4.enabled && !(ch4.lfsr & 1)) ? ch4.volume : 0;
        out[3] = level / 7.5f - 1.0f;
    }
    float left = 0;
    float right = 0;
    for(u8 i = 0; i < 4; ++i) {
        if(nr51 & (1 << (4 + i))) {
            left += out[i];
        }
        if(nr51 & (1 << i)) {
            right += out[i];
        }
    }
    left *= (((nr50 >> 4) & 7) + 1) / 8.0f;
    right *= ((nr50 & 7) + 1) / 8.0f;
    sampleBuf.push_back(static_cast<i16>(left * 3000.0f));
    sampleBuf.push_back(static_cast<i16>(right * 3000.0f));
}

u8 Apu::read(u16 addr) const {
    if(addr == kRegNr52) {
        return 0x70 | (powerOn ? 0x80 : 0x00)
             | (ch1.enabled ? 0x01 : 0x00)
             | (ch2.enabled ? 0x02 : 0x00)
             | (ch3.enabled ? 0x04 : 0x00)
             | (ch4.enabled ? 0x08 : 0x00);
    }
    if(addr >= kWaveRamStart && addr <= kWaveRamEnd) {
        if(ch3.enabled) {
            return ch3.justRead ? waveRam[ch3.pos >> 1] : 0xFF;  // [particularitate hardware DMG] citirea CPU întoarce octetul real doar în acel ciclu, altfel 0xFF
        }
        return waveRam[addr & 0x0F];
    }
    if(addr >= kRegNr10 && addr <= kRegNr51) {
        return regs[addr - kRegNr10] | kReadMask[addr - kRegNr10];
    }
    return 0xFF;
}

void Apu::write(u16 addr, u8 value) {
    if(addr == kRegNr52) {
        bool on = value & 0x80;
        if(powerOn && !on) {
            powerOff();
        }
        powerOn = on;
        return;
    }
    if(addr >= kWaveRamStart && addr <= kWaveRamEnd) {
        if(ch3.enabled) {
            if(ch3.justRead) {  // [particularitate hardware DMG] scrierea CPU ajunge în memoria de undă doar în ciclul de citire
                waveRam[ch3.pos >> 1] = value;
            }
        } else {
            waveRam[addr & 0x0F] = value;
        }
        return;
    }
    if(!powerOn) {
        switch(addr) {
            case kRegNr11: {
                ch1.lengthCounter = 64 - (value & 0x3F);
                break;
            }
            case kRegNr21: {
                ch2.lengthCounter = 64 - (value & 0x3F);
                break;
            }
            case kRegNr31: {
                ch3.lengthCounter = 256 - value;
                break;
            }
            case kRegNr41: {
                ch4.lengthCounter = 64 - (value & 0x3F);
                break;
            }
            default: {
                break;
            }
        }
        return;
    }
    if(addr >= kRegNr10 && addr <= kRegNr51) {
        regs[addr - kRegNr10] = value;
        applyWrite(addr, value);
    }
}

void Apu::lengthQuirk(bool& lengthEnable, u16& lengthCounter, bool& enabled, u8 value, u16 maxLen) {
    bool newEnable = value & 0x40;
    bool nextStepSkipsLength = frameStep & 1;
    if(nextStepSkipsLength && !lengthEnable && newEnable && lengthCounter > 0) {
        --lengthCounter;
        if(lengthCounter == 0 && !(value & 0x80)) {
            enabled = false;
        }
    }
    lengthEnable = newEnable;
    if((value & 0x80) && lengthCounter == 0 && newEnable && nextStepSkipsLength) {
        lengthCounter = maxLen - 1;
    }
}

void Apu::powerOff() {
    u16 len1 = ch1.lengthCounter;
    u16 len2 = ch2.lengthCounter;
    u16 len3 = ch3.lengthCounter;
    u16 len4 = ch4.lengthCounter;
    for(u16 addr = kRegNr10; addr <= kRegNr51; ++addr) {
        regs[addr - kRegNr10] = 0;
        applyWrite(addr, 0);
    }
    ch1.lengthCounter = len1;
    ch2.lengthCounter = len2;
    ch3.lengthCounter = len3;
    ch4.lengthCounter = len4;
    ch1.enabled = false;
    ch2.enabled = false;
    ch3.enabled = false;
    ch4.enabled = false;
    frameStep = 0;
}

void Apu::applyWrite(u16 addr, u8 value) {
    switch(addr) {
        case kRegNr10: {
            sweepPeriod = (value >> 4) & 7;
            sweepNegate = value & 0x08;
            sweepShift = value & 0x07;
            if(sweepNegateUsed && !sweepNegate) {  // [eroare hardware DMG] dezactivarea modului negativ după ce a fost folosit oprește canalul 1
                ch1.enabled = false;
            }
            break;
        }
        case kRegNr11: {
            ch1.duty = value >> 6;
            ch1.lengthCounter = 64 - (value & 0x3F);
            break;
        }
        case kRegNr12: {
            ch1.envVolume = value >> 4;
            ch1.envUp = value & 0x08;
            ch1.envPeriod = value & 0x07;
            ch1.dacOn = (value & 0xF8) != 0;
            if(!ch1.dacOn) {
                ch1.enabled = false;
            }
            break;
        }
        case kRegNr13: {
            ch1.freq = (ch1.freq & 0x0700) | value;
            break;
        }
        case kRegNr14: {
            ch1.freq = (ch1.freq & 0x00FF) | ((value & 0x07) << 8);
            lengthQuirk(ch1.lengthEnable, ch1.lengthCounter, ch1.enabled, value, 64);
            if(value & 0x80) {
                triggerSquare(ch1, true);
            }
            break;
        }
        case kRegNr21: {
            ch2.duty = value >> 6;
            ch2.lengthCounter = 64 - (value & 0x3F);
            break;
        }
        case kRegNr22: {
            ch2.envVolume = value >> 4;
            ch2.envUp = value & 0x08;
            ch2.envPeriod = value & 0x07;
            ch2.dacOn = (value & 0xF8) != 0;
            if(!ch2.dacOn) {
                ch2.enabled = false;
            }
            break;
        }
        case kRegNr23: {
            ch2.freq = (ch2.freq & 0x0700) | value;
            break;
        }
        case kRegNr24: {
            ch2.freq = (ch2.freq & 0x00FF) | ((value & 0x07) << 8);
            lengthQuirk(ch2.lengthEnable, ch2.lengthCounter, ch2.enabled, value, 64);
            if(value & 0x80) {
                triggerSquare(ch2, false);
            }
            break;
        }
        case kRegNr30: {
            ch3.dacOn = value & 0x80;
            if(!ch3.dacOn) {
                ch3.enabled = false;
            }
            break;
        }
        case kRegNr31: {
            ch3.lengthCounter = 256 - value;
            break;
        }
        case kRegNr32: {
            ch3.volCode = (value >> 5) & 0x03;
            break;
        }
        case kRegNr33: {
            ch3.freq = (ch3.freq & 0x0700) | value;
            break;
        }
        case kRegNr34: {
            ch3.freq = (ch3.freq & 0x00FF) | ((value & 0x07) << 8);
            lengthQuirk(ch3.lengthEnable, ch3.lengthCounter, ch3.enabled, value, 256);
            if(value & 0x80) {
                triggerWave();
            }
            break;
        }
        case kRegNr41: {
            ch4.lengthCounter = 64 - (value & 0x3F);
            break;
        }
        case kRegNr42: {
            ch4.envVolume = value >> 4;
            ch4.envUp = value & 0x08;
            ch4.envPeriod = value & 0x07;
            ch4.dacOn = (value & 0xF8) != 0;
            if(!ch4.dacOn) {
                ch4.enabled = false;
            }
            break;
        }
        case kRegNr43: {
            ch4.shift = value >> 4;
            ch4.width7 = value & 0x08;
            ch4.divCode = value & 0x07;
            break;
        }
        case kRegNr44: {
            lengthQuirk(ch4.lengthEnable, ch4.lengthCounter, ch4.enabled, value, 64);
            if(value & 0x80) {
                triggerNoise();
            }
            break;
        }
        case kRegNr50: {
            nr50 = value;
            break;
        }
        case kRegNr51: {
            nr51 = value;
            break;
        }
        default: {
            break;
        }
    }
}

void Apu::triggerSquare(Square& ch, bool withSweep) {
    ch.enabled = ch.dacOn;
    if(ch.lengthCounter == 0) {
        ch.lengthCounter = 64;
    }
    ch.timer = (2048 - ch.freq) * 4;
    ch.volume = ch.envVolume;
    ch.envTimer = ch.envPeriod;
    if(withSweep) {
        shadowFreq = ch.freq;
        sweepTimer = sweepPeriod ? sweepPeriod : 8;
        sweepEnabled = sweepPeriod || sweepShift;
        sweepNegateUsed = false;
        if(sweepShift) {
            sweepCalc();
        }
    }
}

void Apu::triggerWave() {
    if(ch3.enabled && ch3.dacOn && ch3.timer == 2) {  // [eroare hardware DMG] reactivarea canalului de undă lângă o citire corupe memoria de undă
        u32 offset = ((ch3.pos + 1) >> 1) & 0x0F;
        if(offset < 4) {
            waveRam[0] = waveRam[offset];
        } else {
            u32 base = offset & 0x0C;
            for(u32 k = 0; k < 4; ++k) {
                waveRam[k] = waveRam[base + k];
            }
        }
    }
    ch3.enabled = ch3.dacOn;
    if(ch3.lengthCounter == 0) {
        ch3.lengthCounter = 256;
    }
    ch3.timer = (2048 - ch3.freq) * 2 + 6;  // [particularitate hardware DMG] declanșarea canalului de undă are o întârziere de 6 cicli T
    ch3.pos = 0;
    ch3.justRead = false;
}

void Apu::triggerNoise() {
    ch4.enabled = ch4.dacOn;
    if(ch4.lengthCounter == 0) {
        ch4.lengthCounter = 64;
    }
    ch4.timer = kNoiseDivisor[ch4.divCode] << ch4.shift;
    ch4.lfsr = 0x7FFF;
    ch4.volume = ch4.envVolume;
    ch4.envTimer = ch4.envPeriod;
}

void Apu::serialize(StateOut& s) const {
    s.put(ch1);
    s.put(ch2);
    s.put(ch3);
    s.put(ch4);
    s.put(sweepPeriod);
    s.put(sweepNegate);
    s.put(sweepShift);
    s.put(sweepTimer);
    s.put(sweepEnabled);
    s.put(sweepNegateUsed);
    s.put(shadowFreq);
    s.put(powerOn);
    s.put(nr50);
    s.put(nr51);
    s.put(regs);
    s.put(waveRam);
    s.put(frameTimer);
    s.put(frameStep);
    s.put(sampleCounter);
}

void Apu::deserialize(StateIn& s) {
    s.get(ch1);
    s.get(ch2);
    s.get(ch3);
    s.get(ch4);
    s.get(sweepPeriod);
    s.get(sweepNegate);
    s.get(sweepShift);
    s.get(sweepTimer);
    s.get(sweepEnabled);
    s.get(sweepNegateUsed);
    s.get(shadowFreq);
    s.get(powerOn);
    s.get(nr50);
    s.get(nr51);
    s.get(regs);
    s.get(waveRam);
    s.get(frameTimer);
    s.get(frameStep);
    s.get(sampleCounter);
}
