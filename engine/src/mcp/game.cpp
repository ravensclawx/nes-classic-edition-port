#include "mcp/game.h"

#include "emu/nes_core.h"

#include <libretro.h>
#include <stb_image_write.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace oc::mcp {

static uint16_t padMask(const Input& in, int p) {
    uint16_t m = 0;
    auto set = [&](unsigned id, bool on) { m |= (uint16_t)on << id; };
    float lx = in.axis(Axis::LX, p), ly = in.axis(Axis::LY, p);
    set(RETRO_DEVICE_ID_JOYPAD_A, in.down(Btn::A, p));
    set(RETRO_DEVICE_ID_JOYPAD_B, in.down(Btn::B, p) || in.down(Btn::X, p));
    set(RETRO_DEVICE_ID_JOYPAD_SELECT, in.down(Btn::Minus, p));
    set(RETRO_DEVICE_ID_JOYPAD_START, in.down(Btn::Plus, p));
    set(RETRO_DEVICE_ID_JOYPAD_UP, in.down(Btn::Up, p) || ly < -0.5f);
    set(RETRO_DEVICE_ID_JOYPAD_DOWN, in.down(Btn::Down, p) || ly > 0.5f);
    set(RETRO_DEVICE_ID_JOYPAD_LEFT, in.down(Btn::Left, p) || lx < -0.5f);
    set(RETRO_DEVICE_ID_JOYPAD_RIGHT, in.down(Btn::Right, p) || lx > 0.5f);
    return m;
}

// The game picture inside the 1280x720 canvas for a display mode.
static void layout(const std::string& mode, int srcW, int srcH, float& x, float& y, float& w, float& h) {
    if (mode == "pixel-perfect") {
        int s = std::max(1, (int)kCanvasH / srcH);
        w = (float)srcW * s;
        h = (float)srcH * s;
    } else {  // keep-aspect-ratio, crt-filter: 4:3, full height
        h = (float)kCanvasH;
        w = h * 4.0f / 3.0f;
    }
    x = (kCanvasW - w) / 2;
    y = (kCanvasH - h) / 2;
}

static void writeThumb(const std::string& path, const std::vector<uint8_t>& rgba, int w, int h) {
    stbi_write_png(path.c_str(), w, h, 4, rgba.data(), w * 4);
}

GameResult runGame(SDL_Window* window, Renderer& gfx, Input& input, Audio& audio, const Paths& paths,
                   const Title& title, const Command& cmd, const std::string& corePath) {
    GameResult res;
    std::error_code ec;
    fs::create_directories(paths.systemDir(), ec);
    // Mesen looks for the Famicom Disk System BIOS as disksys.rom.
    fs::path bios = fs::path(paths.rootfs) / "usr/share/kachikachi/fds_bios.bin";
    if (fs::exists(bios, ec) && !fs::exists(fs::path(paths.systemDir()) / "disksys.rom", ec))
    {
        std::ifstream in(bios, std::ios::binary);  // not fs::copy_file: Horizon lacks its syscalls
        std::ofstream out(fs::path(paths.systemDir()) / "disksys.rom", std::ios::binary);
        out << in.rdbuf();
    }

    NesCore core;
    if (!core.load(corePath, title.rom, paths.systemDir())) {
        res.returnCode = 1;
        return res;
    }
    const bool demo = cmd.type == "super-play";
    if (!demo && !cmd.sram.empty()) {
        fs::create_directories(fs::path(cmd.sram).parent_path(), ec);
        core.loadSram(cmd.sram);
    }
    if (cmd.type == "resume-game" && !cmd.stateIn.empty()) {
        if (!core.loadState(cmd.stateIn)) {
            std::fprintf(stderr, "[game] could not load suspend point %s\n", cmd.stateIn.c_str());
            res.returnCode = -3;
            return res;
        }
    }
    long playtime = 0;
    if (cmd.type == "resume-game") {
        std::ifstream t(cmd.stateIn + "_time.txt");
        if (t) t >> playtime;
    }

    TextureId screen = 0;
    unsigned texW = 0, texH = 0;
    const int ol = title.overscan[0], orr = title.overscan[1], ot = title.overscan[2], ob = title.overscan[3];

    audio.clearGameAudio();
    input.freeze();  // the A press that launched the game
    double acc = 0, played = 0, fadeIn = 0;
    Uint64 last = SDL_GetPerformanceCounter();
    const double freq = (double)SDL_GetPerformanceFrequency();
    double resetHeld = 0;
    bool done = false;
    std::vector<uint8_t> crop;  // reused every frame

    while (!done) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            input.handleEvent(e);
            if (e.type == SDL_QUIT) res.quit = done = true;
            if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_F11) {
                bool fs = SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN_DESKTOP;
                SDL_SetWindowFullscreen(window, fs ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
            }
        }
        input.poll();
        Uint64 now = SDL_GetPerformanceCounter();
        double dt = std::min(0.1, (now - last) / freq);
        last = now;
        if (input.fixedStep) dt = 1.0 / 60.0;
        if (input.scriptDone()) res.quit = done = true;

        // Reset: Home/Guide or F1 at once, Select+Start held for a second.
        bool selStart = input.down(Btn::Minus) && input.down(Btn::Plus);
        resetHeld = selStart ? resetHeld + dt : 0;
        bool reset = input.pressed(Btn::Home) || resetHeld > 1.0;
        if (demo) {
            // Attract mode: any button ends it (the game's own demo plays meanwhile).
            for (int b = 0; b < (int)Btn::Count; ++b)
                if (input.pressed((Btn)b)) reset = true;
            if (played > 90) reset = true;
        }
        if (reset || done) break;

        for (int p = 0; p < 2; ++p) core.setButtons(p, demo ? 0 : padMask(input, p));
        acc += dt;
        int frames = 0;
        const double step = 1.0 / core.fps();
        while (acc >= step && frames < 4) {
            core.runFrame();
            auto& a = core.audio();
            // Keep latency bounded: drop audio if the queue runs long.
            if (audio.gameQueued() < 48000 / 8) audio.pushGameAudio(a.data(), a.size() / 2, core.sampleRate());
            acc -= step;
            played += step;
            ++frames;
        }
        if (acc > step * 4) acc = 0;
        fadeIn += dt;

        // Upload the visible (overscan-cropped) picture.
        int w = (int)core.width() - ol - orr, h = (int)core.height() - ot - ob;
        if (w <= 0 || h <= 0) w = core.width(), h = core.height();
        if (!screen || texW != (unsigned)w || texH != (unsigned)h) {
            if (screen) gfx.destroyTexture(screen);
            screen = gfx.createDynamicTexture(w, h, true);
            texW = w, texH = h;
        }
        crop.resize((size_t)w * h * 4);
        const auto& fb = core.frame();
        for (int y = 0; y < h; ++y)
            std::copy_n(&fb[((size_t)(y + ot) * core.width() + ol) * 4], (size_t)w * 4, &crop[(size_t)y * w * 4]);
        gfx.updateTexture(screen, crop.data());

        gfx.beginFrame({0, 0, 0, 1});
        float x, y, dw, dh;
        layout(cmd.displayMode, w, h, x, y, dw, dh);
        float alpha = (float)std::clamp(fadeIn / 0.3, 0.0, 1.0);
        gfx.drawRect(screen, x, y, dw, dh, {1, 1, 1, alpha});
        if (cmd.displayMode == "crt-filter") {
            // Scanlines: darken every other source line.
            float line = dh / h;
            for (int i = 0; i < h; ++i)
                gfx.drawRect(0, x, y + i * line + line * 0.5f, dw, line * 0.5f, {0, 0, 0, 0.28f * alpha});
        }
        gfx.endFrame();
    }

    if (!demo) {
        core.saveSram(cmd.sram);
        // The suspend point the menu shows as the floating card.
        if (!cmd.stateOut.empty()) {
            fs::create_directories(fs::path(cmd.stateOut).parent_path(), ec);
            if (core.saveState(cmd.stateOut)) {
                int w = (int)core.width() - ol - orr, h = (int)core.height() - ot - ob;
                std::vector<uint8_t> crop((size_t)w * h * 4);
                const auto& fb = core.frame();
                for (int y = 0; y < h; ++y)
                    std::copy_n(&fb[((size_t)(y + ot) * core.width() + ol) * 4], (size_t)w * 4,
                                &crop[(size_t)y * w * 4]);
                writeThumb(cmd.stateOut + ".png", crop, w, h);
                std::ofstream(cmd.stateOut + "_time.txt") << (long)(playtime + played);
            }
        }
    }
    if (screen) gfx.destroyTexture(screen);
    audio.clearGameAudio();
    input.freeze();
    return res;
}

}  // namespace oc::mcp
