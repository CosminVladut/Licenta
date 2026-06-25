#pragma once

#include <memory>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

#include "common.h"
#include "core/gameboy.h"

struct ImGuiContext;

class Window {
public:
    bool init(const char* title);
    bool loadRom(const std::string& path);
    void closeRom();
    void startDebug();
    void run();
    ~Window();

private:
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;
    SDL_Window* dbgWindow = nullptr;
    SDL_Renderer* dbgRenderer = nullptr;
    SDL_Texture* tileTex = nullptr;
    SDL_Texture* oamTex = nullptr;
    SDL_Window* helpWindow = nullptr;
    SDL_Renderer* helpRenderer = nullptr;
    SDL_AudioStream* audioStream = nullptr;

    ImGuiContext* mainCtx = nullptr;
    ImGuiContext* dbgCtx = nullptr;
    ImGuiContext* helpCtx = nullptr;
    SDL_WindowID mainId = 0;
    SDL_WindowID dbgId = 0;
    SDL_WindowID helpId = 0;

    std::unique_ptr<GameBoy> gb;
    std::string romPath;

    bool running = true;
    bool paused = false;
    bool showDebugWindow = false;
    bool showHelp = false;
    bool showPerf = false;

    std::string pendingRom;
    bool hasPending = false;
    std::vector<std::string> recentRoms;
    i32 recentSel = 0;
    i32 deleteIdx = -1;
    bool deleteRequested = false;
    bool deleteConfirm = false;

    bool stateMenuOpen = false;
    i32 slotSel = 0;
    i32 statePage = 0;
    i32 actionSel = 0;
    bool confirmYes = false;
    bool slotUsed[5] = {};
    std::string slotTime[5];
    SDL_Texture* slotThumb[5] = {};

    std::string toastMsg;
    u64 toastUntilNs = 0;

    float menuBarHeight = 0.0f;
    bool scrollMem = false;
    u32 frameIndex = 0;

    u64 lastPerfNs = 0;
    i64 lastCpuClock = 0;
    u32 lastPerfFrame = 0;
    std::string perfText;

    std::vector<u16> memSearchHits;
    i32 memSearchIdx = 0;
    bool memFocusValue = false;
    bool memSearchMode = false;

    enum class Pending { None, Close, Open, Quit };
    Pending actionPending = Pending::None;
    std::string actionRom;
    bool askSave = false;
    bool savingForAction = false;
    bool savePromptYes = true;

    void loadFontIntoCurrentContext();
    void setDebugVisible(bool visible);
    void setHelpVisible(bool visible);
    void layoutSideWindows();
    void pollEvents();
    void pushAudio(std::vector<i16>& samples);
    void updatePerf();
    void updateTileTexture();
    void updateOamTexture();
    void drawStartScreen();
    std::string statesDir() const;
    void scanSlots();
    void openStateMenu();
    void closeStateMenu();
    bool saveSlot(i32 n);
    bool loadSlot(i32 n);
    void drawStateMenu(bool escPressed);
    void drawSavePrompt();
    void requestClose();
    void requestOpen(const std::string& path);
    void requestQuit();
    void executePending();
    void setToast(const std::string& msg);
    void drawToast();
    void loadRecent();
    void saveRecent();
    void addRecent(const std::string& path);
    void renderGameWindow();
    void drawMenuBar();
    void drawPerfOverlay();
    void drawDebugWindow();
    void drawHelp();
    void openRomDialog();
    static void SDLCALL onFilePicked(void* userdata, const char* const* filelist, int filter);
};
