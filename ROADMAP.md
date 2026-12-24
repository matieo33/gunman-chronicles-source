# Roadmap

Everything is built: maps, models, sounds, the original's game and client code, HUD, menus, launcher, subtitles and an
installer. The state of each single feature is in [STATUS.md](STATUS.md).

## What is left

1. Playing the campaign from start to end, on all three difficulties; what turns up is fixed.
2. Comparing more with the running original, photographed at fixed spots ([tools/compare](tools/compare)): sound volumes, timings, sky.
3. Trying the installer, then publishing the download.

## Risks

| Risk | Effect | Response |
|---|---|---|
| Source's own traces differ from the original's | AI and shots behave differently | Solved: the original code only sees the original collision trees |
| Fixed ticks change timing | Fire rates, AI, tank feel | The code runs as if the original were locked at 66.7 frames a second; measure in M2 whether that matters |
| Converted lighting looks different | Fails the visual goal | Compare screenshots at fixed cameras from the first map |
| Wrong reference data | Port of a modified campaign | Convert only from `original-retail/` |
| Licensing of ported code | Download or repository taken down | The code repository stays private; see below |

## Open decisions

1. **Campaign baseline.** Retail is the default. The demo levels in `gamedata/` are not part of the retail campaign.
2. **Publishing the game code.** `gunman_logic.dll` and `gunman_client.dll` are built from the reconstructed SDK
   ([FWGS/sdk-decomps](https://github.com/FWGS/sdk-decomps)), which was rebuilt from the shipped binaries on top of Valve's SDK and
   has no licence. Decided on 2026-12-24: publish the built DLLs in a download-only repository once the installer is tried;
   the code stays private.
3. **Multiplayer: not for now** (2026-12-24). The five multiplayer maps and the game rules exist. If it comes back: after the campaign, because the
   recommended branch targets single-player.

## Unresolved questions

- Do the MP3 files in `gamedata/` match the original CD audio?
- The 42 sounds that maps name but the disc lacks: nobody has listened in the running original whether something plays instead.
