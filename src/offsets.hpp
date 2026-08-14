#pragma once

// Offsets dumped with cs2-dumper (https://github.com/a2x/cs2-dumper)


#include <cstdint>

namespace offsets {
    namespace client_dll {
        constexpr std::uintptr_t dwEntityList            = 0x2554050;
        constexpr std::uintptr_t dwLocalPlayerController = 0x2383DB0;
        constexpr std::uintptr_t dwLocalPlayerPawn       = 0x23A9118;
    }

    namespace ccs_player_controller {
        constexpr std::ptrdiff_t m_hPlayerPawn = 0x914; // CHandle<C_CSPlayerPawn>
    }

    namespace ccs_player_pawn_base {
        constexpr std::ptrdiff_t m_iHealth       = 0x34C; // int32
        constexpr std::ptrdiff_t m_iTeamNum      = 0x3E7; // uint8
        constexpr std::ptrdiff_t m_vecAbsVelocity = 0x3F8; // Vector, from C_BaseEntity
        constexpr std::ptrdiff_t m_fFlags        = 0x3F4; // uint32, FL_ONGROUND = 1
        constexpr std::ptrdiff_t m_Glow          = 0xDE0; // CGlowProperty
    }

    namespace c_glow_property {
        constexpr std::ptrdiff_t m_fGlowColor        = 0x8;  // Vector (float r g b)
        constexpr std::ptrdiff_t m_iGlowType         = 0x30; // int32
        constexpr std::ptrdiff_t m_iGlowTeam         = 0x34; // int32
        constexpr std::ptrdiff_t m_nGlowRange        = 0x38; // int32
        constexpr std::ptrdiff_t m_nGlowRangeMin     = 0x3C; // int32
        constexpr std::ptrdiff_t m_glowColorOverride = 0x40; // Color (RGBA)
        constexpr std::ptrdiff_t m_bFlashing         = 0x44; // bool
        constexpr std::ptrdiff_t m_flGlowTime        = 0x48; // float32
        constexpr std::ptrdiff_t m_flGlowStartTime   = 0x4C; // float32
        constexpr std::ptrdiff_t m_bGlowing          = 0x51; // bool
    }

    // absolute offsets in client.dll - the input state cells the game
    // polls for keys. Writing jump = 0x10001 fakes a spacebar press.
    namespace buttons {
        constexpr std::uintptr_t jump      = 0x2099510;
        constexpr std::uintptr_t turnleft  = 0x2099120;
        constexpr std::uintptr_t turnright = 0x20991B0;
    }
}
