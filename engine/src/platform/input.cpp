#include "platform/input.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace oc {

static const char* kBtnNames[] = {"a", "b", "x", "y", "l", "r", "zl", "zr", "plus", "minus",
                                  "home", "up", "down", "left", "right", "lstick", "rstick"};
static const char* kAxisNames[] = {"lx", "ly", "rx", "ry", "lt", "rt"};
static_assert(sizeof(kBtnNames) / sizeof(*kBtnNames) == (size_t)Btn::Count);

const char* btnName(Btn b) { return kBtnNames[(int)b]; }

bool btnFromName(const char* s, Btn& out) {
    for (int i = 0; i < (int)Btn::Count; ++i)
        if (std::strcmp(s, kBtnNames[i]) == 0) {
            out = (Btn)i;
            return true;
        }
    return false;
}

bool axisFromName(const char* s, Axis& out) {
    for (int i = 0; i < (int)Axis::Count; ++i)
        if (std::strcmp(s, kAxisNames[i]) == 0) {
            out = (Axis)i;
            return true;
        }
    return false;
}

void Input::handleEvent(const SDL_Event& e) {
    if (e.type == SDL_CONTROLLERDEVICEADDED) {
        for (int p = 0; p < kMaxPlayers; ++p) {
            if (pads_[p]) continue;
            pads_[p] = SDL_GameControllerOpen(e.cdevice.which);
            if (pads_[p]) {
                SDL_GameControllerSetPlayerIndex(pads_[p], p);
                std::printf("[input] player %d: %s\n", p + 1, SDL_GameControllerName(pads_[p]));
            }
            break;
        }
    } else if (e.type == SDL_CONTROLLERDEVICEREMOVED) {
        for (int p = 0; p < kMaxPlayers; ++p)
            if (pads_[p] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads_[p])) == e.cdevice.which) {
                std::printf("[input] player %d disconnected\n", p + 1);
                SDL_GameControllerClose(pads_[p]);
                pads_[p] = nullptr;
            }
    }
}

static float stick(Sint16 v) {
    float f = v / 32767.0f;
    const float dz = 0.2f;
    if (std::fabs(f) < dz) return 0;
    return (f - std::copysign(dz, f)) / (1 - dz);
}

void Input::poll() {
    prev_ = cur_;
    prevAxes_ = axes_;
    cur_ = {};
    for (auto& a : axes_) a.fill(0);

    for (int p = 0; p < kMaxPlayers; ++p) {
        SDL_GameController* g = pads_[p];
        if (!g) continue;
        uint32_t s = 0;
        auto set = [&](Btn b, bool on) { s |= (uint32_t)on << (int)b; };
        set(Btn::A, SDL_GameControllerGetButton(g, SDL_CONTROLLER_BUTTON_A));
        set(Btn::B, SDL_GameControllerGetButton(g, SDL_CONTROLLER_BUTTON_B));
        set(Btn::X, SDL_GameControllerGetButton(g, SDL_CONTROLLER_BUTTON_X));
        set(Btn::Y, SDL_GameControllerGetButton(g, SDL_CONTROLLER_BUTTON_Y));
        set(Btn::L, SDL_GameControllerGetButton(g, SDL_CONTROLLER_BUTTON_LEFTSHOULDER));
        set(Btn::R, SDL_GameControllerGetButton(g, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER));
        set(Btn::Plus, SDL_GameControllerGetButton(g, SDL_CONTROLLER_BUTTON_START));
        set(Btn::Minus, SDL_GameControllerGetButton(g, SDL_CONTROLLER_BUTTON_BACK));
        set(Btn::Home, SDL_GameControllerGetButton(g, SDL_CONTROLLER_BUTTON_GUIDE));
        set(Btn::Up, SDL_GameControllerGetButton(g, SDL_CONTROLLER_BUTTON_DPAD_UP));
        set(Btn::Down, SDL_GameControllerGetButton(g, SDL_CONTROLLER_BUTTON_DPAD_DOWN));
        set(Btn::Left, SDL_GameControllerGetButton(g, SDL_CONTROLLER_BUTTON_DPAD_LEFT));
        set(Btn::Right, SDL_GameControllerGetButton(g, SDL_CONTROLLER_BUTTON_DPAD_RIGHT));
        set(Btn::LStick, SDL_GameControllerGetButton(g, SDL_CONTROLLER_BUTTON_LEFTSTICK));
        set(Btn::RStick, SDL_GameControllerGetButton(g, SDL_CONTROLLER_BUTTON_RIGHTSTICK));
        auto& ax = axes_[p];
        ax[(int)Axis::LX] = stick(SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_LEFTX));
        ax[(int)Axis::LY] = stick(SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_LEFTY));
        ax[(int)Axis::RX] = stick(SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_RIGHTX));
        ax[(int)Axis::RY] = stick(SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_RIGHTY));
        ax[(int)Axis::LT] = SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_TRIGGERLEFT) / 32767.0f;
        ax[(int)Axis::RT] = SDL_GameControllerGetAxis(g, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) / 32767.0f;
        set(Btn::ZL, ax[(int)Axis::LT] > 0.5f);
        set(Btn::ZR, ax[(int)Axis::RT] > 0.5f);
        cur_[p] = s;
    }

    // Keyboard drives player 1 alongside the first pad.
    const Uint8* k = SDL_GetKeyboardState(nullptr);
    uint32_t& s = cur_[0];
    auto key = [&](Btn b, bool on) { s |= (uint32_t)on << (int)b; };
    key(Btn::A, k[SDL_SCANCODE_RETURN] || k[SDL_SCANCODE_Z]);
    key(Btn::B, k[SDL_SCANCODE_BACKSPACE] || k[SDL_SCANCODE_X]);
    key(Btn::X, k[SDL_SCANCODE_C]);
    key(Btn::Y, k[SDL_SCANCODE_V]);
    key(Btn::L, k[SDL_SCANCODE_Q]);
    key(Btn::R, k[SDL_SCANCODE_E]);
    key(Btn::ZL, k[SDL_SCANCODE_1]);
    key(Btn::ZR, k[SDL_SCANCODE_3]);
    key(Btn::Plus, k[SDL_SCANCODE_ESCAPE]);
    key(Btn::Minus, k[SDL_SCANCODE_TAB]);
    key(Btn::Home, k[SDL_SCANCODE_F1]);
    key(Btn::Up, k[SDL_SCANCODE_UP]);
    key(Btn::Down, k[SDL_SCANCODE_DOWN]);
    key(Btn::Left, k[SDL_SCANCODE_LEFT]);
    key(Btn::Right, k[SDL_SCANCODE_RIGHT]);

    cur_[0] |= injected_;
    for (auto& p : script_)
        if (scriptFrame_ >= p.frame && scriptFrame_ < p.frame + p.len) cur_[0] |= 1u << (int)p.btn;
    ++scriptFrame_;
    for (int p = 0; p < kMaxPlayers; ++p) {
        raw_[p] = cur_[p];
        frozen_[p] &= raw_[p];
        cur_[p] &= ~frozen_[p];
    }
}

float Input::axisPrev(Axis a, int player) const {
    if (player < 0 || player >= kMaxPlayers) return 0;
    return prevAxes_[player][(int)a];
}

float Input::axis(Axis a, int player) const {
    if (player < 0 || player >= kMaxPlayers) return 0;
    return axes_[player][(int)a];
}

const char* Input::padName(int player) const {
    if (player < 0 || player >= kMaxPlayers || !pads_[player]) return nullptr;
    return SDL_GameControllerName(pads_[player]);
}

void Input::rumble(int player, uint16_t strong, uint16_t weak) {
    if (player < 0 || player >= kMaxPlayers || !pads_[player]) return;
    SDL_GameControllerRumble(pads_[player], strong, weak, strong || weak ? 500 : 0);
}

void Input::shutdown() {
    for (auto& p : pads_)
        if (p) SDL_GameControllerClose(p), p = nullptr;
}

}  // namespace oc
