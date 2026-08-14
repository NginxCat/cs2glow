// cs2glow - external glow esp + bhop, no injector
// Offsets: a2x/cs2-dumper, 2026-08-14 - re-dump + sync offsets.hpp after updates

#include <windows.h>
#include <tlhelp32.h>

#ifndef PROCESS_SYNCHRONIZE
#define PROCESS_SYNCHRONIZE 0x00100000
#endif

#include <atomic>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>

#include "offsets.hpp"

#pragma comment(lib, "winmm.lib")

namespace {

// settings

struct Settings {
    bool  enemyEnabled = true;
    int   enemyColor[3] = { 255, 0, 0 };
    bool  teamEnabled  = false;
    int   teamColor[3] = { 0, 255, 0 };
    float alpha        = 0.6f;
    bool  bhopEnabled  = false;
};

constexpr char  kConfigFile[] = "config.cfg";
constexpr int   kMaxPlayers   = 64;
constexpr int   kTickMs       = 1;
constexpr int   kRetryMs      = 1000;

std::atomic<bool> gQuit       = false;
uintptr_t         gClientBase = 0;
std::mutex        gPrintLock;

int ClampInt(int v, int lo, int hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

// memory access

class Memory {
public:
    bool Attach(const wchar_t* proc) {
        if (hProcess) return true;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) return false;
        DWORD found = 0;
        PROCESSENTRY32W e{};
        e.dwSize = sizeof(e);
        if (Process32FirstW(snap, &e)) {
            do {
                if (!_wcsicmp(proc, e.szExeFile)) { found = e.th32ProcessID; break; }
            } while (Process32NextW(snap, &e));
        }
        CloseHandle(snap);
        if (!found) return false;

        hProcess = OpenProcess(PROCESS_VM_READ | PROCESS_VM_WRITE | PROCESS_VM_OPERATION |
                                   PROCESS_QUERY_INFORMATION | PROCESS_SYNCHRONIZE,
                               FALSE, found);
        if (!hProcess) return false;
        pid = found;
        return true;
    }

    void Detach() {
        if (hProcess) CloseHandle(hProcess);
        hProcess = nullptr;
        pid = 0;
    }

    bool IsAlive() const {
        return hProcess && WaitForSingleObject(hProcess, 0) == WAIT_TIMEOUT;
    }

    DWORD Pid() const { return pid; }

    uintptr_t ModuleBase(const wchar_t* name) const {
        if (!hProcess) return 0;
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
        if (snap == INVALID_HANDLE_VALUE) return 0;
        uintptr_t base = 0;
        MODULEENTRY32W m{};
        m.dwSize = sizeof(m);
        if (Module32FirstW(snap, &m)) {
            do {
                if (!_wcsicmp(name, m.szModule)) { base = (uintptr_t)m.modBaseAddr; break; }
            } while (Module32NextW(snap, &m));
        }
        CloseHandle(snap);
        return base;
    }

    template <typename T>
    T Read(uintptr_t addr) const {
        T value{};
        SIZE_T got = 0;
        ReadProcessMemory(hProcess, (LPCVOID)addr, &value, sizeof(T), &got);
        return value;
    }

    template <typename T>
    bool Write(uintptr_t addr, const T& value) const {
        SIZE_T wrote = 0;
        return WriteProcessMemory(hProcess, (LPVOID)addr, &value, sizeof(T), &wrote) && wrote == sizeof(T);
    }

private:
    HANDLE hProcess = nullptr;
    DWORD  pid      = 0;
};

bool SaveConfig(const Settings& cfg) {
    std::ofstream file(kConfigFile);
    if (!file.is_open()) return false;
    file << "# cs2glow config\n# colors are R G B, 0-255 per channel\n\n"
         << "enemy_enabled = " << (cfg.enemyEnabled ? 1 : 0) << "\n"
         << "enemy_color = " << cfg.enemyColor[0] << " " << cfg.enemyColor[1] << " " << cfg.enemyColor[2] << "\n\n"
         << "team_enabled = " << (cfg.teamEnabled ? 1 : 0) << "\n"
         << "team_color = " << cfg.teamColor[0] << " " << cfg.teamColor[1] << " " << cfg.teamColor[2] << "\n\n"
         << "alpha = " << cfg.alpha << "\n"
         << "bhop_enabled = " << (cfg.bhopEnabled ? 1 : 0) << "\n";
    return true;
}

std::string Trim(const std::string& str) {
    size_t a = str.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = str.find_last_not_of(" \t\r\n");
    return str.substr(a, b - a + 1);
}

bool LoadConfig(Settings& cfg) {
    std::ifstream file(kConfigFile);
    if (!file.is_open()) return false;

    std::string line;
    while (std::getline(file, line)) {
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = Trim(line.substr(0, eq));
        std::string val = Trim(line.substr(eq + 1));
        if (key.empty() || val.empty()) continue;

        if (key == "enemy_enabled") cfg.enemyEnabled = val == "1";
        else if (key == "team_enabled") cfg.teamEnabled = val == "1";
        else if (key == "bhop_enabled") cfg.bhopEnabled = val == "1";
        else if (key == "enemy_color" || key == "team_color") {
            int* target = (key == "enemy_color") ? cfg.enemyColor : cfg.teamColor;
            std::istringstream iss(val);
            iss >> target[0] >> target[1] >> target[2];
        } else if (key == "alpha") {
            cfg.alpha = std::stof(val);
        }
    }
    return true;
}

// entity helpers

// buckets: *(list + 0x10 + 8*(idx>>9)) + 0x70*(idx&0x1FF)
uintptr_t GetEntity(const Memory& mem, uintptr_t entityList, int index) {
    if (!entityList || index < 0) return 0;
    uintptr_t bucket = mem.Read<uintptr_t>(entityList + 0x10 + 8 * (index >> 9));
    if (!bucket) return 0;
    return mem.Read<uintptr_t>(bucket + 0x70 * (index & 0x1FF));
}

uintptr_t PawnFromController(const Memory& mem, uintptr_t entityList, uintptr_t controller) {
    uint32_t handle = mem.Read<uint32_t>(controller + offsets::ccs_player_controller::m_hPlayerPawn);
    if (!handle || handle == 0xFFFFFFFF) return 0;
    return GetEntity(mem, entityList, handle & 0x7FFF);
}

// glow

uint32_t PackColor(int r, int g, int b, int a) {
    return (uint32_t)ClampInt(r, 0, 255) | ((uint32_t)ClampInt(g, 0, 255) << 8) |
           ((uint32_t)ClampInt(b, 0, 255) << 16) | ((uint32_t)ClampInt(a, 0, 255) << 24);
}

// write strategy, switchable: 0=on-change 1=always 2=+m_fGlowColor
int gGlowMode = 1;

void ApplyGlow(const Memory& mem, uintptr_t pawn, const int rgb[3], float alpha) {
    uintptr_t glow = pawn + offsets::ccs_player_pawn_base::m_Glow;

    int type = mem.Read<int>(glow + offsets::c_glow_property::m_iGlowType);
    if (type != 3)
        mem.Write<int>(glow + offsets::c_glow_property::m_iGlowType, 3);

    uint32_t color = PackColor(rgb[0], rgb[1], rgb[2], (int)(alpha * 255.0f));

    if (gGlowMode >= 1) {
        mem.Write<uint32_t>(glow + offsets::c_glow_property::m_glowColorOverride, color);
        mem.Write<bool>(glow + offsets::c_glow_property::m_bGlowing, true);
        if (gGlowMode >= 2) {
            float rgbv[3] = { rgb[0] / 255.0f, rgb[1] / 255.0f, rgb[2] / 255.0f };
            mem.Write(glow + offsets::c_glow_property::m_fGlowColor, rgbv);
        }
    } else {
        uint32_t cur = mem.Read<uint32_t>(glow + offsets::c_glow_property::m_glowColorOverride);
        if (cur != color)
            mem.Write<uint32_t>(glow + offsets::c_glow_property::m_glowColorOverride, color);
        bool on = mem.Read<bool>(glow + offsets::c_glow_property::m_bGlowing);
        if (!on)
            mem.Write<bool>(glow + offsets::c_glow_property::m_bGlowing, true);
    }
}

void KillGlow(const Memory& mem, uintptr_t pawn) {
    mem.Write<bool>(pawn + offsets::ccs_player_pawn_base::m_Glow +
                        offsets::c_glow_property::m_bGlowing,
                    false);
}

// tracks if we left a glow on - kill only on transitions
struct SlotGlow {
    bool applied = false;
};
SlotGlow g_slotGlow[kMaxPlayers + 1];

void GlowTick(const Memory& mem, const Settings& cfg) {
    uintptr_t entityList = mem.Read<uintptr_t>(gClientBase + offsets::client_dll::dwEntityList);
    uintptr_t localPawn  = mem.Read<uintptr_t>(gClientBase + offsets::client_dll::dwLocalPlayerPawn);
    if (!entityList || localPawn < 0xFFFF) return;

    uint8_t localTeam = mem.Read<uint8_t>(localPawn + offsets::ccs_player_pawn_base::m_iTeamNum);
    if (localTeam == 0) return; // menu/demo, no players yet

    for (int i = 1; i <= kMaxPlayers; i++) {
        SlotGlow& slot = g_slotGlow[i];

        uintptr_t controller = GetEntity(mem, entityList, i);
        if (!controller) continue;

        uintptr_t pawn = PawnFromController(mem, entityList, controller);
        if (!pawn || pawn == localPawn) {
            if (slot.applied) {
                if (pawn) KillGlow(mem, pawn);
                slot.applied = false;
            }
            continue;
        }

        int health = mem.Read<int>(pawn + offsets::ccs_player_pawn_base::m_iHealth);
        if (health <= 0) {
            if (slot.applied) {
                KillGlow(mem, pawn);
                slot.applied = false;
            }
            continue;
        }

        bool isEnemy = mem.Read<uint8_t>(pawn + offsets::ccs_player_pawn_base::m_iTeamNum) != localTeam;
        bool enabled = (isEnemy && cfg.enemyEnabled) || (!isEnemy && cfg.teamEnabled);

        if (enabled) {
            ApplyGlow(mem, pawn, isEnemy ? cfg.enemyColor : cfg.teamColor, cfg.alpha);
            slot.applied = true;
        } else if (slot.applied) {
            KillGlow(mem, pawn);
            slot.applied = false;
        }
    }
}

// bhop + air strafe

// alternates press (0x10001) / held (0x100) while space is down - the
// engine needs real edges. Landing flips into the press phase so the
// hop goes off same-tick = speed. A/D in the air = view turns.
void MovementTick(const Memory& mem) {
    constexpr uint32_t FL_ONGROUND = 1;
    constexpr uint32_t PRESS_EDGE  = 0x10001;
    constexpr uint32_t JUMP_HELD   = 0x100;
    constexpr uint32_t KEY_DOWN    = 1;

    if (!(GetAsyncKeyState(VK_SPACE) & 0x8000)) {
        mem.Write<uint32_t>(gClientBase + offsets::buttons::jump, 0);
        mem.Write<uint32_t>(gClientBase + offsets::buttons::turnleft, 0);
        mem.Write<uint32_t>(gClientBase + offsets::buttons::turnright, 0);
        return;
    }

    uintptr_t pawn = mem.Read<uintptr_t>(gClientBase + offsets::client_dll::dwLocalPlayerPawn);
    if (pawn < 0xFFFF) return;

    uint32_t flags = mem.Read<uint32_t>(pawn + offsets::ccs_player_pawn_base::m_fFlags);
    bool onGround = (flags & FL_ONGROUND) != 0;
    DWORD now = GetTickCount();

    static DWORD  phaseUntil = 0;
    static bool   press      = false;
    static bool   wasOnGround = false;

    if (onGround && !wasOnGround)
        phaseUntil = now; // landed: flip on the very next tick
    if (now >= phaseUntil) {
        press = !press;
        phaseUntil = now + (press ? 40 : 10); // press 40ms, release 10ms
    }
    mem.Write<uint32_t>(gClientBase + offsets::buttons::jump, press ? PRESS_EDGE : JUMP_HELD);
    wasOnGround = onGround;

    bool strafeLeft  = (GetAsyncKeyState('A') & 0x8000) != 0;
    bool strafeRight = (GetAsyncKeyState('D') & 0x8000) != 0;
    mem.Write<uint32_t>(gClientBase + offsets::buttons::turnleft,  (!onGround && strafeLeft)  ? KEY_DOWN : 0);
    mem.Write<uint32_t>(gClientBase + offsets::buttons::turnright, (!onGround && strafeRight) ? KEY_DOWN : 0);
}

// diagnostics

// samples enemy glow fields so you can see if the engine resets kill it
bool gWatchActive = false;
int  gWatchLeft   = 0;
int  gWatchResets = 0;
int  gWatchSamples = 0;

uintptr_t FirstEnemyPawn(const Memory& mem, uintptr_t entityList,
                         uintptr_t localPawn, uint8_t localTeam) {
    for (int i = 1; i <= kMaxPlayers; i++) {
        uintptr_t controller = GetEntity(mem, entityList, i);
        if (!controller) continue;
        uintptr_t pawn = PawnFromController(mem, entityList, controller);
        if (!pawn || pawn == localPawn) continue;
        if (mem.Read<int>(pawn + offsets::ccs_player_pawn_base::m_iHealth) <= 0) continue;
        if (mem.Read<uint8_t>(pawn + offsets::ccs_player_pawn_base::m_iTeamNum) == localTeam) continue;
        return pawn;
    }
    return 0;
}

void WatchTick(const Memory& mem) {
    static DWORD nextSample = 0;
    DWORD now = GetTickCount();
    if (now < nextSample) return;
    nextSample = now + 10;

    uintptr_t entityList = mem.Read<uintptr_t>(gClientBase + offsets::client_dll::dwEntityList);
    uintptr_t localPawn  = mem.Read<uintptr_t>(gClientBase + offsets::client_dll::dwLocalPlayerPawn);
    if (!entityList || localPawn < 0xFFFF) return;
    uint8_t localTeam = mem.Read<uint8_t>(localPawn + offsets::ccs_player_pawn_base::m_iTeamNum);

    uintptr_t pawn = FirstEnemyPawn(mem, entityList, localPawn, localTeam);

    bool ok = pawn != 0;
    if (ok) {
        uintptr_t glow = pawn + offsets::ccs_player_pawn_base::m_Glow;
        bool   on    = mem.Read<bool>(glow + offsets::c_glow_property::m_bGlowing);
        int    type  = mem.Read<int>(glow + offsets::c_glow_property::m_iGlowType);
        uint32_t color = mem.Read<uint32_t>(glow + offsets::c_glow_property::m_glowColorOverride);

        if (!on) gWatchResets++;
        gWatchSamples++;

        std::lock_guard<std::mutex> lock(gPrintLock);
        std::cout << "glow=" << (on ? 1 : 0) << " type=" << type
                  << " color=0x" << std::hex << color << std::dec
                  << "          \r" << std::flush;
    }

    if (--gWatchLeft <= 0) {
        gWatchActive = false;
        std::lock_guard<std::mutex> lock(gPrintLock);
        std::cout << "\nwatch done: " << (gWatchSamples == 0
                          ? "no enemy found while sampling"
                          : "m_bGlowing was false in " + std::to_string(gWatchResets) +
                            " of " + std::to_string(gWatchSamples) + " samples - " +
                            (gWatchResets >= gWatchSamples * 0.9 ? "engine drops it every tick, we still lose"
                             : gWatchResets <= gWatchSamples * 0.05 ? "values stick, flicker is caused elsewhere"
                             : "engine resets periodically"))
                  << "\n> " << std::flush;
    }
}

// console

void SetTitle(const Settings& cfg) {
    std::wstring title = L"cs2glow - enemy ";
    title += cfg.enemyEnabled ? L"on" : L"off";
    title += L" | team ";
    title += cfg.teamEnabled ? L"on" : L"off";
    title += L" | bhop ";
    title += cfg.bhopEnabled ? L"on" : L"off";
    SetConsoleTitleW(title.c_str());
}

void PrintHelp() {
    std::cout << "commands:\n"
                 "  help                this list\n"
                 "  enemy [r g b]       toggle enemy glow / set enemy color\n"
                 "  team [r g b]        toggle team glow / set team color\n"
                 "  alpha <0.0-1.0>     outline opacity\n"
                 "  glowmode <0|1|2>    glow write strategy for testing\n"
                 "  bhop                toggle bunny hop + air strafe\n"
                 "  status              print status line\n"
                 "  watch               sample enemy glow fields for 1s\n"
                 "  save                write " << kConfigFile << "\n"
                 "  quit                save and exit\n\n"
                 "keys: F1 enemy | F2 team | F3 bhop\n";
}

void PrintStatus(const Settings& cfg) {
    std::cout << "enemy " << (cfg.enemyEnabled ? "on" : "off")
              << " (" << cfg.enemyColor[0] << "," << cfg.enemyColor[1] << "," << cfg.enemyColor[2] << ")"
              << "   team " << (cfg.teamEnabled ? "on" : "off")
              << " (" << cfg.teamColor[0] << "," << cfg.teamColor[1] << "," << cfg.teamColor[2] << ")"
              << "   bhop " << (cfg.bhopEnabled ? "on" : "off")
              << "   alpha " << cfg.alpha << "\n";
}

void InputThread(Settings* cfg) {
    std::string line;
    while (!gQuit && std::getline(std::cin, line)) {
        std::istringstream iss(line);
        std::string cmd;
        iss >> cmd;
        for (char& c : cmd) c = (char)tolower((unsigned char)c);

        std::lock_guard<std::mutex> lock(gPrintLock);

        if (cmd == "help") {
            PrintHelp();
        } else if (cmd == "enemy" || cmd == "team") {
            bool isEnemySide = cmd == "enemy";
            int r, g, b;
            if (iss >> r >> g >> b) {
                int* target = isEnemySide ? cfg->enemyColor : cfg->teamColor;
                target[0] = ClampInt(r, 0, 255);
                target[1] = ClampInt(g, 0, 255);
                target[2] = ClampInt(b, 0, 255);
                std::cout << "> " << cmd << " color " << target[0] << " " << target[1] << " " << target[2] << "\n";
            } else {
                bool& on = isEnemySide ? cfg->enemyEnabled : cfg->teamEnabled;
                on = !on;
                std::cout << "> " << cmd << " " << (on ? "on" : "off") << "\n";
                SetTitle(*cfg);
            }
        } else if (cmd == "alpha") {
            float a;
            if (iss >> a) {
                cfg->alpha = a < 0.0f ? 0.0f : (a > 1.0f ? 1.0f : a);
                std::cout << "> alpha " << cfg->alpha << "\n";
            }
        } else if (cmd == "glowmode") {
            int m;
            if (iss >> m && m >= 0 && m <= 2) {
                gGlowMode = m;
                std::cout << "> glowmode " << m << " (0=on-change 1=always 2=+m_fGlowColor)\n";
            } else {
                std::cout << "> current glowmode " << gGlowMode << " - use 0, 1 or 2\n";
            }
        } else if (cmd == "bhop") {
            cfg->bhopEnabled = !cfg->bhopEnabled;
            std::cout << "> bhop " << (cfg->bhopEnabled ? "on" : "off") << "\n";
            SetTitle(*cfg);
        } else if (cmd == "status") {
            PrintStatus(*cfg);
        } else if (cmd == "watch") {
            if (!gClientBase) {
                std::cout << "> no game attached\n";
            } else {
                gWatchActive = true;
                gWatchLeft   = 100;
                gWatchResets = 0;
                std::cout << "> sampling enemy glow for ~1s...\n";
            }
        } else if (cmd == "save") {
            SaveConfig(*cfg);
            std::cout << "> config saved to " << kConfigFile << "\n";
        } else if (cmd == "quit" || cmd == "exit") {
            gQuit = true;
        } else if (!cmd.empty()) {
            std::cout << "> unknown command '" << cmd << "' (type 'help')\n";
        }

        if (!gQuit) std::cout << "> " << std::flush;
    }
}

} // namespace

int main() {
    Settings cfg;
    LoadConfig(cfg);
    SetTitle(cfg);

    // 1ms timer + time-critical priority beats the game's 64Hz resets
    timeBeginPeriod(1);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);

    std::cout << "cs2glow | by NginxCat\n"
                 "config: " << kConfigFile << "\n"
                 "keys:   F1 enemy | F2 team | F3 bhop\n"
                 "type 'help' for help\n"
                 "> " << std::flush;

    Memory mem;
    std::thread input(InputThread, &cfg);

    bool f1 = false, f2 = false, f3 = false;

    while (!gQuit) {
        if (!mem.IsAlive() && mem.Attach(L"cs2.exe")) {
            gClientBase = mem.ModuleBase(L"client.dll");
            if (gClientBase) {
                std::lock_guard<std::mutex> lock(gPrintLock);
                std::cout << "attached to cs2 (pid " << mem.Pid() << ")\n> " << std::flush;
            } else {
                mem.Detach(); // cs2's up but client.dll isn't loaded yet
            }
        }

        if (!gClientBase) {
            Sleep(kRetryMs);
            continue;
        }

        if (!mem.IsAlive()) {
            mem.Detach();
            gClientBase = 0;
            std::lock_guard<std::mutex> lock(gPrintLock);
            std::cout << "cs2 closed - waiting...\n> " << std::flush;
            Sleep(kRetryMs);
            continue;
        }

        bool n1 = GetAsyncKeyState(VK_F1) & 0x8000;
        bool n2 = GetAsyncKeyState(VK_F2) & 0x8000;
        bool n3 = GetAsyncKeyState(VK_F3) & 0x8000;
        if (n1 && !f1) { cfg.enemyEnabled = !cfg.enemyEnabled; SetTitle(cfg); }
        if (n2 && !f2) { cfg.teamEnabled  = !cfg.teamEnabled;  SetTitle(cfg); }
        if (n3 && !f3) { cfg.bhopEnabled  = !cfg.bhopEnabled;  SetTitle(cfg); }
        f1 = n1; f2 = n2; f3 = n3;

        GlowTick(mem, cfg);
        if (gWatchActive) WatchTick(mem);
        if (cfg.bhopEnabled) MovementTick(mem);

        Sleep(kTickMs);
    }

    // cleanup on exit: strip glows, release the jump key
    if (gClientBase && mem.IsAlive()) {
        uintptr_t entityList = mem.Read<uintptr_t>(gClientBase + offsets::client_dll::dwEntityList);
        if (entityList) {
            for (int i = 1; i <= kMaxPlayers; i++) {
                uintptr_t controller = GetEntity(mem, entityList, i);
                if (!controller) continue;
                uintptr_t pawn = PawnFromController(mem, entityList, controller);
                if (!pawn) continue;
                KillGlow(mem, pawn);
            }
        }
        mem.Write<uint32_t>(gClientBase + offsets::buttons::jump, 0);
        mem.Write<uint32_t>(gClientBase + offsets::buttons::turnleft, 0);
        mem.Write<uint32_t>(gClientBase + offsets::buttons::turnright, 0);
    }

    SaveConfig(cfg);
    timeEndPeriod(1);
    std::lock_guard<std::mutex> lock(gPrintLock);
    std::cout << "> config saved - bye\n";
    return 0;
}