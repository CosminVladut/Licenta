#include "frontend/window.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>

#if defined(__linux__)
#include <unistd.h>
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#pragma comment(lib, "psapi.lib")
#elif defined(__APPLE__)
#include <mach/mach.h>
#endif

#include "core/savestate.h"

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>

namespace {

constexpr u64 kFrameNs = 16742706;

size_t currentRssBytes() {
#if defined(__linux__)
    std::ifstream file("/proc/self/statm");
    long totalPages = 0;
    long residentPages = 0;
    if(file >> totalPages >> residentPages) {
        return static_cast<size_t>(residentPages) * static_cast<size_t>(sysconf(_SC_PAGESIZE));
    }
#elif defined(_WIN32)
    PROCESS_MEMORY_COUNTERS pmc;
    if(GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        return static_cast<size_t>(pmc.WorkingSetSize);
    }
#elif defined(__APPLE__)
    mach_task_basic_info_data_t info;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if(task_info(mach_task_self(), MACH_TASK_BASIC_INFO,
                 reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS) {
        return static_cast<size_t>(info.resident_size);
    }
#endif
    return 0;
}

std::string formatBytes(size_t bytes) {
    double mb = bytes / (1024.0 * 1024.0);
    char buf[32];
    if(mb < 1024.0) {
        std::snprintf(buf, sizeof(buf), "%.1f MB", mb);
    } else {
        std::snprintf(buf, sizeof(buf), "%.2f GB", mb / 1024.0);
    }
    return buf;
}

bool mapKey(SDL_Keycode key, Button& out) {
    switch(key) {
        case SDLK_RIGHT: {
            out = Button::Right;
            return true;
        }
        case SDLK_LEFT: {
            out = Button::Left;
            return true;
        }
        case SDLK_UP: {
            out = Button::Up;
            return true;
        }
        case SDLK_DOWN: {
            out = Button::Down;
            return true;
        }
        case SDLK_Z: {
            out = Button::A;
            return true;
        }
        case SDLK_X: {
            out = Button::B;
            return true;
        }
        case SDLK_BACKSPACE: {
            out = Button::Select;
            return true;
        }
        case SDLK_RETURN: {
            out = Button::Start;
            return true;
        }
        default: {
            return false;
        }
    }
}

SDL_WindowID eventWindowId(const SDL_Event& event) {
    switch(event.type) {
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            return event.key.windowID;
        }
        case SDL_EVENT_MOUSE_MOTION: {
            return event.motion.windowID;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            return event.button.windowID;
        }
        case SDL_EVENT_MOUSE_WHEEL: {
            return event.wheel.windowID;
        }
        case SDL_EVENT_TEXT_INPUT: {
            return event.text.windowID;
        }
        default: {
            if(event.type >= SDL_EVENT_WINDOW_FIRST && event.type <= SDL_EVENT_WINDOW_LAST) {
                return event.window.windowID;
            }
            return 0;
        }
    }
}

u32 fnv(const u8* d, size_t n) {
    u32 h = 2166136261u;
    for(size_t i = 0; i < n; ++i) {
        h = (h ^ d[i]) * 16777619u;
    }
    return h;
}

std::string toAbsolute(const std::string& path) {
    std::error_code ec;
    std::filesystem::path abs = std::filesystem::weakly_canonical(path, ec);
    if(ec) {
        abs = std::filesystem::absolute(path, ec);
    }
    return ec ? path : abs.string();
}

std::vector<u8> loadFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if(!file) {
        return {};
    }
    return std::vector<u8>(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
}

}

void Window::loadFontIntoCurrentContext() {
    static const ImWchar ranges[] = {
        0x0020, 0x00FF,
        0x0100, 0x017F,
        0x0218, 0x021B,
        0
    };
    static const char* candidates[] = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
        "C:\\Windows\\Fonts\\consola.ttf",
        "/System/Library/Fonts/Menlo.ttc"
    };
    ImGuiIO& io = ImGui::GetIO();
    for(const char* path : candidates) {
        if(std::ifstream(path).good()) {
            io.Fonts->AddFontFromFileTTF(path, 15.0f, nullptr, ranges);
            return;
        }
    }
}

bool Window::init(const char* title) {
    if(!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }
    SDL_AudioSpec spec = {SDL_AUDIO_S16, 2, 44100};
    audioStream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if(audioStream) {
        SDL_ResumeAudioStreamDevice(audioStream);
    } else {
        std::fprintf(stderr, "audio unavailable: %s\n", SDL_GetError());
    }

    window = SDL_CreateWindow(title, kLcdWidth * 4, kLcdHeight * 4 + 19, SDL_WINDOW_RESIZABLE);
    renderer = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
    if(!renderer) {
        std::fprintf(stderr, "window creation failed: %s\n", SDL_GetError());
        return false;
    }
    SDL_SetRenderVSync(renderer, 1);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, kLcdWidth, kLcdHeight);
    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    mainId = SDL_GetWindowID(window);

    dbgWindow = SDL_CreateWindow("Depanare", 540, 620, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
    dbgRenderer = dbgWindow ? SDL_CreateRenderer(dbgWindow, nullptr) : nullptr;
    if(!dbgRenderer) {
        std::fprintf(stderr, "debug window creation failed: %s\n", SDL_GetError());
        return false;
    }
    dbgId = SDL_GetWindowID(dbgWindow);
    tileTex = SDL_CreateTexture(dbgRenderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 128, 192);
    SDL_SetTextureScaleMode(tileTex, SDL_SCALEMODE_NEAREST);
    oamTex = SDL_CreateTexture(dbgRenderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 72, 85);
    SDL_SetTextureScaleMode(oamTex, SDL_SCALEMODE_NEAREST);

    helpWindow = SDL_CreateWindow("Instrucțiuni", 500, 620, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
    helpRenderer = helpWindow ? SDL_CreateRenderer(helpWindow, nullptr) : nullptr;
    if(!helpRenderer) {
        std::fprintf(stderr, "help window creation failed: %s\n", SDL_GetError());
        return false;
    }
    SDL_SetRenderVSync(helpRenderer, 1);
    helpId = SDL_GetWindowID(helpWindow);

    IMGUI_CHECKVERSION();
    mainCtx = ImGui::CreateContext();
    ImGui::SetCurrentContext(mainCtx);
    ImGui::GetIO().IniFilename = nullptr;
    loadFontIntoCurrentContext();
    ImGui::StyleColorsDark();
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

    dbgCtx = ImGui::CreateContext();
    ImGui::SetCurrentContext(dbgCtx);
    ImGui::GetIO().IniFilename = nullptr;
    loadFontIntoCurrentContext();
    ImGui::StyleColorsDark();
    ImGui_ImplSDL3_InitForSDLRenderer(dbgWindow, dbgRenderer);
    ImGui_ImplSDLRenderer3_Init(dbgRenderer);

    helpCtx = ImGui::CreateContext();
    ImGui::SetCurrentContext(helpCtx);
    ImGui::GetIO().IniFilename = nullptr;
    loadFontIntoCurrentContext();
    ImGui::StyleColorsDark();
    ImGui_ImplSDL3_InitForSDLRenderer(helpWindow, helpRenderer);
    ImGui_ImplSDLRenderer3_Init(helpRenderer);

    loadRecent();
    return true;
}

void Window::startDebug() {
    setDebugVisible(true);
}

void Window::layoutSideWindows() {
    int x = 0;
    int y = 0;
    int w = 0;
    SDL_GetWindowPosition(window, &x, &y);
    SDL_GetWindowSize(window, &w, nullptr);
    if(showHelp) {
        int hw = 0;
        SDL_GetWindowSize(helpWindow, &hw, nullptr);
        SDL_SetWindowPosition(helpWindow, x - hw - 12, y);
    }
    if(showDebugWindow) {
        SDL_SetWindowPosition(dbgWindow, x + w + 12, y);
    }
}

void Window::setDebugVisible(bool visible) {
    showDebugWindow = visible;
    if(visible) {
        SDL_ShowWindow(dbgWindow);
        SDL_RaiseWindow(dbgWindow);
        layoutSideWindows();
    } else {
        SDL_HideWindow(dbgWindow);
    }
}

void Window::setHelpVisible(bool visible) {
    showHelp = visible;
    if(visible) {
        SDL_ShowWindow(helpWindow);
        SDL_RaiseWindow(helpWindow);
        layoutSideWindows();
    } else {
        SDL_HideWindow(helpWindow);
    }
}

bool Window::loadRom(const std::string& path) {
    std::string abs = toAbsolute(path);
    std::vector<u8> rom = loadFile(abs);
    if(rom.size() < 0x8000) {
        std::fprintf(stderr, "failed to load rom: %s\n", abs.c_str());
        setToast("Fișierul ROM nu a putut fi încărcat sau este invalid.");
        return false;
    }
    if(!Mbc::supported(rom[0x0147])) {
        std::fprintf(stderr, "unsupported cartridge type %02X\n", rom[0x0147]);
        char msg[64];
        std::snprintf(msg, sizeof(msg), "Tip de cartuș nesuportat (%02X).", rom[0x0147]);
        setToast(msg);
        return false;
    }
    if(gb) {
        gb->saveRam();
    }
    romPath = abs;
    gb = std::make_unique<GameBoy>(std::move(rom), abs + ".sav");
    frameIndex = 0;
    lastPerfFrame = 0;
    SDL_SetWindowTitle(window, (std::string("gbemu - ") + gb->title()).c_str());
    addRecent(abs);
    return true;
}

void Window::loadRecent() {
    char* dir = SDL_GetPrefPath("gbemu", "gbemu");
    if(!dir) {
        return;
    }
    std::ifstream file(std::string(dir) + "recent.txt");
    SDL_free(dir);
    std::string line;
    while(std::getline(file, line) && recentRoms.size() < 8) {
        if(!line.empty()) {
            recentRoms.push_back(line);
        }
    }
}

void Window::saveRecent() {
    char* dir = SDL_GetPrefPath("gbemu", "gbemu");
    if(!dir) {
        return;
    }
    std::ofstream file(std::string(dir) + "recent.txt");
    SDL_free(dir);
    for(const std::string& path : recentRoms) {
        file << path << '\n';
    }
}

void Window::addRecent(const std::string& path) {
    recentRoms.erase(std::remove(recentRoms.begin(), recentRoms.end(), path), recentRoms.end());
    recentRoms.insert(recentRoms.begin(), path);
    if(recentRoms.size() > 8) {
        recentRoms.resize(8);
    }
    saveRecent();
}

void Window::closeRom() {
    if(gb) {
        gb->saveRam();
        gb.reset();
    }
    romPath.clear();
    paused = false;
    SDL_SetWindowTitle(window, "gbemu");
}

void Window::onFilePicked(void* userdata, const char* const* filelist, int filter) {
    (void)filter;
    Window* self = static_cast<Window*>(userdata);
    if(filelist && filelist[0]) {
        self->pendingRom = filelist[0];
        self->hasPending = true;
    }
}

void Window::openRomDialog() {
    static const SDL_DialogFileFilter filters[] = {
        {"Game Boy ROM", "gb;gbc"},
        {"All files", "*"}
    };
    SDL_ShowOpenFileDialog(onFilePicked, this, window, filters, 2, nullptr, false);
}

void Window::pushAudio(std::vector<i16>& samples) {
    if(audioStream && !samples.empty()) {
        if(SDL_GetAudioStreamQueued(audioStream) < 10560) {
            SDL_PutAudioStreamData(audioStream, samples.data(), static_cast<int>(samples.size() * sizeof(i16)));
        }
    }
    samples.clear();
}

void Window::pollEvents() {
    SDL_Event event;
    while(SDL_PollEvent(&event)) {
        SDL_WindowID wid = eventWindowId(event);
        ImGuiContext* target = mainCtx;
        if(wid == dbgId) {
            target = dbgCtx;
        } else if(wid == helpId) {
            target = helpCtx;
        }
        ImGui::SetCurrentContext(target);
        ImGui_ImplSDL3_ProcessEvent(&event);

        if(event.type == SDL_EVENT_QUIT) {
            requestQuit();
        } else if(event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
            if(event.window.windowID == mainId) {
                requestQuit();
            } else if(event.window.windowID == dbgId) {
                setDebugVisible(false);
            } else if(event.window.windowID == helpId) {
                setHelpVisible(false);
            }
        } else if((event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) && !event.key.repeat) {
            if(event.type == SDL_EVENT_KEY_DOWN && (event.key.mod & SDL_KMOD_CTRL)) {
                if(event.key.key == SDLK_O) {
                    openRomDialog();
                }
                if(event.key.key == SDLK_R && gb) {
                    loadRom(romPath);
                }
                if(event.key.key == SDLK_E && gb) {
                    requestClose();
                }
                if(event.key.key == SDLK_H) {
                    setHelpVisible(!showHelp);
                }
                if(event.key.key == SDLK_D) {
                    setDebugVisible(!showDebugWindow);
                }
                if(event.key.key == SDLK_P) {
                    showPerf = !showPerf;
                }
            }
            if(event.type == SDL_EVENT_KEY_DOWN) {
                if(event.key.key == SDLK_SPACE && gb) {
                    paused = !paused;
                }
                if(event.key.key == SDLK_F10 && gb && paused) {
                    gb->stepInstruction();
                }
                if(event.key.key == SDLK_F11 && gb && paused) {
                    gb->runFrame();
                }
            }
            if(event.type == SDL_EVENT_KEY_DOWN && wid == mainId && !gb && !recentRoms.empty() && deleteIdx < 0) {
                int n = static_cast<int>(recentRoms.size());
                if(event.key.key == SDLK_UP) {
                    recentSel = (recentSel - 1 + n) % n;
                } else if(event.key.key == SDLK_DOWN) {
                    recentSel = (recentSel + 1) % n;
                } else if(event.key.key == SDLK_RETURN) {
                    pendingRom = recentRoms[recentSel];
                    hasPending = true;
                } else if(event.key.key == SDLK_DELETE || event.key.key == SDLK_BACKSPACE) {
                    deleteIdx = recentSel;
                    deleteRequested = true;
                }
            }
            ImGui::SetCurrentContext(mainCtx);
            Button button;
            if(wid == mainId && gb && !stateMenuOpen && !ImGui::GetIO().WantCaptureKeyboard && mapKey(event.key.key, button)) {
                gb->setButton(button, event.type == SDL_EVENT_KEY_DOWN);
            }
        }
    }
}

void Window::drawMenuBar() {
    if(ImGui::BeginMainMenuBar()) {
        menuBarHeight = ImGui::GetWindowSize().y;
        if(ImGui::BeginMenu("Fișier")) {
            if(ImGui::MenuItem("Deschide ROM...", "Ctrl+O")) {
                openRomDialog();
            }
            if(ImGui::MenuItem("Resetare", "Ctrl+R", false, gb != nullptr)) {
                loadRom(romPath);
            }
            if(gb && ImGui::MenuItem("Închide jocul", "Ctrl+E")) {
                requestClose();
            }
            ImGui::Separator();
            if(ImGui::MenuItem("Ieșire")) {
                requestQuit();
            }
            ImGui::EndMenu();
        }
        if(ImGui::BeginMenu("Depanare")) {
            if(ImGui::MenuItem("Fereastră de depanare", "Ctrl+D", showDebugWindow)) {
                setDebugVisible(!showDebugWindow);
            }
            if(ImGui::MenuItem("Indicator performanță", "Ctrl+P", showPerf)) {
                showPerf = !showPerf;
            }
            ImGui::Separator();
            if(ImGui::MenuItem(paused ? "Reia" : "Pauză", "Space", false, gb != nullptr)) {
                paused = !paused;
            }
            if(ImGui::MenuItem("Pas instrucțiune", "F10", false, gb && paused)) {
                gb->stepInstruction();
            }
            if(ImGui::MenuItem("Pas cadru", "F11", false, gb && paused)) {
                gb->runFrame();
            }
            ImGui::EndMenu();
        }
        if(ImGui::BeginMenu("Ajutor")) {
            if(ImGui::MenuItem("Instrucțiuni", "Ctrl+H", showHelp)) {
                setHelpVisible(!showHelp);
            }
            ImGui::EndMenu();
        }
        ImGui::EndMainMenuBar();
    }
}

void Window::drawDebugWindow() {
    ImVec2 size = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("##debugger", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize
                 | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse
                 | ImGuiWindowFlags_NoBringToFrontOnFocus);
    if(!gb) {
        ImGui::TextUnformatted("Niciun joc încărcat.");
        ImGui::End();
        return;
    }
    GbState s = gb->snapshot();
    ImGui::SeparatorText("Procesor");
    ImGui::Text("PC  %04X    SP  %04X", s.pc, s.sp);
    ImGui::Text("AF  %04X    BC  %04X", (s.a << 8) | s.f, (s.b << 8) | s.c);
    ImGui::Text("DE  %04X    HL  %04X", (s.d << 8) | s.e, (s.h << 8) | s.l);
    ImGui::Text("Indicatori:");
    ImGui::SameLine();
    ImGui::TextColored((s.f & 0x80) ? ImVec4(0.4f, 1, 0.4f, 1) : ImVec4(0.4f, 0.4f, 0.4f, 1), "Z");
    ImGui::SameLine();
    ImGui::TextColored((s.f & 0x40) ? ImVec4(0.4f, 1, 0.4f, 1) : ImVec4(0.4f, 0.4f, 0.4f, 1), "N");
    ImGui::SameLine();
    ImGui::TextColored((s.f & 0x20) ? ImVec4(0.4f, 1, 0.4f, 1) : ImVec4(0.4f, 0.4f, 0.4f, 1), "H");
    ImGui::SameLine();
    ImGui::TextColored((s.f & 0x10) ? ImVec4(0.4f, 1, 0.4f, 1) : ImVec4(0.4f, 0.4f, 0.4f, 1), "C");
    ImGui::SameLine();
    ImGui::Text("   IME %d  %s", s.ime ? 1 : 0, s.halted ? "HALT" : "");
    char dis[64];
    gb->disasmAt(s.pc, dis, sizeof(dis));
    ImGui::Text("Urmează: %s", dis);

    ImGui::SeparatorText("Intrare/Ieșire");
    ImGui::Text("LCDC %02X  STAT %02X  LY %3d", s.lcdc, s.stat, s.ly);
    ImGui::Text("SCX %3d  SCY %3d", s.scx, s.scy);
    ImGui::Text("IF %02X  IE %02X  cicli %llu", s.intFlags & 0x1F, s.intEnable & 0x1F, static_cast<unsigned long long>(s.cycles));

    if(ImGui::Button(paused ? "Reia" : "Pauză")) {
        paused = !paused;
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!paused);
    if(ImGui::Button("Pas")) {
        gb->stepInstruction();
    }
    ImGui::SameLine();
    if(ImGui::Button("Cadru")) {
        gb->runFrame();
    }
    ImGui::EndDisabled();

    if(ImGui::CollapsingHeader("Date brute (VRAM)")) {
        ImGui::Image((ImTextureID)(intptr_t)tileTex, ImVec2(256, 384));
    }

    if(ImGui::CollapsingHeader("Sprite-uri (OAM)")) {
        ImGui::Image((ImTextureID)(intptr_t)oamTex, ImVec2(216, 255));
        ImGui::BeginChild("oamlist", ImVec2(0, 150));
        for(u32 i = 0; i < 40; ++i) {
            u16 oam = static_cast<u16>(kOamStart + i * 4);
            int y = gb->peek(oam) - 16;
            int x = gb->peek(oam + 1) - 8;
            u8 tile = gb->peek(oam + 2);
            u8 attr = gb->peek(oam + 3);
            ImGui::Text("%02u  X%4d Y%4d  tile %02X  %c%c P%d", i, x, y, tile,
                        (attr & 0x40) ? 'Y' : '-', (attr & 0x20) ? 'X' : '-',
                        (attr & 0x10) ? 1 : 0);
        }
        ImGui::EndChild();
    }

    ImGui::SeparatorText("Memorie");
    static char addrBuf[5] = "C000";
    static char valBuf[3] = "00";

    auto gotoHit = [&](int idx) {
        if(memSearchHits.empty()) {
            return;
        }
        int count = static_cast<int>(memSearchHits.size());
        memSearchIdx = ((idx % count) + count) % count;
        std::snprintf(addrBuf, sizeof(addrBuf), "%04X", memSearchHits[memSearchIdx]);
        scrollMem = true;
    };
    auto doSearch = [&]() {
        u8 needle = static_cast<u8>(std::strtol(valBuf, nullptr, 16));
        memSearchHits.clear();
        for(u32 a = 0; a <= 0xFFFF; ++a) {
            if(gb->peek(static_cast<u16>(a)) == needle) {
                memSearchHits.push_back(static_cast<u16>(a));
            }
        }
        memSearchIdx = 0;
        if(!memSearchHits.empty()) {
            std::snprintf(addrBuf, sizeof(addrBuf), "%04X", memSearchHits[0]);
            scrollMem = true;
        }
    };

    ImGuiIO& io = ImGui::GetIO();
    if(io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F)) {
        memFocusValue = true;
        memSearchMode = true;
    }
    if(io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_W)) {
        memFocusValue = true;
        memSearchMode = false;
        u16 cur = static_cast<u16>(std::strtol(addrBuf, nullptr, 16));
        if(cur < kVramStart && !memSearchHits.empty()) {
            int count = static_cast<int>(memSearchHits.size());
            for(int i = 0; i < count; ++i) {
                int idx = (memSearchIdx + i) % count;
                if(memSearchHits[idx] >= kVramStart) {
                    memSearchIdx = idx;
                    std::snprintf(addrBuf, sizeof(addrBuf), "%04X", memSearchHits[idx]);
                    scrollMem = true;
                    break;
                }
            }
        }
    }

    ImGui::SetNextItemWidth(56);
    if(ImGui::InputText("adresă", addrBuf, sizeof(addrBuf), ImGuiInputTextFlags_CharsHexadecimal)) {
        scrollMem = true;
    }
    u16 target = static_cast<u16>(std::strtol(addrBuf, nullptr, 16));
    bool writable = target >= kVramStart;

    if(!ImGui::IsAnyItemActive()) {
        int delta = 0;
        if(ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) {
            delta = -1;
        } else if(ImGui::IsKeyPressed(ImGuiKey_RightArrow)) {
            delta = 1;
        } else if(ImGui::IsKeyPressed(ImGuiKey_UpArrow)) {
            delta = -16;
        } else if(ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
            delta = 16;
        }
        if(delta != 0) {
            int nt = static_cast<int>(target) + delta;
            if(nt < 0) {
                nt = 0;
            } else if(nt > 0xFFFF) {
                nt = 0xFFFF;
            }
            if(nt / 16 != target / 16) {
                scrollMem = true;
            }
            target = static_cast<u16>(nt);
            writable = target >= kVramStart;
            std::snprintf(addrBuf, sizeof(addrBuf), "%04X", target);
            std::snprintf(valBuf, sizeof(valBuf), "%02X", gb->peek(target));
        }
    }

    ImGui::SameLine();
    if(memFocusValue) {
        ImGui::SetKeyboardFocusHere();
        memFocusValue = false;
    }
    ImGui::SetNextItemWidth(36);
    bool consumedEnter = false;
    if(ImGui::InputText("valoare", valBuf, sizeof(valBuf), ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_EnterReturnsTrue)) {
        consumedEnter = true;
        if(memSearchMode) {
            doSearch();
        } else if(writable) {
            gb->writeByte(target, static_cast<u8>(std::strtol(valBuf, nullptr, 16)));
            scrollMem = true;
        }
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!writable);
    if(ImGui::Button("Scrie")) {
        gb->writeByte(target, static_cast<u8>(std::strtol(valBuf, nullptr, 16)));
        scrollMem = true;
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if(writable) {
        ImGui::Text("(acum: %02X)", gb->peek(target));
    } else {
        ImGui::TextUnformatted("(ROM, doar citire)");
    }

    if(memSearchMode) {
        if(ImGui::Button("Caută (Ctrl+F)")) {
            doSearch();
        }
        if(!memSearchHits.empty()) {
            ImGui::SameLine();
            if(ImGui::Button("< Anterior (P)")) {
                gotoHit(memSearchIdx - 1);
            }
            ImGui::SameLine();
            if(ImGui::Button("Următor (Enter) >")) {
                gotoHit(memSearchIdx + 1);
            }
            ImGui::SameLine();
            ImGui::Text("%d / %d", memSearchIdx + 1, static_cast<int>(memSearchHits.size()));
            if(!ImGui::IsAnyItemActive() && !consumedEnter) {
                if(ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
                    gotoHit(memSearchIdx + 1);
                }
                if(ImGui::IsKeyPressed(ImGuiKey_P)) {
                    gotoHit(memSearchIdx - 1);
                }
            }
        }
    } else {
        ImGui::TextDisabled("Mod scriere (Ctrl+F pentru căutare)");
    }

    ImGui::TextUnformatted("      00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F");
    ImGui::BeginChild("hex");
    if(scrollMem) {
        u16 scrollTarget = static_cast<u16>(std::strtol(addrBuf, nullptr, 16));
        int targetRow = scrollTarget / 16;
        float lineH = ImGui::GetTextLineHeightWithSpacing();
        float centered = targetRow * lineH - ImGui::GetWindowHeight() * 0.5f + lineH * 0.5f;
        ImGui::SetScrollY(centered < 0.0f ? 0.0f : centered);
        scrollMem = false;
    }
    ImGuiListClipper clipper;
    clipper.Begin(0x10000 / 16);
    while(clipper.Step()) {
        for(int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            u16 base = static_cast<u16>(row * 16);
            char line[128];
            int n = std::snprintf(line, sizeof(line), "%04X  ", base);
            for(u16 i = 0; i < 16; ++i) {
                n += std::snprintf(line + n, sizeof(line) - n, "%02X ", gb->peek(base + i));
            }
            if(target >= base && target < base + 16) {
                ImGui::TextColored(ImVec4(1.0f, 0.9f, 0.3f, 1.0f), "%s", line);
                int idx = 6 + (target - base) * 3;
                char saved = line[idx];
                line[idx] = '\0';
                ImVec2 rowMin = ImGui::GetItemRectMin();
                ImVec2 rowMax = ImGui::GetItemRectMax();
                float startX = rowMin.x + ImGui::CalcTextSize(line).x;
                line[idx] = saved;
                float cellW = ImGui::CalcTextSize("00").x;
                ImGui::GetWindowDrawList()->AddRectFilled(
                    ImVec2(startX, rowMin.y), ImVec2(startX + cellW, rowMax.y),
                    IM_COL32(255, 110, 40, 110));
            } else {
                ImGui::TextUnformatted(line);
            }
            ImVec2 rmin = ImGui::GetItemRectMin();
            ImVec2 rmax = ImGui::GetItemRectMax();
            ImVec2 mouse = ImGui::GetIO().MousePos;
            if(ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)
                && mouse.y >= rmin.y && mouse.y < rmax.y && mouse.x >= rmin.x) {
                float prefixW = ImGui::CalcTextSize("0000  ").x;
                float cellW3 = ImGui::CalcTextSize("000").x;
                int ci = static_cast<int>((mouse.x - rmin.x - prefixW) / cellW3);
                if(ci >= 0 && ci < 16) {
                    std::snprintf(addrBuf, sizeof(addrBuf), "%04X", static_cast<u16>(base + ci));
                    std::snprintf(valBuf, sizeof(valBuf), "%02X", gb->peek(static_cast<u16>(base + ci)));
                }
            }
        }
    }
    ImGui::EndChild();
    ImGui::End();
}

void Window::updateTileTexture() {
    if(!gb) {
        return;
    }
    static constexpr u32 shades[4] = {0xFFFFFFFF, 0xFFAAAAAA, 0xFF555555, 0xFF000000};
    static u32 pixels[128 * 192];
    for(u32 t = 0; t < 384; ++t) {
        u16 base = static_cast<u16>(kVramStart + t * 16);
        u32 tileCol = t % 16;
        u32 tileRow = t / 16;
        for(u32 row = 0; row < 8; ++row) {
            u8 lo = gb->peek(base + row * 2);
            u8 hi = gb->peek(base + row * 2 + 1);
            for(u32 x = 0; x < 8; ++x) {
                u8 shift = 7 - x;
                u8 color = static_cast<u8>((((hi >> shift) & 1) << 1) | ((lo >> shift) & 1));
                pixels[(tileRow * 8 + row) * 128 + (tileCol * 8 + x)] = shades[color];
            }
        }
    }
    SDL_UpdateTexture(tileTex, nullptr, pixels, 128 * sizeof(u32));
}

void Window::updateOamTexture() {
    if(!gb) {
        return;
    }
    static constexpr u32 shades[4] = {0xFFFFFFFF, 0xFFAAAAAA, 0xFF555555, 0xFF000000};
    static u32 pixels[72 * 85];
    for(int i = 0; i < 72 * 85; ++i) {
        pixels[i] = 0xFF202020;
    }
    u8 lcdc = gb->peek(kRegLcdc);
    u8 obp0 = gb->peek(kRegObp0);
    u8 obp1 = gb->peek(kRegObp1);
    int height = (lcdc & kLcdcObjSize) ? 16 : 8;
    for(u32 i = 0; i < 40; ++i) {
        u16 oam = static_cast<u16>(kOamStart + i * 4);
        u8 tile = gb->peek(oam + 2);
        u8 attr = gb->peek(oam + 3);
        bool yflip = attr & 0x40;
        bool xflip = attr & 0x20;
        u8 palette = (attr & 0x10) ? obp1 : obp0;
        u32 cellX = (i % 8) * 9;
        u32 cellY = (i / 8) * 17;
        for(int r = 0; r < height; ++r) {
            int srcRow = yflip ? (height - 1 - r) : r;
            u8 t = tile;
            int inRow = srcRow;
            if(height == 16) {
                t = (srcRow < 8) ? (tile & 0xFE) : (tile | 0x01);
                inRow = srcRow & 7;
            }
            u16 addr = static_cast<u16>(kVramStart + t * 16 + inRow * 2);
            u8 lo = gb->peek(addr);
            u8 hi = gb->peek(addr + 1);
            for(int c = 0; c < 8; ++c) {
                int shift = xflip ? c : (7 - c);
                u8 color = static_cast<u8>((((hi >> shift) & 1) << 1) | ((lo >> shift) & 1));
                if(color == 0) {
                    continue;
                }
                pixels[(cellY + r) * 72 + (cellX + c)] = shades[(palette >> (color * 2)) & 0x03];
            }
        }
    }
    SDL_UpdateTexture(oamTex, nullptr, pixels, 72 * sizeof(u32));
}

void Window::drawHelp() {
    ImVec2 size = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(size);
    ImGui::Begin("##help", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize
                 | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse
                 | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImGui::TextUnformatted("gbemu este un emulator de Game Boy (DMG).");
    ImGui::Spacing();
    ImGui::SeparatorText("Încărcarea unui joc");
    ImGui::TextUnformatted("Deschide ROM (Ctrl+O) -  alege un fișier .gb");
    ImGui::TextUnformatted("Resetare (Ctrl+R)     -  repornește jocul curent");
    ImGui::TextUnformatted("Închide jocul (Ctrl+E)-  închide jocul curent");
    ImGui::Spacing();
    ImGui::SeparatorText("Controale");
    ImGui::TextUnformatted("Săgeți      -  D-Pad");
    ImGui::TextUnformatted("Z           -  butonul A");
    ImGui::TextUnformatted("X           -  butonul B");
    ImGui::TextUnformatted("Enter       -  Start");
    ImGui::TextUnformatted("Backspace   -  Select");
    ImGui::Spacing();
    ImGui::SeparatorText("Salvare");
    ImGui::TextWrapped("Jocurile cu baterie se salvează automat într-un fișier "
                       ".sav lângă ROM la închiderea ferestrei.");
    ImGui::TextWrapped("Esc deschide salvările de stare: 5 sloturi per joc, cu "
                       "imagine și dată. Navigare cu săgeți și Enter.");
    ImGui::Spacing();
    ImGui::SeparatorText("Depanare (meniul Depanare)");
    ImGui::TextUnformatted("Fereastră depanare (Ctrl+D) -  fereastra separată");
    ImGui::TextUnformatted("Indicator perf. (Ctrl+P)    -  FPS, CPU, memorie");
    ImGui::TextUnformatted("Pauză (Space)               -  oprește emularea");
    ImGui::TextUnformatted("Pas instrucțiune (F10)      -  o instrucțiune");
    ImGui::TextUnformatted("Pas cadru (F11)             -  un cadru întreg");
    ImGui::End();
}

void Window::drawStartScreen() {
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, disp.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(disp.x * 0.8f, 0));
    ImGui::Begin("##start", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize
                 | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus);
    if(recentRoms.empty()) {
        ImGui::TextUnformatted("Niciun joc încărcat.");
        ImGui::TextUnformatted("Fișier > Deschide ROM... pentru a alege un joc.");
    } else {
        if(recentSel >= static_cast<int>(recentRoms.size())) {
            recentSel = static_cast<int>(recentRoms.size()) - 1;
        }
        if(recentSel < 0) {
            recentSel = 0;
        }
        ImGui::TextUnformatted("Jocuri recente (săgeți, Enter, Delete = ștergere):");
        ImGui::Separator();
        for(int i = 0; i < static_cast<int>(recentRoms.size()); ++i) {
            const std::string& p = recentRoms[i];
            size_t slash = p.find_last_of("/\\");
            const char* name = p.c_str() + (slash == std::string::npos ? 0 : slash + 1);
            ImGui::PushID(i);
            if(ImGui::Selectable(name, i == recentSel)) {
                recentSel = i;
                pendingRom = p;
                hasPending = true;
            }
            ImGui::PopID();
        }
    }

    if(deleteRequested) {
        ImGui::OpenPopup("Confirmare ștergere");
        deleteRequested = false;
        deleteConfirm = false;
    }
    if(ImGui::BeginPopupModal("Confirmare ștergere", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Ștergi acest joc din listă?");
        if(deleteIdx >= 0 && deleteIdx < static_cast<int>(recentRoms.size())) {
            const std::string& p = recentRoms[deleteIdx];
            size_t slash = p.find_last_of("/\\");
            const char* name = p.c_str() + (slash == std::string::npos ? 0 : slash + 1);
            ImGui::TextWrapped("%s", name);
        }
        ImGui::Spacing();

        if(ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_RightArrow)
            || ImGui::IsKeyPressed(ImGuiKey_UpArrow) || ImGui::IsKeyPressed(ImGuiKey_DownArrow)) {
            deleteConfirm = !deleteConfirm;
        }
        bool act = false;
        bool doDelete = false;

        ImVec4 sel(0.20f, 0.50f, 0.25f, 1.0f);
        if(deleteConfirm) {
            ImGui::PushStyleColor(ImGuiCol_Button, sel);
        }
        if(ImGui::Button("Da", ImVec2(80, 0))) {
            act = true;
            doDelete = true;
        }
        if(deleteConfirm) {
            ImGui::PopStyleColor();
        }
        ImGui::SameLine();
        if(!deleteConfirm) {
            ImGui::PushStyleColor(ImGuiCol_Button, sel);
        }
        if(ImGui::Button("Nu", ImVec2(80, 0))) {
            act = true;
            doDelete = false;
        }
        if(!deleteConfirm) {
            ImGui::PopStyleColor();
        }

        if(ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) {
            act = true;
            doDelete = deleteConfirm;
        }
        if(ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            act = true;
            doDelete = false;
        }
        if(act) {
            if(doDelete && deleteIdx >= 0 && deleteIdx < static_cast<int>(recentRoms.size())) {
                recentRoms.erase(recentRoms.begin() + deleteIdx);
                saveRecent();
                if(recentSel >= static_cast<int>(recentRoms.size())) {
                    recentSel = std::max(0, static_cast<int>(recentRoms.size()) - 1);
                }
            }
            deleteIdx = -1;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::End();
}

void Window::updatePerf() {
    u64 wallNs = SDL_GetTicksNS();
    if(lastPerfNs == 0) {
        lastPerfNs = wallNs;
        lastCpuClock = static_cast<i64>(std::clock());
        lastPerfFrame = frameIndex;
        return;
    }
    if(wallNs - lastPerfNs < 500000000ULL) {
        return;
    }
    i64 nowClock = static_cast<i64>(std::clock());
    double cpuSec = static_cast<double>(nowClock - lastCpuClock) / CLOCKS_PER_SEC;
    double wallSec = static_cast<double>(wallNs - lastPerfNs) / 1e9;
    double pct = wallSec > 0.0 ? (cpuSec / wallSec * 100.0) : 0.0;
    u32 frames = (frameIndex >= lastPerfFrame) ? (frameIndex - lastPerfFrame) : 0;
    double fps = wallSec > 0.0 ? frames / wallSec : 0.0;
    lastCpuClock = nowClock;
    lastPerfNs = wallNs;
    lastPerfFrame = frameIndex;

    size_t rss = currentRssBytes();
    char buf[80];
    if(rss > 0) {
        std::snprintf(buf, sizeof(buf), "FPS %2.0f   CPU %2.0f%%   RAM %s", fps, pct, formatBytes(rss).c_str());
    } else {
        std::snprintf(buf, sizeof(buf), "FPS %2.0f   CPU %2.0f%%", fps, pct);
    }
    perfText = buf;
}

void Window::drawPerfOverlay() {
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    float winWidth = ImGui::CalcTextSize(perfText.c_str()).x + ImGui::GetStyle().WindowPadding.x * 2.0f;
    ImGui::SetNextWindowPos(ImVec2(disp.x - winWidth - 8.0f, menuBarHeight + 6.0f), ImGuiCond_Always);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 1.0f));
    ImGui::Begin("##perf", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs
                 | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav
                 | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoMove);
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(255, 255, 255, 255));
    ImGui::TextUnformatted(perfText.c_str());
    ImGui::PopStyleColor();
    ImGui::End();
    ImGui::PopStyleColor();
}

void Window::renderGameWindow() {
    SDL_SetRenderDrawColor(renderer, 20, 20, 24, 255);
    SDL_RenderClear(renderer);
    if(gb) {
        SDL_UpdateTexture(texture, nullptr, gb->framebuffer(), kLcdWidth * sizeof(u32));
        int ow = 0;
        int oh = 0;
        SDL_GetCurrentRenderOutputSize(renderer, &ow, &oh);
        float availH = oh - menuBarHeight;
        float scale = std::floor(std::min(ow / static_cast<float>(kLcdWidth), availH / static_cast<float>(kLcdHeight)));
        if(scale < 1.0f) {
            scale = 1.0f;
        }
        float dw = kLcdWidth * scale;
        float dh = kLcdHeight * scale;
        SDL_FRect dst = {(ow - dw) * 0.5f, menuBarHeight + (availH - dh) * 0.5f, dw, dh};
        SDL_RenderTexture(renderer, texture, nullptr, &dst);
    }
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
    SDL_RenderPresent(renderer);
}

void Window::run() {
    const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
    float refresh = (mode && mode->refresh_rate > 1.0f) ? mode->refresh_rate : 60.0f;
    u64 loopPeriod = static_cast<u64>(1.0e9 / refresh);

    u64 prev = SDL_GetTicksNS();
    u64 accumulator = 0;
    u64 nextLoop = prev;
    bool firstFrame = true;
    while(running) {
        pollEvents();
        if(hasPending) {
            hasPending = false;
            requestOpen(pendingRom);
        }
        u64 now = SDL_GetTicksNS();
        u64 elapsed = now - prev;
        prev = now;
        if(elapsed > 250000000ULL) {
            elapsed = 250000000ULL;
        }
        if(gb && !paused && !stateMenuOpen) {
            accumulator += elapsed;
            while(accumulator >= kFrameNs) {
                ++frameIndex;
                gb->runFrame();
                pushAudio(gb->audioSamples());
                accumulator -= kFrameNs;
            }
        } else {
            accumulator = 0;
            if(gb) {
                gb->audioSamples().clear();
            }
        }
        updatePerf();

        ImGui::SetCurrentContext(mainCtx);
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        drawMenuBar();
        if(!gb) {
            drawStartScreen();
        }
        bool escPressed = gb && ImGui::IsKeyPressed(ImGuiKey_Escape);
        if(stateMenuOpen) {
            drawStateMenu(escPressed);
        } else if(escPressed && !ImGui::IsPopupOpen("Salvezi?")) {
            openStateMenu();
        }
        drawSavePrompt();
        if(showPerf) {
            drawPerfOverlay();
        }
        drawToast();
        ImGui::Render();
        renderGameWindow();

        if(firstFrame) {
            SDL_SetWindowSize(window, kLcdWidth * 4, static_cast<int>(kLcdHeight * 4 + menuBarHeight));
            SDL_SyncWindow(window);
            layoutSideWindows();
            firstFrame = false;
        }

        if(showHelp) {
            ImGui::SetCurrentContext(helpCtx);
            ImGui_ImplSDLRenderer3_NewFrame();
            ImGui_ImplSDL3_NewFrame();
            ImGui::NewFrame();
            drawHelp();
            ImGui::Render();
            SDL_SetRenderDrawColor(helpRenderer, 30, 30, 34, 255);
            SDL_RenderClear(helpRenderer);
            ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), helpRenderer);
            SDL_RenderPresent(helpRenderer);
        }

        if(showDebugWindow) {
            updateTileTexture();
            updateOamTexture();
            ImGui::SetCurrentContext(dbgCtx);
            ImGui_ImplSDLRenderer3_NewFrame();
            ImGui_ImplSDL3_NewFrame();
            ImGui::NewFrame();
            drawDebugWindow();
            ImGui::Render();
            SDL_SetRenderDrawColor(dbgRenderer, 30, 30, 34, 255);
            SDL_RenderClear(dbgRenderer);
            ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), dbgRenderer);
            SDL_RenderPresent(dbgRenderer);
        }

        nextLoop += loopPeriod;
        u64 loopNow = SDL_GetTicksNS();
        if(nextLoop > loopNow) {
            SDL_DelayNS(nextLoop - loopNow);
        } else {
            nextLoop = loopNow;
        }
    }
    if(gb) {
        gb->saveRam();
    }
}

Window::~Window() {
    if(helpCtx) {
        ImGui::SetCurrentContext(helpCtx);
        ImGui_ImplSDLRenderer3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext(helpCtx);
    }
    if(dbgCtx) {
        ImGui::SetCurrentContext(dbgCtx);
        ImGui_ImplSDLRenderer3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext(dbgCtx);
    }
    if(mainCtx) {
        ImGui::SetCurrentContext(mainCtx);
        ImGui_ImplSDLRenderer3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext(mainCtx);
    }
    if(audioStream) {
        SDL_DestroyAudioStream(audioStream);
    }
    if(texture) {
        SDL_DestroyTexture(texture);
    }
    if(tileTex) {
        SDL_DestroyTexture(tileTex);
    }
    if(oamTex) {
        SDL_DestroyTexture(oamTex);
    }
    for(int n = 0; n < 5; ++n) {
        if(slotThumb[n]) {
            SDL_DestroyTexture(slotThumb[n]);
        }
    }
    if(helpRenderer) {
        SDL_DestroyRenderer(helpRenderer);
    }
    if(helpWindow) {
        SDL_DestroyWindow(helpWindow);
    }
    if(dbgRenderer) {
        SDL_DestroyRenderer(dbgRenderer);
    }
    if(dbgWindow) {
        SDL_DestroyWindow(dbgWindow);
    }
    if(renderer) {
        SDL_DestroyRenderer(renderer);
    }
    if(window) {
        SDL_DestroyWindow(window);
    }
    SDL_Quit();
}

std::string Window::statesDir() const {
    char* pref = SDL_GetPrefPath("gbemu", "gbemu");
    std::string base = pref ? pref : "";
    if(pref) {
        SDL_free(pref);
    }
    char hex[16];
    std::snprintf(hex, sizeof(hex), "%08x", gb ? gb->romHash() : 0u);
    std::string dir = base + "states/" + hex + "/";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

void Window::scanSlots() {
    std::string dir = statesDir();
    for(int n = 0; n < 5; ++n) {
        if(slotThumb[n]) {
            SDL_DestroyTexture(slotThumb[n]);
            slotThumb[n] = nullptr;
        }
        slotUsed[n] = false;
        slotTime[n].clear();
        std::string statePath = dir + std::to_string(n) + ".state";
        bool fileExists = false;
        bool valid = false;
        i64 ts = 0;
        {
            std::ifstream f(statePath, std::ios::binary);
            if(f) {
                fileExists = true;
                std::vector<u8> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
                if(d.size() >= 24 && std::memcmp(d.data(), "GBST", 4) == 0) {
                    u32 hash = 0;
                    u32 payloadSize = 0;
                    u32 checksum = 0;
                    std::memcpy(&hash, d.data() + 4, 4);
                    std::memcpy(&ts, d.data() + 8, 8);
                    std::memcpy(&payloadSize, d.data() + 16, 4);
                    std::memcpy(&checksum, d.data() + 20, 4);
                    if(gb && hash == gb->romHash() && d.size() == 24u + payloadSize && fnv(d.data() + 24, payloadSize) == checksum) {
                        valid = true;
                    }
                }
            }
        }
        if(valid) {
            slotUsed[n] = true;
            std::time_t t = static_cast<std::time_t>(ts);
            char buf[32];
            std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", std::localtime(&t));
            slotTime[n] = buf;
        } else if(fileExists) {
            std::error_code ec;
            std::filesystem::remove(statePath, ec);
            std::filesystem::remove(dir + std::to_string(n) + ".bmp", ec);
            continue;
        }
        SDL_Surface* s = SDL_LoadBMP((dir + std::to_string(n) + ".bmp").c_str());
        if(s) {
            slotThumb[n] = SDL_CreateTextureFromSurface(renderer, s);
            if(slotThumb[n]) {
                SDL_SetTextureScaleMode(slotThumb[n], SDL_SCALEMODE_NEAREST);
            }
            SDL_DestroySurface(s);
        }
    }
}

void Window::openStateMenu() {
    stateMenuOpen = true;
    slotSel = 0;
    statePage = 0;
    scanSlots();
}

void Window::closeStateMenu() {
    stateMenuOpen = false;
    savingForAction = false;
    actionPending = Pending::None;
    for(int n = 0; n < 5; ++n) {
        if(slotThumb[n]) {
            SDL_DestroyTexture(slotThumb[n]);
            slotThumb[n] = nullptr;
        }
    }
}

void Window::requestClose() {
    if(!gb) {
        return;
    }
    actionPending = Pending::Close;
    askSave = true;
}

void Window::requestOpen(const std::string& path) {
    if(!gb) {
        loadRom(path);
        return;
    }
    actionPending = Pending::Open;
    actionRom = path;
    askSave = true;
}

void Window::requestQuit() {
    if(!gb) {
        running = false;
        return;
    }
    actionPending = Pending::Quit;
    askSave = true;
}

void Window::executePending() {
    Pending p = actionPending;
    actionPending = Pending::None;
    savingForAction = false;
    if(stateMenuOpen) {
        closeStateMenu();
    }
    switch(p) {
        case Pending::Close: {
            closeRom();
            break;
        }
        case Pending::Open: {
            loadRom(actionRom);
            break;
        }
        case Pending::Quit: {
            running = false;
            break;
        }
        default: {
            break;
        }
    }
}

void Window::drawSavePrompt() {
    if(askSave) {
        ImGui::OpenPopup("Salvezi?");
        savePromptYes = true;
        askSave = false;
    }
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, disp.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if(ImGui::BeginPopupModal("Salvezi?", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Salvezi starea jocului curent înainte? (săgeți, Enter)");
        ImGui::Separator();
        if(ImGui::IsKeyPressed(ImGuiKey_UpArrow) || ImGui::IsKeyPressed(ImGuiKey_DownArrow)
            || ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_RightArrow)) {
            savePromptYes = !savePromptYes;
        }
        bool act = ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter);
        if(ImGui::Selectable("Da", savePromptYes)) {
            savePromptYes = true;
            act = true;
        }
        if(ImGui::Selectable("Nu", !savePromptYes)) {
            savePromptYes = false;
            act = true;
        }
        if(ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            actionPending = Pending::None;
            ImGui::CloseCurrentPopup();
        } else if(act) {
            ImGui::CloseCurrentPopup();
            if(savePromptYes) {
                savingForAction = true;
                openStateMenu();
            } else {
                executePending();
            }
        }
        ImGui::EndPopup();
    }
}

bool Window::saveSlot(i32 n) {
    if(!gb) {
        return false;
    }
    std::string dir = statesDir();
    StateOut blob;
    gb->saveState(blob);
    u32 hash = gb->romHash();
    u32 payloadSize = static_cast<u32>(blob.buf.size());
    u32 checksum = fnv(blob.buf.data(), blob.buf.size());
    i64 ts = static_cast<i64>(std::time(nullptr));
    std::ofstream f(dir + std::to_string(n) + ".state", std::ios::binary);
    if(!f) {
        return false;
    }
    f.write("GBST", 4);
    f.write(reinterpret_cast<const char*>(&hash), 4);
    f.write(reinterpret_cast<const char*>(&ts), 8);
    f.write(reinterpret_cast<const char*>(&payloadSize), 4);
    f.write(reinterpret_cast<const char*>(&checksum), 4);
    f.write(reinterpret_cast<const char*>(blob.buf.data()), static_cast<std::streamsize>(blob.buf.size()));
    f.close();
    SDL_Surface* surf = SDL_CreateSurfaceFrom(kLcdWidth, kLcdHeight, SDL_PIXELFORMAT_ARGB8888, const_cast<u32*>(gb->framebuffer()), kLcdWidth * sizeof(u32));
    if(surf) {
        SDL_SaveBMP(surf, (dir + std::to_string(n) + ".bmp").c_str());
        SDL_DestroySurface(surf);
    }
    return true;
}

bool Window::loadSlot(i32 n) {
    if(!gb) {
        return false;
    }
    std::ifstream f(statesDir() + std::to_string(n) + ".state", std::ios::binary);
    if(!f) {
        return false;
    }
    std::vector<u8> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if(d.size() < 24 || std::memcmp(d.data(), "GBST", 4) != 0) {
        return false;
    }
    u32 hash = 0;
    u32 payloadSize = 0;
    u32 checksum = 0;
    std::memcpy(&hash, d.data() + 4, 4);
    std::memcpy(&payloadSize, d.data() + 16, 4);
    std::memcpy(&checksum, d.data() + 20, 4);
    if(hash != gb->romHash() || d.size() != 24u + payloadSize) {
        return false;
    }
    if(fnv(d.data() + 24, payloadSize) != checksum) {
        return false;
    }
    return gb->loadState(d.data() + 24, payloadSize);
}

void Window::drawStateMenu(bool escPressed) {
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, disp.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(disp.x * 0.9f, 0));
    ImGui::Begin("##states", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize
                 | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBringToFrontOnFocus);
    bool up = ImGui::IsKeyPressed(ImGuiKey_UpArrow);
    bool down = ImGui::IsKeyPressed(ImGuiKey_DownArrow);
    bool sideways = ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_RightArrow);
    bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter);

    if(statePage == 0) {
        ImGui::TextUnformatted("Salvări (săgeți, Enter; Esc închide)");
        ImGui::Separator();
        if(up) {
            slotSel = (slotSel - 1 + 5) % 5;
        }
        if(down) {
            slotSel = (slotSel + 1) % 5;
        }
        bool act = enter;
        for(int i = 0; i < 5; ++i) {
            ImGui::PushID(i);
            if(slotThumb[i]) {
                ImGui::Image((ImTextureID)(intptr_t)slotThumb[i], ImVec2(80, 72));
            } else {
                ImGui::Dummy(ImVec2(80, 72));
            }
            ImGui::SameLine();
            char lbl[96];
            if(slotUsed[i]) {
                std::snprintf(lbl, sizeof(lbl), "Salvare %d\n%s", i + 1, slotTime[i].c_str());
            } else {
                std::snprintf(lbl, sizeof(lbl), "Salvare %d\n(gol)", i + 1);
            }
            if(ImGui::Selectable(lbl, i == slotSel, 0, ImVec2(0, 72))) {
                slotSel = i;
                act = true;
            }
            ImGui::PopID();
        }
        if(act) {
            if(slotUsed[slotSel]) {
                statePage = 1;
                actionSel = 0;
            } else {
                statePage = 2;
                actionSel = 1;
                confirmYes = false;
            }
        } else if(escPressed) {
            closeStateMenu();
        }
    } else if(statePage == 1) {
        ImGui::Text("Salvare %d", slotSel + 1);
        ImGui::Separator();
        if(up) {
            actionSel = (actionSel + 2) % 3;
        }
        if(down) {
            actionSel = (actionSel + 1) % 3;
        }
        bool act = enter;
        if(ImGui::Selectable("Încarcă", actionSel == 0)) {
            actionSel = 0;
            act = true;
        }
        if(ImGui::Selectable("Suprascrie", actionSel == 1)) {
            actionSel = 1;
            act = true;
        }
        if(ImGui::Selectable("Șterge", actionSel == 2)) {
            actionSel = 2;
            act = true;
        }
        if(act) {
            statePage = 2;
            confirmYes = false;
        } else if(escPressed) {
            statePage = 0;
        }
    } else {
        ImGui::TextUnformatted("Ești sigur?");
        ImGui::Separator();
        if(up || down || sideways) {
            confirmYes = !confirmYes;
        }
        bool act = enter;
        if(ImGui::Selectable("Da", confirmYes)) {
            confirmYes = true;
            act = true;
        }
        if(ImGui::Selectable("Nu", !confirmYes)) {
            confirmYes = false;
            act = true;
        }
        if(act) {
            if(confirmYes && actionSel == 0) {
                StateOut backup;
                gb->saveState(backup);
                if(loadSlot(slotSel)) {
                    setToast("Joc încărcat din slotul " + std::to_string(slotSel + 1) + ".");
                } else {
                    gb->loadState(backup.buf.data(), backup.buf.size());
                    std::string dir = statesDir();
                    std::error_code ec;
                    std::filesystem::remove(dir + std::to_string(slotSel) + ".state", ec);
                    std::filesystem::remove(dir + std::to_string(slotSel) + ".bmp", ec);
                    scanSlots();
                    setToast("Salvare incompatibilă - eliminată.");
                }
                closeStateMenu();
            } else if(confirmYes && actionSel == 1) {
                bool ok = saveSlot(slotSel);
                setToast(ok ? ("Salvat în slotul " + std::to_string(slotSel + 1) + ".")
                         : std::string("Salvarea a eșuat."));
                scanSlots();
                if(ok && savingForAction) {
                    executePending();
                } else {
                    statePage = 0;
                }
            } else if(confirmYes && actionSel == 2) {
                std::string dir = statesDir();
                std::error_code ec;
                std::filesystem::remove(dir + std::to_string(slotSel) + ".state", ec);
                std::filesystem::remove(dir + std::to_string(slotSel) + ".bmp", ec);
                setToast("Slotul " + std::to_string(slotSel + 1) + " a fost șters.");
                scanSlots();
                statePage = 0;
            } else {
                statePage = 0;
            }
        } else if(escPressed) {
            statePage = 0;
        }
    }
    ImGui::End();
}

void Window::setToast(const std::string& msg) {
    toastMsg = msg;
    toastUntilNs = SDL_GetTicksNS() + 4000000000ULL;
}

void Window::drawToast() {
    if(toastMsg.empty() || SDL_GetTicksNS() >= toastUntilNs) {
        return;
    }
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(disp.x * 0.5f, disp.y - 16.0f), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    ImGui::SetNextWindowBgAlpha(0.85f);
    ImGui::Begin("##toast", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs
                 | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav
                 | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoMove);
    ImGui::TextUnformatted(toastMsg.c_str());
    ImGui::End();
}
