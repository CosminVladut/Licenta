#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <fstream>
#include <string>
#include <vector>

#include <SDL3/SDL_main.h>

#include "common.h"
#include "core/gameboy.h"
#include "frontend/window.h"

namespace {

std::vector<u8> loadFile(const char* path) {
    std::ifstream file(path, std::ios::binary);
    if(!file) {
        return {};
    }
    return std::vector<u8>(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

std::string blarggText(GameBoy& gb) {
    std::string text;
    for(u16 i = 0; i < 0x800; ++i) {
        u8 c = gb.peek(0xA004 + i);
        if(c == 0) {
            break;
        }
        text.push_back(static_cast<char>(c));
    }
    return text;
}

int runTest(const char* romPath, u32 maxFrames) {
    if(!romPath) {
        std::fprintf(stderr, "--test requires a rom path\n");
        return 2;
    }
    std::vector<u8> rom = loadFile(romPath);
    if(rom.size() < 0x8000) {
        std::fprintf(stderr, "--test: could not load rom: %s\n", romPath);
        return 2;
    }
    GameBoy gb(std::move(rom), std::string(romPath) + ".sav");
    for(u32 i = 0; i < maxFrames; ++i) {
        gb.runFrame();
        gb.audioSamples().clear();

        bool sig = gb.peek(0xA001) == 0xDE && gb.peek(0xA002) == 0xB0 && gb.peek(0xA003) == 0x61;
        u8 result = gb.peek(0xA000);
        if(sig && result != 0x80) {
            std::string text = blarggText(gb);
            std::printf("%s\n[result code %u]\n", text.c_str(), result);
            return result == 0 ? 0 : 1;
        }

        const std::string& out = gb.serialText();
        if(out.find("Passed") != std::string::npos) {
            return 0;
        }
        if(out.find("Failed") != std::string::npos) {
            return 1;
        }
    }
    std::fprintf(stderr, "\n--test: no result after %u frames (timeout)\n", maxFrames);
    return 1;
}

}

int main(int argc, char** argv) {
    const char* romPath = nullptr;
    bool debug = false;
    bool test = false;
    u32 maxFrames = 2000;
    for(int i = 1; i < argc; ++i) {
        if(std::strcmp(argv[i], "--debug") == 0) {
            debug = true;
        } else if(std::strcmp(argv[i], "--test") == 0) {
            test = true;
            if(i + 1 < argc && std::atoi(argv[i + 1]) > 0) {
                maxFrames = static_cast<u32>(std::atoi(argv[++i]));
            }
        } else if(argv[i][0] != '-') {
            romPath = argv[i];
        }
    }

    try {
        if(test) {
            return runTest(romPath, maxFrames);
        }

        Window window;
        if(!window.init("gbemu")) {
            return 1;
        }
        if(romPath) {
            window.loadRom(romPath);
        }
        if(debug) {
            window.startDebug();
        }
        window.run();
        return 0;
    } catch(const std::exception& e) {
        std::fprintf(stderr, "Eroare fatală: %s. Programul se închide.\n", e.what());
        return 1;
    }
}
