#pragma once

#include <memory>
#include <string>
#include <vector>

#include "common.h"
#include "core/mbc.h"

struct StateOut;
struct StateIn;

class Cartridge {
public:
    Cartridge(std::vector<u8> romData, std::string savePath);

    u8 readRom(u16 addr) const;
    u8 readRam(u16 addr) const;
    void writeRom(u16 addr, u8 value);
    void writeRam(u16 addr, u8 value);

    void saveRam() const;
    void serialize(StateOut& s) const;
    void deserialize(StateIn& s);
    u32 romHash() const;

    const std::string& title() const;

private:
    std::vector<u8> rom;
    std::vector<u8> ram;
    std::unique_ptr<Mbc> mbc;
    std::string romTitle;
    std::string savePath;
    bool hasBattery = false;
};
