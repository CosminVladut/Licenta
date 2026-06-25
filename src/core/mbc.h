#pragma once

#include <memory>
#include <vector>

#include "common.h"

struct StateOut;
struct StateIn;

class Mbc {
public:
    Mbc(const std::vector<u8>& rom, std::vector<u8>& ram);
    virtual ~Mbc() = default;
    virtual u8 readRom(u16 addr) const = 0;
    virtual u8 readRam(u16 addr) const = 0;
    virtual void writeRom(u16 addr, u8 value) = 0;
    virtual void writeRam(u16 addr, u8 value) = 0;
    virtual void serialize(StateOut& s) const { (void)s; }
    virtual void deserialize(StateIn& s) { (void)s; }

    static std::unique_ptr<Mbc> create(u8 cartType, const std::vector<u8>& rom, std::vector<u8>& ram);
    static bool supported(u8 cartType);

protected:
    const std::vector<u8>& rom;
    std::vector<u8>& ram;
};

class NoMbc final : public Mbc {
public:
    using Mbc::Mbc;
    u8 readRom(u16 addr) const override;
    u8 readRam(u16 addr) const override;
    void writeRom(u16 addr, u8 value) override;
    void writeRam(u16 addr, u8 value) override;
};

class Mbc3 final : public Mbc {
public:
    using Mbc::Mbc;
    u8 readRom(u16 addr) const override;
    u8 readRam(u16 addr) const override;
    void writeRom(u16 addr, u8 value) override;
    void writeRam(u16 addr, u8 value) override;
    void serialize(StateOut& s) const override;
    void deserialize(StateIn& s) override;

private:
    u8 romBank = 1;
    u8 ramBank = 0;
    bool ramEnabled = false;
};

class Mbc1 final : public Mbc {
public:
    using Mbc::Mbc;
    u8 readRom(u16 addr) const override;
    u8 readRam(u16 addr) const override;
    void writeRom(u16 addr, u8 value) override;
    void writeRam(u16 addr, u8 value) override;
    void serialize(StateOut& s) const override;
    void deserialize(StateIn& s) override;

private:
    u8 romBank = 1;
    u8 ramBank = 0;
    bool ramEnabled = false;
    bool advancedMode = false;

    u32 ramOffset(u16 addr) const;
};

class Mbc2 final : public Mbc {
public:
    using Mbc::Mbc;
    u8 readRom(u16 addr) const override;
    u8 readRam(u16 addr) const override;
    void writeRom(u16 addr, u8 value) override;
    void writeRam(u16 addr, u8 value) override;
    void serialize(StateOut& s) const override;
    void deserialize(StateIn& s) override;

private:
    u8 romBank = 1;
    bool ramEnabled = false;
};

class Mbc5 final : public Mbc {
public:
    using Mbc::Mbc;
    u8 readRom(u16 addr) const override;
    u8 readRam(u16 addr) const override;
    void writeRom(u16 addr, u8 value) override;
    void writeRam(u16 addr, u8 value) override;
    void serialize(StateOut& s) const override;
    void deserialize(StateIn& s) override;

private:
    u16 romBank = 1;
    u8 ramBank = 0;
    bool ramEnabled = false;

    u32 ramOffset(u16 addr) const;
};

class HuC1 final : public Mbc {
public:
    using Mbc::Mbc;
    u8 readRom(u16 addr) const override;
    u8 readRam(u16 addr) const override;
    void writeRom(u16 addr, u8 value) override;
    void writeRam(u16 addr, u8 value) override;
    void serialize(StateOut& s) const override;
    void deserialize(StateIn& s) override;

private:
    u8 romBank = 1;
    u8 ramBank = 0;
    bool irMode = false;

    u32 ramOffset(u16 addr) const;
};
