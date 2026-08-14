# cs2glow

External glow ESP + bunny hop for CS2. No injector, no driver - it runs in a terminal and just reads/writes a few fields in `client.dll`.

## Features

- Glow ESP for enemies / teammates (per-team toggle, RGB color, alpha)
- Bunny hop with air strafe (hold Space)
- Config file (`config.cfg`), auto-saved on exit
- Hotkeys: `F1` enemy glow, `F2` team glow, `F3` bhop
- Attaches and re-attaches to the game on its own (start it before or after CS2)
- `watch` command to check that the glow fields are behaving

## Requirements

- Windows
- Counter-Strike 2
- Nothing else - the exe is self-contained

## Build

Run `build.bat`. It needs Visual Studio 2022 with the C++ workload (Community works fine) - the script calls `vcvars64.bat` itself, so just double-click it.

```
build.bat
```

## Usage

Start `cs2glow.exe`, open a game - it attaches by itself and prints "attached to cs2". Type `help` for the full command list.

| command         | effect                                          |
| --------------- | ----------------------------------------------- |
| `help`          | show all commands                               |
| `enemy [r g b]` | toggle enemy glow, or set its color             |
| `team [r g b]`  | toggle team glow, or set its color              |
| `alpha <0-1>`   | outline opacity                                 |
| `glowmode <0-2>`| glow write strategy (0 = on-change, 1 = always, 2 = + m_fGlowColor) |
| `bhop`          | toggle bunny hop + air strafe                   |
| `status`        | print current settings                          |
| `watch`         | sample enemy glow fields for ~1s (debugging)    |
| `save`          | write `config.cfg`                              |
| `quit`          | save and exit                                   |

Keys: `F1` enemy | `F2` team | `F3` bhop

### Bunny hop

Hold Space. The tool alternates the jump button cell between pressed (`0x10001`) and held (`0x100`) while Space is down - the engine needs real press/release edges. A landing bumps the sequence straight into a press phase, so the hop fires on the landing tick and keeps your speed. Holding A or D while airborne turns your view for extra strafe speed.

### config.cfg

Sits next to the exe, saved automatically on quit (or with `save`):

```
enemy_enabled = 1
enemy_color = 255 0 0
team_enabled = 0
team_color = 0 255 0
alpha = 0.6
bhop_enabled = 0
```

## Updating offsets

Every CS2 update changes offsets, and the tool will silently do nothing with stale ones. To refresh:

1. Grab [cs2-dumper](https://github.com/a2x/cs2-dumper), (or the exe in the offsets folder) launch it with CS2 open, let it dump.
2. Open the Folder and wowy zowie all offsets are dumped (if not and you executed the exe from the offsets folder download the one i linked at 1. it should be working because it´s updated) 
3. Open `src/offsets.hpp` and sync the values the tool actually uses:
   - `client_dll`: `dwEntityList`, `dwLocalPlayerController`, `dwLocalPlayerPawn`
   - `ccs_player_controller`: `m_hPlayerPawn`
   - `ccs_player_pawn_base`: `m_iHealth`, `m_iTeamNum`, `m_vecAbsVelocity`, `m_fFlags`, `m_Glow`
   - `c_glow_property`: `m_fGlowColor`, `m_iGlowType`, `m_iGlowTeam`, `m_nGlowRange`, `m_nGlowRangeMin`, `m_glowColorOverride`, `m_bFlashing`, `m_flGlowTime`, `m_flGlowStartTime`, `m_bGlowing`
   - `buttons`: `jump`, `turnleft`, `turnright`
4. Run `build.bat`, start the tool, verify with `status` and `watch` in a live match.

Not all dump files are used - only the fields above matter.

## Disclaimer

For educational purposes. Use at your own risk.

:3
