#include "mcp/mcp.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

namespace fs = std::filesystem;

namespace oc::mcp {

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// "[Section]" / "key=value" -> "Section.key" -> value
static std::map<std::string, std::string> readDesktop(const std::string& path) {
    std::map<std::string, std::string> out;
    std::ifstream f(path);
    std::string line, section;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        if (line.front() == '[' && line.back() == ']') {
            section = line.substr(1, line.size() - 2);
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        out[section + "." + trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
    }
    return out;
}

static int toInt(const std::string& s, int def = 0) {
    try {
        return std::stoi(s);
    } catch (...) {
        return def;
    }
}

std::vector<Title> scanGames(const Paths& p) {
    std::vector<Title> out;
    std::error_code ec;
    for (fs::directory_iterator it(p.gamesFolder(), ec), end; !ec && it != end; it.increment(ec)) {
        const fs::directory_entry& e = *it;
        if (std::error_code e2; !e.is_directory(e2)) continue;
        std::string code = e.path().filename().string();
        fs::path desktop = e.path() / (code + ".desktop");
        if (std::error_code e; !fs::exists(desktop, e)) continue;
        auto d = readDesktop(desktop.string());
        Title t;
        t.code = d.count("X-CLOVER Game.Code") ? d["X-CLOVER Game.Code"] : code;
        t.name = d["Desktop Entry.Name"];
        t.dir = e.path().string();
        t.rom = (e.path() / (code + ".nes")).string();
        t.players = toInt(d["X-CLOVER Game.Players"], 1);
        t.simultaneous = toInt(d["X-CLOVER Game.Simultaneous"], 0);
        t.saveCount = toInt(d["X-CLOVER Game.SaveCount"], 0);
        t.testId = toInt(d["X-CLOVER Game.TestID"], 0);
        t.releaseDate = d.count("X-CLOVER Game.ReleaseDate") ? d["X-CLOVER Game.ReleaseDate"] : "1970/01/01";
        t.sortTitle = d["X-CLOVER Game.SortRawTitle"];
        t.sortPublisher = d.count("X-CLOVER Game.SortRawPublisher") ? d["X-CLOVER Game.SortRawPublisher"] : "Nintendo";
        t.copyright = d["X-CLOVER Game.Copyright"];
        std::string exec = d["Desktop Entry.Exec"];
        if (size_t o = exec.find("--guest-overscan-dimensions "); o != std::string::npos) {
            std::istringstream ss(exec.substr(o + 28));
            std::string v;
            for (int i = 0; i < 4 && std::getline(ss, v, i < 3 ? ',' : ' '); ++i) t.overscan[i] = toInt(v);
        }
        if (std::error_code e; !fs::exists(t.rom, e) || code.find("PRODUCTION") != std::string::npos) continue;
        out.push_back(std::move(t));
    }
    std::sort(out.begin(), out.end(), [](const Title& a, const Title& b) { return a.code < b.code; });
    return out;
}

// Lua single-quoted string literal.
static std::string q(const std::string& s) {
    std::string o = "'";
    for (char c : s) {
        if (c == '\\' || c == '\'') o += '\\';
        if (c == '\n') {
            o += "\\n";
            continue;
        }
        o += c;
    }
    return o + "'";
}

static std::vector<std::string> listFiles(const fs::path& dir, const std::string& ext) {
    std::vector<std::string> v;
    std::error_code ec;
    // Non-throwing forms throughout: Horizon's stat can fail in odd ways.
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e2;
        if (it->is_regular_file(e2) && it->path().extension() == ext) v.push_back(it->path().string());
    }
    std::sort(v.begin(), v.end());
    return v;
}

static std::string savesLua(const fs::path& dir) {
    std::string s = "{";
    for (auto& f : listFiles(dir, ".state")) {
        std::string stem = f.substr(0, f.size() - 6);
        long playtime = 0;
        std::ifstream t(f + "_time.txt");
        if (t) t >> playtime;
        s += "{filename=" + q(f) + ",thumbnail=" + q(f + ".png") + ",playtime_file=" + q(f + "_time.txt") +
             ",playtime=" + std::to_string(playtime) + "},";
    }
    return s + "}";
}

bool writeMenuLua(const Paths& p, const std::vector<Title>& titles, const MenuState& st) {
    std::error_code ec;
    fs::create_directories(p.persistent(), ec);
    fs::create_directories(p.volatileDir(), ec);
    std::ostringstream o;
    o << "titles_list = {\n";
    for (const Title& t : titles) {
        fs::path dir = t.dir;
        o << "  [" << q(t.code) << "] = {\n";
        o << "    game_code=" << q(t.code) << ", title=" << q("MSG_" + t.code) << ", players=" << t.players
          << ", simultaneous=" << t.simultaneous << ", release_date=" << q(t.releaseDate)
          << ", save_count=" << t.saveCount << ",\n";
        o << "    raw_title=" << q(t.name) << ", debug_title=" << q(t.name + " - " + t.code)
          << ", sort_raw_title=" << q(t.sortTitle) << ", sort_raw_publisher=" << q(t.sortPublisher) << ",\n";
        o << "    copyright=" << q(t.copyright) << ",\n";
        o << "    thumbnail=" << q((dir / (t.code + ".png")).string()) << ",\n";
        o << "    sram_file=" << q(p.persistent() + t.code + "/save.sram") << ",\n";
        o << "    pixel_images={";
        for (auto& f : listFiles(dir / "pixelart", ".png")) o << q(f) << ",";
        o << "},\n    autoplay={";
        for (auto& f : listFiles(dir / "autoplay", ".inputs")) o << q(f) << ",";
        o << "},\n    superplay={";
        for (auto& f : listFiles(dir / "superplay", ".inputs")) o << q(f) << ",";
        o << "},\n";
        o << "    persistent_saves=" << savesLua(p.persistent() + t.code) << ",\n";
        o << "    volatile_saves=" << savesLua(p.volatileDir() + t.code) << ",\n";
        o << "  },\n";
    }
    o << "}\n";
    long shutdown = 0;
    if (std::ifstream sf(p.shutdownFile()); sf) sf >> shutdown;
    o << "MCP_SHARED_FILE = " << q(p.commandFile()) << "\n";
    o << "LANGUAGE_FILE = " << q(p.languageFile()) << "\n";
    o << "FOCUS_TITLE = " << q(st.focusTitle) << "\n";
    o << "TITLE_RETURN_CODE=" << st.returnCode << "\n";
    o << "TITLE_FONT_FILE=" << q(p.gamesFolder() + "/title.fnt") << "\n";
    o << "COPYRIGHT_FONT_FILE=" << q(p.gamesFolder() + "/copyright.fnt") << "\n";
    o << "LAST_SHUTDOWN_REASON=" << q(st.lastShutdownReason) << "\n";
    o << "AUTO_SHUTDOWN_TIMER=" << shutdown << "\n";
    o << "PREVIOUS_COMMAND=" << q(st.previousCommand) << "\n";
    std::ofstream f(p.menuLua());
    f << o.str();
    return (bool)f;
}

Command readCommand(const Paths& p) {
    Command c;
    std::ifstream f(p.commandFile());
    if (!f) return c;
    std::vector<std::string> lines;
    for (std::string l; std::getline(f, l);) lines.push_back(trim(l));
    f.close();
    std::error_code ec;
    fs::remove(p.commandFile(), ec);
    auto at = [&](size_t i) { return i < lines.size() ? lines[i] : std::string(); };
    c.type = at(0);
    // start-game / resume-game / super-play: code, display mode, dimming, paths...
    if (c.type == "start-game" || c.type == "resume-game" || c.type == "super-play") {
        c.code = at(1);
        c.displayMode = at(2).empty() ? "keep-aspect-ratio" : at(2);
        c.dimming = at(3) == "dimming-on";
        if (c.type == "start-game") {
            c.stateOut = at(4);
            c.sram = at(5);
        } else if (c.type == "resume-game") {
            c.stateIn = at(4);
            c.stateOut = at(5);
            c.sram = at(6);
        } else {
            c.stateIn = at(4);
            c.inputs = at(5);
        }
    }
    return c;
}

void readLanguage(const Paths& p, std::string& language, int& region) {
    std::ifstream f(p.languageFile());
    std::string s;
    if (!f || !(f >> s)) return;
    size_t us = s.find('_');
    if (us == std::string::npos) return;
    language = s.substr(0, us);
    std::string r = s.substr(us + 1);
    region = r == "EUR" ? 2 : r == "JPN" ? 4 : 1;
}

}  // namespace oc::mcp
