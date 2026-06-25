#include "core/mbc.h"

#include "core/savestate.h"

Mbc::Mbc(const std::vector<u8>& rom, std::vector<u8>& ram) : rom(rom), ram(ram) {
}

bool Mbc::supported(u8 cartType) {
    switch(cartType) {
        case 0x00:
        case 0x01:
        case 0x02:
        case 0x03:
        case 0x05:
        case 0x06:
        case 0x0F:
        case 0x10:
        case 0x11:
        case 0x12:
        case 0x13:
        case 0x19:
        case 0x1A:
        case 0x1B:
        case 0x1C:
        case 0x1D:
        case 0x1E:
        case 0xFF: {
            return true;
        }
        default: {
            return false;
        }
    }
}

std::unique_ptr<Mbc> Mbc::create(u8 cartType, const std::vector<u8>& rom, std::vector<u8>& ram) {
    switch(cartType) {
        case 0x00: {
            return std::make_unique<NoMbc>(rom, ram);
        }
        case 0x01:
        case 0x02:
        case 0x03: {
            return std::make_unique<Mbc1>(rom, ram);
        }
        case 0x05:
        case 0x06: {
            return std::make_unique<Mbc2>(rom, ram);
        }
        case 0x0F:
        case 0x10:
        case 0x11:
        case 0x12:
        case 0x13: {
            return std::make_unique<Mbc3>(rom, ram);
        }
        case 0x19:
        case 0x1A:
        case 0x1B:
        case 0x1C:
        case 0x1D:
        case 0x1E: {
            return std::make_unique<Mbc5>(rom, ram);
        }
        case 0xFF: {
            return std::make_unique<HuC1>(rom, ram);
        }
        default: {
            return nullptr;
        }
    }
}

u8 NoMbc::readRom(u16 addr) const {
    if(addr < rom.size()) {
        return rom[addr];
    }
    return 0xFF;
}

u8 NoMbc::readRam(u16 addr) const {
    (void)addr;
    return 0xFF;
}

void NoMbc::writeRom(u16 addr, u8 value) {
    (void)addr;
    (void)value;
}

void NoMbc::writeRam(u16 addr, u8 value) {
    (void)addr;
    (void)value;
}

u8 Mbc1::readRom(u16 addr) const {
    u32 banks = static_cast<u32>(rom.size()) / 0x4000;
    if(addr < 0x4000) {
        u32 bank = advancedMode ? ((ramBank << 5) % banks) : 0;
        return rom[bank * 0x4000 + addr];
    }
    u32 bank = ((ramBank << 5) | romBank) % banks;
    return rom[bank * 0x4000 + (addr & 0x3FFF)];
}

u32 Mbc1::ramOffset(u16 addr) const {
    u32 bank = advancedMode ? ramBank : 0;
    return (bank * 0x2000 + (addr & 0x1FFF)) % static_cast<u32>(ram.size());
}

u8 Mbc1::readRam(u16 addr) const {
    if(!ramEnabled || ram.empty()) {
        return 0xFF;
    }
    return ram[ramOffset(addr)];
}

void Mbc1::writeRom(u16 addr, u8 value) {
    if(addr < 0x2000) {
        ramEnabled = (value & 0x0F) == 0x0A;
        return;
    }
    if(addr < 0x4000) {
        romBank = value & 0x1F;
        if(romBank == 0) {
            romBank = 1;
        }
        return;
    }
    if(addr < 0x6000) {
        ramBank = value & 0x03;
        return;
    }
    advancedMode = value & 0x01;
}

void Mbc1::writeRam(u16 addr, u8 value) {
    if(!ramEnabled || ram.empty()) {
        return;
    }
    ram[ramOffset(addr)] = value;
}

u8 Mbc3::readRom(u16 addr) const {
    if(addr < 0x4000) {
        return rom[addr];
    }
    u32 banks = static_cast<u32>(rom.size()) / 0x4000;
    return rom[(romBank % banks) * 0x4000 + (addr & 0x3FFF)];
}

u8 Mbc3::readRam(u16 addr) const {
    if(!ramEnabled || ramBank > 0x03 || ram.empty()) {
        return 0xFF;
    }
    return ram[(ramBank * 0x2000 + (addr & 0x1FFF)) % static_cast<u32>(ram.size())];
}

void Mbc3::writeRom(u16 addr, u8 value) {
    if(addr < 0x2000) {
        ramEnabled = (value & 0x0F) == 0x0A;
        return;
    }
    if(addr < 0x4000) {
        romBank = value & 0x7F;
        if(romBank == 0) {
            romBank = 1;
        }
        return;
    }
    if(addr < 0x6000) {
        ramBank = value & 0x0F;
        return;
    }
}

void Mbc3::writeRam(u16 addr, u8 value) {
    if(!ramEnabled || ramBank > 0x03 || ram.empty()) {
        return;
    }
    ram[(ramBank * 0x2000 + (addr & 0x1FFF)) % static_cast<u32>(ram.size())] = value;
}

u8 Mbc2::readRom(u16 addr) const {
    if(addr < 0x4000) {
        return rom[addr];
    }
    u32 banks = static_cast<u32>(rom.size()) / 0x4000;
    return rom[(romBank % banks) * 0x4000 + (addr & 0x3FFF)];
}

u8 Mbc2::readRam(u16 addr) const {
    if(!ramEnabled || ram.empty()) {
        return 0xFF;
    }
    return ram[addr & 0x01FF] | 0xF0;
}

void Mbc2::writeRom(u16 addr, u8 value) {
    if(addr >= 0x4000) {
        return;
    }
    if(addr & 0x0100) {
        romBank = value & 0x0F;
        if(romBank == 0) {
            romBank = 1;
        }
    } else {
        ramEnabled = (value & 0x0F) == 0x0A;
    }
}

void Mbc2::writeRam(u16 addr, u8 value) {
    if(!ramEnabled || ram.empty()) {
        return;
    }
    ram[addr & 0x01FF] = value & 0x0F;
}

u8 Mbc5::readRom(u16 addr) const {
    if(addr < 0x4000) {
        return rom[addr];
    }
    u32 banks = static_cast<u32>(rom.size()) / 0x4000;
    return rom[(romBank % banks) * 0x4000 + (addr & 0x3FFF)];
}

u32 Mbc5::ramOffset(u16 addr) const {
    return (ramBank * 0x2000 + (addr & 0x1FFF)) % static_cast<u32>(ram.size());
}

u8 Mbc5::readRam(u16 addr) const {
    if(!ramEnabled || ram.empty()) {
        return 0xFF;
    }
    return ram[ramOffset(addr)];
}

void Mbc5::writeRom(u16 addr, u8 value) {
    if(addr < 0x2000) {
        ramEnabled = (value & 0x0F) == 0x0A;
        return;
    }
    if(addr < 0x3000) {
        romBank = (romBank & 0x100) | value;
        return;
    }
    if(addr < 0x4000) {
        romBank = (romBank & 0x00FF) | (static_cast<u16>(value & 0x01) << 8);
        return;
    }
    if(addr < 0x6000) {
        ramBank = value & 0x0F;
        return;
    }
}

void Mbc5::writeRam(u16 addr, u8 value) {
    if(!ramEnabled || ram.empty()) {
        return;
    }
    ram[ramOffset(addr)] = value;
}

u8 HuC1::readRom(u16 addr) const {
    if(addr < 0x4000) {
        return rom[addr];
    }
    u32 banks = static_cast<u32>(rom.size()) / 0x4000;
    return rom[(romBank % banks) * 0x4000 + (addr & 0x3FFF)];
}

u32 HuC1::ramOffset(u16 addr) const {
    return (ramBank * 0x2000 + (addr & 0x1FFF)) % static_cast<u32>(ram.size());
}

u8 HuC1::readRam(u16 addr) const {
    if(irMode) {
        return 0xC0;
    }
    if(ram.empty()) {
        return 0xFF;
    }
    return ram[ramOffset(addr)];
}

void HuC1::writeRom(u16 addr, u8 value) {
    if(addr < 0x2000) {
        irMode = (value & 0x0F) == 0x0E;
        return;
    }
    if(addr < 0x4000) {
        romBank = value & 0x3F;
        if(romBank == 0) {
            romBank = 1;
        }
        return;
    }
    if(addr < 0x6000) {
        ramBank = value & 0x03;
        return;
    }
}

void HuC1::writeRam(u16 addr, u8 value) {
    if(irMode || ram.empty()) {
        return;
    }
    ram[ramOffset(addr)] = value;
}

void Mbc1::serialize(StateOut& s) const {
    s.put(romBank);
    s.put(ramBank);
    s.put(ramEnabled);
    s.put(advancedMode);
}

void Mbc1::deserialize(StateIn& s) {
    s.get(romBank);
    s.get(ramBank);
    s.get(ramEnabled);
    s.get(advancedMode);
}

void Mbc2::serialize(StateOut& s) const {
    s.put(romBank);
    s.put(ramEnabled);
}

void Mbc2::deserialize(StateIn& s) {
    s.get(romBank);
    s.get(ramEnabled);
}

void Mbc3::serialize(StateOut& s) const {
    s.put(romBank);
    s.put(ramBank);
    s.put(ramEnabled);
}

void Mbc3::deserialize(StateIn& s) {
    s.get(romBank);
    s.get(ramBank);
    s.get(ramEnabled);
}

void Mbc5::serialize(StateOut& s) const {
    s.put(romBank);
    s.put(ramBank);
    s.put(ramEnabled);
}

void Mbc5::deserialize(StateIn& s) {
    s.get(romBank);
    s.get(ramBank);
    s.get(ramEnabled);
}

void HuC1::serialize(StateOut& s) const {
    s.put(romBank);
    s.put(ramBank);
    s.put(irMode);
}

void HuC1::deserialize(StateIn& s) {
    s.get(romBank);
    s.get(ramBank);
    s.get(irMode);
}
