# Expanded console commands

Turn on **Extra → Enable Expanded Console Commands** in `Ironcrown.app`,
open the console in a campaign (`~`, the key left of `1`), and type
`extra_help` for this list in game. All vanilla commands keep working.

- `[faction]` is optional and defaults to **your** faction. Use faction
  type names (`list_factions` shows them).
- Settlement names with spaces go in quotes: `build_all "Imperial City"`.
- **↑ / ↓** recall earlier commands and **← / →** move the cursor (the game's own console editing).

- Spaces and commas both separate arguments: `force_ally england, spain`.

Where possible a command runs the game's own vanilla console routine
(`diplomatic_stance`, `capture_settlement`, …), so it behaves
exactly like the game's own cheat and is just as save-safe. The game refuses
many of those routines when you type them yourself; the commands below work.

## Inspect what is under the mouse

| Command | Does |
| --- | --- |
| `tdebug [on\|off]` | Shows a panel beside the mouse pointer that describes whatever the mouse points at. Without an argument it switches. |

| Point at | The panel shows |
| --- | --- |
| Any campaign tile | Tile position, region number, internal and shown name, and owner. |
| Settlement | Internal and shown name, city or castle, level, population, siege, queue sizes, owner, garrison by unit with its battle models. |
| Character or army | Name, type, movement points, map model with its mesh and texture, every unit type in the army with its battle model. |
| Fort, port, watchtower, resource | What it is; for a resource also its number and mesh. |
| Unit card, or a unit in battle | Unit type and number, soldiers, experience, weapon and armour upgrade, battle model with every mesh and the faction's texture, mount and officer models. In battle also its position. |
| Battlefield | Ground position and height, building or siege engine. |
| Any owner | Faction name and id, culture, stance towards you, money, settlements, characters. |

The panel never changes the game and never blocks clicks. It also describes
armies hidden by the fog of war. Meshes and textures come from the mod's own
`export_descr_unit.txt`, `battle_models.modeldb`, `descr_mount.txt`,
`descr_character.txt` and `descr_model_strat.txt`. With diagnostic logging on,
each new target is also written to the log.

## Treasury

| Command | Does |
| --- | --- |
| `add_money [faction] <amount>` | Adds (or with a minus sign, removes) any amount up to ±2,000,000,000. Vanilla caps this at 40,000. |
| `set_money [faction] <amount>` | Sets the treasury to an exact amount. |

## Settlements

| Command | Does |
| --- | --- |
| `build_everything <settlement>` | Builds everything the settlement can have, at once and free of charge: it upgrades the walls, then every building level after level until its construction list is empty. Money and population are the same afterwards. City/castle conversions are left alone, and of buildings that exclude each other (temples) the first one is built. |
| `recruit_everything <settlement>` | Recruits one of every unit and agent the settlement can recruit, at once and free of charge, also when the pool is empty at the moment. |
| `build_all <settlement>` | Completes every building queued in that settlement, all slots at once. |
| `recruit_all <settlement>` | Completes every unit queued for recruitment there. |
| `finish_queues <settlement>` | Both of the above. |
| `finish_all_buildings [faction]` | Completes construction in every settlement of a faction. |
| `finish_all_recruitment [faction]` | Completes recruitment in every settlement of a faction. |
| `add_population <settlement> <amount>` | Adds or removes any amount of population (minimum 400). Vanilla caps this at 4,000. |
| `max_population [faction]` | Raises every settlement of a faction to at least 50,000 people. |
| `refill_pools [faction]` | Refills every recruitment pool of a faction to 99 (alias `remove_unit_caps`). |

The five queue commands above finish everything that can be finished in one go, however many turns it
needs. A building that cannot be finished does not hold up the ones queued behind it. What is left stays
queued, and the answer says why (not enough money, no free recruitment slot, or requirements not met).

## Armies

| Command | Does |
| --- | --- |
| `refill_mp [faction]` | Full movement points for every character of a faction. |
| `unlimited_movement` | Toggles free movement for your faction. Turning it on also refills movement. Off at every game start. Impassable terrain and other campaign restrictions still apply. |
| `movement_status` | Shows whether unlimited movement is active for your faction. |

## Battles

| Command | Does |
| --- | --- |
| `always_win` | Toggles winning every auto battle on the campaign map, attacking or defending. Off at every game start. Battles between other factions, battles you fight yourself and player against player are not changed. |

The game's own `auto_win <attacker\|defender>` works too, but only for the next auto battle, and you must name the winning side.

## Diplomacy

| Command | Does |
| --- | --- |
| `force_ally <faction> [other]` | Makes the two factions allies (default `other`: you). Both must be in the campaign. The reply is read back from the game, so it says what really happened. |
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
| `fast_ai [x]` | AI turns run up to `x` times faster (default 64, max 127). |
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
| `go_to_char <character>` | Moves the camera to a character. |
| `go_to_pos <x> <y>` | Moves the camera to campaign-map tile (x, y). |
| `show_counter <name>` | Shows a script counter (`set_counter`/`inc_counter`). |
| `show_counters` | Lists every script counter with its value. |
| `give_settlement <faction> <settlement>` | Gives the settlement to any faction (`player` = you), the same transfer as vanilla `capture_settlement`; not a diplomatic transgression. |
| `set_heir <character>` | Makes a grown man of a faction its heir, also when he is not in the family tree. Mods can use it in a campaign script: `console_command set_heir <name or label>`. |
| `enter_settlement <settlement> <character> [counter=<name>]` | Puts a general and his army into a settlement of his own faction, from anywhere on the map. When an army is inside already, he joins it. Refused, with nothing changed, when there is no room, during a siege, or when he is not standing on the open map with his army. With `counter=`, a script can test the result: the event counter becomes 1 when he is inside and 0 when he is not. |
| `kill_army <character>` | Destroys the army led by that character, the character included. A character without an army is killed alone. |
| `replen_soldiers <character \| settlement> <percent>` | Refills each unit of the character's army or the settlement's garrison by `percent` (1–100) of its full size. Generals' bodyguards are skipped. |
| `add_soldiers <character \| settlement> <count>` | Adds up to `count` soldiers to each unit, never above full size. |
| `decimation_army <character \| settlement> [percent]` | Removes `percent` of each unit (default 10). |
| `battle_time_multiplier [0..10]` | Speed of the battle clock; 0 freezes it. Without a number it shows the current value. |
| `adjust_treasury [faction] <multiplier>` | Multiplies the treasury (`1.05` = 105%, 0–1000). |
| `m2ex_status` | Shows the M2EX settings read from `descr_ex.txt`. |

Character names are matched like vanilla `kill_character`: your faction first,
then every other faction.
