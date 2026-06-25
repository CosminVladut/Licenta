#include "core/joypad.h"

#include "core/savestate.h"

u8 Joypad::read() const {
    u8 low = 0x0F;
    if(!(select & 0x10)) {
        low &= dpad;
    }
    if(!(select & 0x20)) {
        low &= buttons;
    }
    return 0xC0 | select | low;
}

void Joypad::write(u8 value) {
    select = value & 0x30;
}

void Joypad::setButton(Button button, bool pressed, u8& intFlags) {
    u8 index = static_cast<u8>(button);
    u8& group = (index < 4) ? dpad : buttons;
    u8 bit = 1 << (index & 0x03);
    if(pressed) {
        if(group & bit) {
            intFlags |= kIntJoypad;
        }
        group &= ~bit;
    } else {
        group |= bit;
    }
}

void Joypad::serialize(StateOut& s) const {
    s.put(select);
    s.put(dpad);
    s.put(buttons);
}

void Joypad::deserialize(StateIn& s) {
    s.get(select);
    s.get(dpad);
    s.get(buttons);
}
