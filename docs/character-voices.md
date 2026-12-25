# A general with his own voice

Needs M2EX Mode. In the stock game every character speaks on the campaign map with his faction's voice.
With this, a general can speak with the voice of his own bodyguard unit: for example, a mercenary commander
leading another faction's army sounds like his own unit when you select him or give him orders. Battle voices
already follow the unit.

A named general gets his own voice when all of these are true:

1. His bodyguard unit in `export_descr_unit.txt` has an accent, for example `accent Mercenary`.
2. `descr_sounds_accents.txt` defines an accent with that name plus `Strat`, and gives it to **no faction**:

   ```
   accent MercenaryStrat
       factions
   ```

3. `export_descr_sounds_stratmap_voice.txt` has recordings for `accent MercenaryStrat`, under
   `BANK: character_vocal`, `type General`, with the usual `vocal` entries (`Selected`, `Movement_Ordered`,
   `Attacking` and so on).

Everything else keeps the faction's voice: other generals, captains, agents, and any vocal the new accent has
no `type General` entry for. It works the same for your own and for other factions' generals, including inside
settlements and merged armies.

Keep in mind:

- Every named general whose bodyguard has that accent gets the voice, in any faction.
- If any faction is listed for `MercenaryStrat`, the accent belongs to that faction and nothing changes. Mods
  that already list factions there are not affected.
- The lines must end the Windows way (CR LF), like the other game files.
- The sound files named in the recordings must exist in the mod (loose or in its `Voice` pack).
- Diplomacy screens and prisoner or event pictures still use the faction's voice.
