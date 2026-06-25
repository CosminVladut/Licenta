#include "core/cartridge.h"

#include "core/savestate.h"

#include <cstdio>
#include <fstream>
#include <stdexcept>

namespace {

u32 ramSizeFromCode(u8 code) {
    switch(code) {
        case 0x02: {
            return 0x2000;
        }
        case 0x03: {
            return 0x8000;
        }
        case 0x04: {
            return 0x20000;
        }
        case 0x05: {
            return 0x10000;
        }
        default: {
            return 0;
        }
    }
}

bool typeHasRam(u8 type) {
    switch(type) {
        case 0x02:
        case 0x03:
        case 0x08:
        case 0x09:
        case 0x0C:
        case 0x0D:
        case 0x10:
        case 0x12:
        case 0x13:
        case 0x1A:
        case 0x1B:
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

bool batteryFromType(u8 type) {
    switch(type) {
        case 0x03:
        case 0x06:
        case 0x09:
        case 0x0D:
        case 0x0F:
        case 0x10:
        case 0x13:
        case 0x1B:
        case 0x1E:
        case 0xFF: {
            return true;
        }
        default: {
            return false;
        }
    }
}

}

Cartridge::Cartridge(std::vector<u8> romData, std::string savePath)
    : rom(std::move(romData)), savePath(std::move(savePath)) {
    if(rom.size() < 0x8000) {
        throw std::runtime_error("rom too small to be a valid cartridge");
    }
    for(u16 i = 0x0134; i < 0x0144 && rom[i] != 0; ++i) {
        romTitle += static_cast<char>(rom[i]);
    }
    u8 type = rom[0x0147];
    if(type == 0x05 || type == 0x06) {
        ram.resize(512);
    } else {
        u32 ramSize = ramSizeFromCode(rom[0x0149]);
        if(ramSize == 0 && typeHasRam(type)) {
            ramSize = 0x2000;
        }
        ram.resize(ramSize);
    }
    hasBattery = batteryFromType(type);
    mbc = Mbc::create(rom[0x0147], rom, ram);
    if(!mbc) {
        throw std::runtime_error("unsupported cartridge type");
    }
    if(hasBattery && !ram.empty()) {
        std::ifstream save(this->savePath, std::ios::binary);
        if(save) {
            save.read(reinterpret_cast<char*>(ram.data()),
                      static_cast<std::streamsize>(ram.size()));
        }
    }
    std::printf("loaded \"%s\", type %02X, rom %zu KiB, ram %zu KiB%s\n",
                romTitle.c_str(), rom[0x0147], rom.size() / 1024, ram.size() / 1024,
                hasBattery ? ", battery" : "");
}

void Cartridge::saveRam() const {
    if(!hasBattery || ram.empty()) {
        return;
    }
    std::ofstream save(savePath, std::ios::binary);
    save.write(reinterpret_cast<const char*>(ram.data()), static_cast<std::streamsize>(ram.size()));
}

u8 Cartridge::readRom(u16 addr) const {
    return mbc->readRom(addr);
}

u8 Cartridge::readRam(u16 addr) const {
    return mbc->readRam(addr);
}

void Cartridge::writeRom(u16 addr, u8 value) {
    mbc->writeRom(addr, value);
}

void Cartridge::writeRam(u16 addr, u8 value) {
    mbc->writeRam(addr, value);
}

const std::string& Cartridge::title() const {
    return romTitle;
}

void Cartridge::serialize(StateOut& s) const {
    if(!ram.empty()) {
        s.bytes(ram.data(), ram.size());
    }
    mbc->serialize(s);
}

void Cartridge::deserialize(StateIn& s) {
    if(!ram.empty()) {
        s.bytes(ram.data(), ram.size());
    }
    mbc->deserialize(s);
}

u32 Cartridge::romHash() const {
    u32 h = 2166136261u;
    for(u8 b : rom) {
        h = (h ^ b) * 16777619u;
    }
    return h;
}
