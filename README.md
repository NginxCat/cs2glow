# cs2glow

External glow ESP + bunny hop for CS2. No injector, no driver - runs in a terminal, reads/writes a few fields in `client.dll`.

![showcase](showcase.png)

## Features

- Glow ESP for enemies / teammates, custom colors + alpha
- Bunny hop + air strafe (hold Space)
- Config file, auto-saved on exit
- Auto-attach, hotkeys F1/F2/F3
- `watch` for debugging the glow

![glow](glow.png)

## Build

```
build.bat
```

Needs Visual Studio 2022 (Community is fine). Output: `cs2glow.exe`.

## Usage

Run the exe, join a match - it attaches by itself. Type `help`.

| Command          | Effect                                        |
| ---------------- | --------------------------------------------- |
| `enemy [r g b]`  | toggle enemy glow / set color                 |
| `team [r g b]`   | toggle team glow / set color                  |
| `alpha <0-1>`    | outline opacity                               |
| `glowmode <0-2>` | glow write strategy (0 = on-change, 1 = always, 2 = + m_fGlowColor) |
| `bhop`           | toggle bhop + air strafe                      |
| `status`         | show settings                                 |
| `watch`          | sample enemy glow for ~1s                     |
| `save` / `quit`  | write config / save + exit                    |

Hotkeys: `F1` enemy, `F2` team, `F3` bhop.

Hold Space for bhop: alternates the jump cell between pressed (`0x10001`) and held (`0x100`), landing flips straight into a press phase so the hop keeps speed. A/D in the air = strafe.

## Updating offsets

Game updates break offsets - the tool then silently does nothing. Refresh:

1. Run `offsets/cs2-dumper.exe` with CS2 open (if it fails, grab the latest from [a2x/cs2-dumper](https://github.com/a2x/cs2-dumper)).
2. Open the folder - wowy zowie, all offsets are dumped. If it's empty, the bundled exe is outdated, use the one from the link (it's updated regularly).
3. Copy the dump over `offsets/output/`.
4. Sync the used values in `src/offsets.hpp`:
   - `client_dll`: `dwEntityList`, `dwLocalPlayerController`, `dwLocalPlayerPawn`
   - `ccs_player_controller`: `m_hPlayerPawn`
   - `ccs_player_pawn_base`: `m_iHealth`, `m_iTeamNum`, `m_vecAbsVelocity`, `m_fFlags`, `m_Glow`
   - `c_glow_property`: `m_fGlowColor`, `m_iGlowType`, `m_iGlowTeam`, `m_nGlowRange`, `m_nGlowRangeMin`, `m_glowColorOverride`, `m_bFlashing`, `m_flGlowTime`, `m_flGlowStartTime`, `m_bGlowing`
   - `buttons`: `jump`, `turnleft`, `turnright`
5. `build.bat`, verify with `status` + `watch`.

## Disclaimer

For educational purposes. Use at your own risk.

:3
