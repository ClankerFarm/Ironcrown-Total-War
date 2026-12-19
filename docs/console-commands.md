# Expanded console commands

Turn on **Extra → Enable Expanded Console Commands** in `Ironcrown.app`,
open the console in a campaign (`~`, the key left of `1`), and type
`extra_help` for this list in game. All vanilla commands keep working.

- `[faction]` is optional and defaults to **your** faction. Use faction
  type names (`list_factions` shows them).
- Settlement names with spaces go in quotes: `build_all "Imperial City"`.
- **↑ / ↓** recall earlier commands and **← / →** move the cursor (the game's own console editing).

Where possible a command runs the game's own vanilla console routine
(`process_cq`, `diplomatic_stance`, `capture_settlement`, …), so it behaves
exactly like the game's own cheat and is just as save-safe.

## Treasury

| Command | Does |
| --- | --- |
| `add_money [faction] <amount>` | Adds (or with a minus sign, removes) any amount up to ±2,000,000,000. Vanilla caps this at 40,000. |
| `set_money [faction] <amount>` | Sets the treasury to an exact amount. |

## Settlements

| Command | Does |
| --- | --- |
| `build_all <settlement>` | Completes every building queued in that settlement, all slots at once. |
| `recruit_all <settlement>` | Completes every unit queued for recruitment there. |
| `finish_queues <settlement>` | Both of the above. |
| `finish_all_buildings [faction]` | Completes construction in every settlement of a faction. |
| `finish_all_recruitment [faction]` | Completes recruitment in every settlement of a faction. |
| `add_population <settlement> <amount>` | Adds or removes any amount of population (minimum 400). Vanilla caps this at 4,000. |
| `max_population [faction]` | Raises every settlement of a faction to at least 50,000 people. |
| `refill_pools [faction]` | Refills every recruitment pool of a faction to 99 (alias `remove_unit_caps`). |

## Armies

| Command | Does |
| --- | --- |
| `refill_mp [faction]` | Full movement points for every character of a faction. |
| `unlimited_movement [on\|off]` | Refills your faction's movement and disables movement charges until turned off or the game exits. Impassable terrain and other campaign restrictions still apply. |
| `movement_status` | Shows whether unlimited movement is active for your faction. |

## Diplomacy

| Command | Does |
| --- | --- |
| `force_ally <faction> [other]` | Makes the two factions allies (default `other`: you). |
| `force_peace <faction> [other]` | Makes peace between them. |
| `force_war <faction> [other]` | Puts them at war. |
| `ally_all [faction]` / `peace_all [faction]` / `war_all [faction]` | The same with every other faction in the campaign (rebels excluded). |
| `yesman [on\|off]` | The AI accepts every proposal you make (vanilla `force_diplomacy accept`). |

## Conquest and the world

| Command | Does |
| --- | --- |
| `annex <settlement>` | The settlement becomes yours; its garrison and visitors are evicted. |
| `reveal_map` or `toggle_fow` | Toggles the fog of war. |
| `master_spies` | Toggles perfect, unlimited-range spying for everyone. |
| `fast_ai [x]` | AI turns run up to `x` times faster (default 64, max 255). |
| `list_factions` | Factions in this campaign, yours marked. |
| `extra_help` | This list, in the console. |

Faction lists come from the mod's `data/descr_sm_factions.txt`, so the
`*_all` commands work with any mod.

`garrison_info <settlement>` shows a settlement's automatic garrison
(see [garrisons.md](garrisons.md)).

## M2EX Mode commands

Available in any campaign while **M2EX Mode** is on (no Extra toggle needed);
`m2ex_help` lists them in game. They follow the REX/M2EX command reference.
Names with spaces go in quotes. Every command validates its arguments and
answers `err: …` instead of acting on bad input; the commands that change the
campaign refuse during a battle and in restricted hotseat games.

| Command | Does |
| --- | --- |
| `set_population <settlement> <amount>` | Sets the population to an exact amount (1 to 2,000,000,000). |
| `go_to_capital [faction]` | Moves the campaign camera to a faction's capital (default: yours). |
| `go_to_sett <settlement>` | Moves the camera to a settlement. |
| `go_to_pos <x> <y>` | Moves the camera to campaign-map tile (x, y). |
| `show_counter <name>` | Shows a script counter (`set_counter`/`inc_counter`). |
| `show_counters` | Lists every script counter with its value. |
| `give_settlement <faction> <settlement>` | Gives the settlement to any faction (`player` = you), the same transfer as vanilla `capture_settlement`; not a diplomatic transgression. |
| `kill_army <character>` | Destroys the army led by that character, the character included. A character without an army is killed alone. |
| `replen_soldiers <character \| settlement> <percent>` | Refills each unit of the character's army or the settlement's garrison by `percent` (1–100) of its full size. Generals' bodyguards are skipped. |
| `adjust_treasury [faction] <multiplier>` | Multiplies the treasury (`1.05` = 105%, 0–1000). |
| `m2ex_status` | Shows the M2EX settings read from `descr_ex.txt`. |

Character names are matched like vanilla `kill_character`: your faction first,
then every other faction.
