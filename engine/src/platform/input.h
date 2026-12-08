#pragma once
#include <SDL.h>

#include <array>
#include <cstdint>
#include <vector>

namespace oc {

// Logical buttons. Names follow the face labels the player sees: on an Xbox pad
// "a" is the bottom button (Xbox A). Confirm = a, back = b.
enum class Btn : uint8_t {
    A, B, X, Y, L, R, ZL, ZR, Plus, Minus, Home,
    Up, Down, Left, Right, LStick, RStick,
    Count
};
enum class Axis : uint8_t { LX, LY, RX, RY, LT, RT, Count };

constexpr int kMaxPlayers = 4;

const char* btnName(Btn b);
bool btnFromName(const char* s, Btn& out);
bool axisFromName(const char* s, Axis& out);

class Input {
public:
    void handleEvent(const SDL_Event& e);
    void poll();  // call once per frame after events

    bool down(Btn b, int player = 0) const { return bit(cur_, b, player); }
    bool prevDown(Btn b, int player = 0) const { return bit(prev_, b, player); }
    float axisPrev(Axis a, int player = 0) const;
    // Ignore buttons held right now until they are released.
    void freeze() { for (int p = 0; p < kMaxPlayers; ++p) frozen_[p] |= raw_[p]; }
    bool pressed(Btn b, int player = 0) const { return bit(cur_, b, player) && !bit(prev_, b, player); }
    bool released(Btn b, int player = 0) const { return !bit(cur_, b, player) && bit(prev_, b, player); }
    float axis(Axis a, int player = 0) const;
    bool connected(int player) const { return pads_[player] != nullptr || player == 0; }
    const char* padName(int player) const;
    // Motor strengths 0..65535; a running game sets them every frame it rumbles.
    void rumble(int player, uint16_t strong, uint16_t weak);
    void shutdown();
    // Scripted input for headless tests: held for player 1 until cleared.
    void setInjected(uint32_t mask) { injected_ = mask; }
    // Recording: a timeline of presses (player 1) counted in polled frames,
    // across the menu and games alike; time runs at a fixed 60 fps.
    struct ScriptPress {
        long frame, len;
        Btn btn;
    };
    void setScript(std::vector<ScriptPress> s, long end) { script_ = std::move(s), scriptEnd_ = end, fixedStep = true; }
    bool scriptDone() const { return scriptEnd_ >= 0 && scriptFrame_ >= scriptEnd_; }
    bool fixedStep = false;

private:
    static bool bit(const std::array<uint32_t, kMaxPlayers>& s, Btn b, int p) {
        return p >= 0 && p < kMaxPlayers && (s[p] >> (int)b & 1u);
    }
    std::array<SDL_GameController*, kMaxPlayers> pads_{};
    std::array<uint32_t, kMaxPlayers> cur_{}, prev_{}, raw_{}, frozen_{};
    uint32_t injected_ = 0;
    std::vector<ScriptPress> script_;
    long scriptFrame_ = 0, scriptEnd_ = -1;
    std::array<std::array<float, (int)Axis::Count>, kMaxPlayers> axes_{}, prevAxes_{};
};

}  // namespace oc
