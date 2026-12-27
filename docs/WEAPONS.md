# Weapons

From the server code and retail `Skill.cfg`. The server side runs unchanged; HUD, customization menu,
the weapon in the hand and the effects of firing run the original client code. State of each part: [STATUS.md](STATUS.md).

## Overview

| Slot | Weapon | Class name (alias) | Ammo type | Maximum / start / per pickup | Source |
|---|---|---|---|---|---|
| 0 | Fists, knife upgrade | `weapon_fists` | none | | `fists.cpp` |
| 1 | Gauss pistol, sniper upgrade | `weapon_gausspistol` (`weapon_pistol`) | uranium | 150 / 35 / 25 | `gausspistol.cpp` |
| 2 | Shotgun | `weapon_shotgun` | buckshot | 90 / 16 / 16 | `shotgun.cpp` |
| 3 | Minigun, cooling upgrade | `weapon_minigun` (`weapon_mechagun`) | 9mm | 200 (see below) / 30 / 20 | `minigun.cpp` |
| 4 | Beam gun | `weapon_beamgun` (`weapon_polarisblade`) | battery | 100 / 20 / 20 | `beamgun.cpp` |
| 5 | Rocket launcher (DML, "MULE") | `weapon_dml` (`weapon_mule`) | missiles | 6 / 2 / 6, clip of 2 | `dml.cpp`, `dmlrocket.cpp` |
| 6 | DML grenades | `weapon_dmlGrenade` | missiles, shared | 6 | `dmlgrenade.cpp` |
| 7 | Chemical gun | `weapon_SPchemicalgun` (`weapon_chemgun`) | ChemicalAcid | 50 / 10 / 15 | `spchemicalgun.cpp`, `grenade_chem.cpp` |
| 8 | AI core (story item) | `weapon_aicore` | none | | `aicore.cpp` |

- The values come from `gamerules.cpp:197-215`. "Start" is the default-ammo field; only shotgun, beam gun and rocket launcher read it. Pistol
  (35), minigun (30) and chemical gun (10) set their own.
- The minigun's item info says 200 maximum (`minigun.cpp:149`), the skill data 225 (`gamerules.cpp:206`). The 225 is not used.
- DML grenades are given by picking up DML ammo (`dml.cpp:1206`, `1236`).

## Customization

Slot 9 holds invisible `cust_*` items, one per option. The client menu (`vgui_CustomizationMenu.cpp`) sends the item's
name and a value as a command, and the weapon's `Customize( option, value )` applies it. The original menu runs in the port.

| Weapon | Options |
|---|---|
| Fists | `cust_1fistsKnife` |
| Gauss pistol | `cust_1GaussPistolFireType`: single, rapid, charged bolt, sniper. Sniper needs `cust_2GaussPistolSniper` |
| Shotgun | `cust_1ShotgunSpread`: cone of 6, 12.5, 20 or 20 degrees. `cust_2ShotgunShells`: 1 to 4 shells give 4, 7, 9, 11 pellets, in multiplayer 4, 8, 12, 16. `Customize` sets other values, which the shot replaces (`shotgun.cpp:225-263`) |
| Minigun | `cust_1MinigunSpin`: pre-spin on or off. `cust_2MinigunCooled`: cooling, if owned |
| Beam gun | `cust_1BeamFrequency`, `cust_2BeamCurrent`, `cust_3BeamVoltage`; together they set width, noise, spread, damage, colour and range |
| DML | `cust_1DMLLaunch`, `cust_2DMLFlightpath` (1 turns the laser spot on), `cust_3DMLDetonate`, `cust_4DMLPayload` |
| DML grenades | `cust_1DMLGrenDetonate` (3 is tripmine), `cust_2DMLGrenPayload` |
| Chemical gun | `cust_1SPChemicalGunPressure`, `cust_2ChemAcid`, `cust_3ChemBase`, `cust_4ChemNuet` |

## Timing and damage

| Weapon | Value |
|---|---|
| Gauss, single | Damage 9.5 / 9.5 / 8 by difficulty |
| Gauss, rapid | Damage 13 / 13 / 10; next shot after 0.1 s |
| Gauss, charged bolt | Damage 50, blast 0.87 of it; next shot after 1.5 s |
| Gauss, sniper | Damage 100 per second of charge, capped at 133 (`gausspistol.cpp:1066`) |
| Shotgun | 8 per pellet, 9.8 in multiplayer, set in code (`shotgun.cpp:320`); next shot after 1.2, 0.93, 0.77 or 0.6 s, by the spread; range 2,048 |
| Minigun | Damage 10 per bullet (reads `sk_9mmAR_bullet`; the `sk_MP5_bullet` values are not used here); range 8,192; overheats |
| Fists, knife | 10 and 35; 0.2 to 0.65 s between swings |
| DML rocket, grenade | 120 / 120 / 125, and 75 set in code |

## Port notes

- Fire, animation and heat timers use server time (`gpGlobals->time`), and most weapons also compile into the client for
  prediction (`CLIENT_DLL`).
- Client visuals come from events in `ev_hldm.cpp` (68 KB). The port runs that file.
- HUD parts: the heat gauge (`vgui_Temperature.cpp`), sliders, zoom (`zoom.cpp`) and the lock-on crosshair (`dmlcross.cpp`).
- Movement of chemical blobs, rockets and grenades follows GoldSrc movement types; see
  [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md).
