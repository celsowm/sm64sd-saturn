# Agent rules for this repo

## Controls (permanent, never change)
Every Mednafen/Saturn run uses this mapping, on any machine and for any agent:
- Arrow keys = D-pad
- Saturn X/Y/Z = Q/W/E
- Saturn A/B/C = A/S/D
- Saturn L/R = R/T
- Return = Start

Source of truth: `mednafen_saturn_friendly.ovcfg`, mirrored into `~/.mednafen/mednafen.cfg`.
Launch the game with `./play-castle.sh` (starts at the intro disc, `sm64ds_castle.cue`),
never bare `mednafen` on a stage disc. If the bindings look different, restore them from the
ovcfg before running, and do not invent another key layout.
