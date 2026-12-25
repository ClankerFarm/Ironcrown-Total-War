# Automatic garrisons and replenishment

Both are in **Extra** in `Ironcrown.app`, off by default, each with its
own toggle and "your settlements / all factions" scope. They run inside the
engine at every faction's turn start / end, so they **work in existing saves**
(no new campaign needed) and with any mod.

## Automatic garrisons

In later Total War games (Warhammer III and others) every settlement has a
garrison you never recruit: its size follows the settlement's main building
tier, and better buildings give better defenders. Here:

- A settlement raises its initial roster at the start of its owner's turn.
  Opening the Garrison tab in your own settlement can also raise its first
  roster. On subsequent turns it replaces one missing defender. Defender
  upkeep is refunded.
- The **Garrison** tab is after **Agent**. It displays defenders raised by
  the feature. Regular units remain on **Army**. Both sets of units fight
  in the settlement's battles.
- Defenders raised by this build carry the saved nickname `Mod for Mac TW Garrison`.
  Troops already present in older saves appear under **Army**.

| Core building tier | City | Castle |
| --- | --- | --- |
| none (village) | 1 | 2 |
| 1 (wooden pallisade / motte and bailey) | 2 | 3 |
| 2 (wooden wall / wooden castle) | 3 | 4 |
| 3 (stone wall / castle) | 4 | 6 |
| 4 (large stone wall / fortress) | 6 | 8 |
| 5 (huge stone wall / citadel) | 8 | 10 |

**Which units:** what the settlement could recruit right now (the game's
recruitment data), so they match the owner's faction and buildings. If the
settlement has no eligible recruits, it uses the owner's least expensive
melee infantry. About
30 % missile, cavalry from 6 units up, the rest melee; the two best of each
role alternate. Never siege engines, ships or generals.

**See it:** `garrison_info <settlement>` in the console: tier, how many of
the garrison are present, and its units.

**Unit cap.** A settlement with a regular army raises defenders in a
separate native army. The field army retains its 20-unit limit, and the
defender roster follows the settlement tier. A full army can enter a settlement
that holds only its garrison.
An army that leaves its city to fight beside it returns
to the city after the battle, next to the garrison.

## Replenishment

Gradual, as in modern Total War: at the end of each turn, depleted units
regain a share of their full strength, never an instant refill.

| Where | Normal per turn |
| --- | --- |
| Inside a settlement or fort, and settlement garrisons | 20 % |
| Friendly territory, camped (used less than 10 % of its movement) | 15 % |
| Friendly territory, on the march | 8 % |
| Enemy or neutral land, at sea | none |

Slow halves these, Fast is 1.5 times. Units wiped out do not come back. New
soldiers get the unit's experience, as with the game's own replenishment
(the same engine routine as the `replenish_units` script command).

- **On:** field armies refill by themselves and can still be retrained as
  usual; garrisons refill by themselves.
- **Off:** vanilla: units only refill by retraining (paid).

## How it works

A hook on the game's campaign event dispatcher (`008969B0`, replaced via
the lifter manifest) acts on FactionTurnStart (garrisons) and
FactionTurnEnd (replenishment). It reads the mod's own files
(`MFMTW_MOD_DIR`): the `core_building` / `core_castle_building` levels from
`export_descr_buildings.txt`, unit roles, cost and upkeep from
`export_descr_unit.txt`. Engine offsets are in `native-port/src/qol_console_hook.cpp`; every
read of game memory is checked, so an unexpected layout skips the feature
rather than crashing.

## Campaign unit cards

The health bar shows current soldiers as a share of full strength.
Green starts at two-thirds, yellow starts at one-third, and red covers
lower strength. Set `MFMTW_HEALTH_BARS=0` to turn the bars off.

The Garrison tab displays read-only cards (cannot be marked, dragged, or moved
out of the settlement), while pooled unit cards restore their interactive flags
before being reused on the Army tab. Native retraining, army movement, and merge
checks reject garrison orders. When no regular units remain in a settlement, the
garrison is promoted to the settlement's primary defender slot (`004BFF50`) and
registers alongside any stationed army when battles start (`00614840`).
