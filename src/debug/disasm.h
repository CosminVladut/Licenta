#pragma once

#include "common.h"

class Bus;

u16 disassemble(Bus& bus, u16 addr, char* out, u32 outSize);
