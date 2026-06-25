#pragma once

#include "common.h"

enum class Button : u8 {
    Right = 0,
    Left = 1,
    Up = 2,
    Down = 3,
    A = 4,
    B = 5,
    Select = 6,
    Start = 7
};

struct StateOut;
struct StateIn;

class Joypad {
public:
    u8 read() const;
    void write(u8 value);
    void setButton(Button button, bool pressed, u8& intFlags);
    void serialize(StateOut& s) const;
    void deserialize(StateIn& s);

private:
    u8 select = 0x30;
    u8 dpad = 0x0F;
    u8 buttons = 0x0F;
};
