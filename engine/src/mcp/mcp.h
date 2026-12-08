#pragma once
// Our stand-in for clover-mcp, the NES Classic's master control program.
// The menu and the games never run at the same time: MCP writes menu.lua
// (titles_list and a few globals) and starts the menu; the menu writes a
// command file and exits; MCP runs the game it asked for, then starts the
// menu again with the result.
#include <string>
#include <vector>

namespace oc::mcp {

struct Paths {
    std::string rootfs;       // extracted firmware root (has usr/share/clover-ui)
    std::string data;         // ~/.local/share/clover-nes
    std::string bootapp() const { return rootfs + "/usr/share/clover-ui"; }
    std::string gamesFolder() const { return rootfs + "/usr/share/games/nes/kachikachi"; }
    std::string persistent() const { return data + "/profiles/0/"; }  // trailing slash: scripts append
    std::string volatileDir() const { return data + "/volatile/"; }
    std::string commandFile() const { return data + "/command"; }
    std::string languageFile() const { return data + "/profiles/0/lang.txt"; }
    std::string shutdownFile() const { return data + "/profiles/0/shutdown.txt"; }
    std::string menuLua() const { return data + "/menu.lua"; }
    std::string uiSaves() const { return data + "/profiles/0/ui"; }
    std::string systemDir() const { return data + "/system"; }
};

struct Title {
    std::string code, name, dir, rom;
    int players = 1, simultaneous = 0, saveCount = 0, testId = 0;
    std::string releaseDate, sortTitle, sortPublisher, copyright;
    int overscan[4] = {0, 0, 0, 0};  // left, right, top, bottom (from --guest-overscan-dimensions)
};

std::vector<Title> scanGames(const Paths& p);

struct MenuState {
    std::string previousCommand;   // "" on a fresh start
    int returnCode = 0;            // TITLE_RETURN_CODE
    std::string focusTitle;        // FOCUS_TITLE
    std::string lastShutdownReason = "normal";
};

// Writes menu.lua for the next menu run.
bool writeMenuLua(const Paths& p, const std::vector<Title>& titles, const MenuState& st);

struct Command {
    std::string type;          // start-game | resume-game | super-play | factory-reset | "" (quit)
    std::string code;
    std::string displayMode = "keep-aspect-ratio";
    bool dimming = false;
    std::string stateIn;       // resume: state to load; super-play: .state
    std::string stateOut;      // where the suspend point goes on reset (volatile 0.state)
    std::string inputs;        // super-play: .inputs
    std::string sram;
};

// Reads and removes the command file.
Command readCommand(const Paths& p);

// Locale saved by the menu ("en_USA"): language and PLATFORM_REGION_*.
void readLanguage(const Paths& p, std::string& language, int& region);

}  // namespace oc::mcp
