# Weapons

From the server code (**Code**) and retail `Skill.cfg`. The server side runs unchanged; what is missing is
the effects on the client (M8); HUD, customization menu and the weapon in the hand run the original client code. State of each part: [STATUS.md](STATUS.md).

## Overview

| Slot | Weapon | Class name (alias) | Ammo type | Maximum / start / per pickup | Source |
|---|---|---|---|---|---|
| 0 | Fists, knife upgrade | `weapon_fists` | none | | `fists.cpp` |
| 1 | Gauss pistol, sniper upgrade | `weapon_gausspistol` (`weapon_pistol`) | uranium | 150 / 16 / 25 | `gausspistol.cpp` |
| 2 | Shotgun | `weapon_shotgun` | buckshot | 90 / 16 / 16 | `shotgun.cpp` |
| 3 | Minigun, cooling upgrade | `weapon_minigun` (`weapon_mechagun`) | 9mm | 200 or 225 (see below) / 20 / 20 | `minigun.cpp` |
| 4 | Beam gun | `weapon_beamgun` (`weapon_polarisblade`) | battery | 100 / 20 / 20 | `beamgun.cpp` |
| 5 | Rocket launcher (DML, "MULE") | `weapon_dml` (`weapon_mule`) | missiles | 6 / 2 / 6, clip of 2 | `dml.cpp`, `dmlrocket.cpp` |
| 6 | DML grenades | `weapon_dmlGrenade` | missiles, shared | 6 | `dmlgrenade.cpp` |
| 7 | Chemical gun | `weapon_SPchemicalgun` (`weapon_chemgun`) | ChemicalAcid | 50 / 20 / 15 | `spchemicalgun.cpp`, `grenade_chem.cpp` |
| 8 | AI core (story item) | `weapon_aicore` | none | | `aicore.cpp` |

- The values come from `gamerules.cpp:197-215`. "Start" is the default-ammo field; which weapons actually read it must be
  checked for each one.
- **Open:** the minigun's item info says 200 maximum (`minigun.cpp:149`), the skill data 225 (`gamerules.cpp:206`).
- DML grenades are given by picking up DML ammo (`dml.cpp:1206`, `1236`).

## Customization

Slot 9 holds invisible `cust_*` items, one per option. The client menu (`vgui_CustomizationMenu.cpp`) sends the item's
name and a value as a command, and the weapon's `Customize( option, value )` applies it. Only the menu has to be written again; it must send the same commands.

| Weapon | Options |
|---|---|
| Fists | `cust_1fistsKnife` |
| Gauss pistol | `cust_1GaussPistolFireType`: single, rapid, charged bolt, sniper. Sniper needs `cust_2GaussPistolSniper` |
| Shotgun | `cust_1ShotgunSpread`: cone of 6, 10, 15 or 20 degrees (3 for other values). `cust_2ShotgunShells`: 1 to 4 shells give 4, 8, 11, 13 pellets |
| Minigun | `cust_1MinigunSpin`: pre-spin on or off. `cust_2MinigunCooled`: cooling, if owned |
| Beam gun | `cust_1BeamFrequency`, `cust_2BeamCurrent`, `cust_3BeamVoltage`; together they set width, noise, spread, damage, colour and range |
| DML | `cust_1DMLLaunch`, `cust_2DMLFlightpath` (1 turns the laser spot on), `cust_3DMLDetonate`, `cust_4DMLPayload` |
| DML grenades | `cust_1DMLGrenDetonate` (3 is tripmine), `cust_2DMLGrenPayload` |
| Chemical gun | `cust_1SPChemicalGunPressure`, `cust_2ChemAcid`, `cust_3ChemBase`, `cust_4ChemNuet` |

## Timing and damage read so far

| Weapon | Value |
|---|---|
| Gauss, single | Damage 9.5 / 9.5 / 8 by difficulty |
| Gauss, rapid | Damage 13 / 13 / 10; next shot after 0.1 s |
| Gauss, charged bolt | Damage 50, blast 0.87 of it; next shot after 1.5 s |
| Gauss, sniper | Damage 100 per second of charge, capped at 133 (`gausspistol.cpp:1066`) |
| Shotgun | 8 or 9.8 per pellet, set in code (`shotgun.cpp:320`); 0.75 s after a shot; range 2,048 |
| Minigun | Damage 10 per bullet (reads `sk_9mmAR_bullet`; the `sk_MP5_bullet` values are not used here); range 8,192; overheats |
| Fists, knife | 10 and 35; 0.2 to 0.65 s between swings |
| DML rocket, grenade | 120 / 120 / 125, and 75 set in code |

## Port notes

- Fire, animation and heat timers use server time (`gpGlobals->time`), and most weapons also compile into the client for
  prediction (`CLIENT_DLL`).
- Client visuals come from events in `ev_hldm.cpp` (68 KB). They are part of the weapon and need the same care.
- HUD parts: the heat gauge (`vgui_Temperature.cpp`), sliders, zoom (`zoom.cpp`) and the lock-on crosshair (`dmlcross.cpp`).
- Movement of chemical blobs, rockets and grenades follows GoldSrc movement types; see
  [SOURCE_COMPATIBILITY.md](SOURCE_COMPATIBILITY.md).
