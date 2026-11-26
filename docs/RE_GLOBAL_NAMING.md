# Address-based names

These names still occur in `src/`. An address is more honest than a guess when the role or boundaries are unknown. [The placeholder test](../tests/test_placeholders.py) checks that no undocumented name is introduced.

| Placeholder | Why it keeps its address |
|---|---|
| `DAT_004626b8` | Two `.rdata` words, 512 and 576, after the conversion doubles; nothing reads them, so they are not conversion factors either. |
| `DAT_004626c0` | The `.rdata` zero word after DAT_004626b8, ahead of the runtime's lookup table; no instruction or relocation reaches it. |
| `DAT_00464078` | Identity bytes 0..15 read only by CreateBikeRiderPair @ 0x00405990, which compares the entry for the racer index with the player's bike type and then stores the same two zeros on both paths, so the code never reveals what the value stands for. |
| `DAT_004642d0` | The zero word between the race-setup literals and the racer count; no instruction or relocation reaches it. |
| `DAT_004659a8` | The zero word between RIDERAI's dispatch table and RIVALAI's speed percentages; no instruction or relocation reaches it. |
| `DAT_004660e8` | The zero word ahead of the German keyboard map, outside the map; no instruction or relocation reaches it. |
| `DAT_004661f0` | Known-zero layout word of 4 bytes at `0x004661f0..0x004661f3`, ahead of the French keyboard map, purpose unidentified. Fresh direct xrefs are empty and none of retail's 11,704 HIGHLOW relocations points into it; indexed access is not excluded. |
| `DAT_004662f8` | Known-zero layout word of 4 bytes at `0x004662f8..0x004662fb`, ahead of the Italian keyboard map, purpose unidentified. Fresh direct xrefs are empty and none of retail's 11,704 HIGHLOW relocations points into it; indexed access is not excluded. |
| `DAT_00466400` | The zero word ahead of the Spanish keyboard map, outside the map; no instruction or relocation reaches it. |
| `DAT_00466508` | The zero word ahead of the Finnish keyboard map, outside the map; no instruction or relocation reaches it. |
| `DAT_00466610` | The zero word after the Finnish keyboard map, ahead of the default bindings; no instruction or relocation reaches it. |
| `DAT_00467538` | The word -1 after the answer layout. NetworkDialogProc stops at the id-zero row before it, so it is not a seventh layout record, and nothing else reads it. |
| `DAT_0046d570` | The string "****&&&&^^^^" between the serial error text and its table; no call site shows a protocol role. |
| `DAT_0046d580` | The string "OK\r" beside it, equally unread. |
| `DAT_0046d640` | Verified zero-filled image range before the CRC table at `0x0046d648`. Fresh direct xrefs are empty and none of retail's 11,704 HIGHLOW relocations points into it. The serial constructor's bounded index excludes it. Its role and original allocation boundaries are unknown; absence of direct references is not proof against every indexed access. This is replaceable layout storage, not a recovered variable. |
| `DAT_0046d990` | The zero word between the audio queue's read cursor and the slide-loop flag; no instruction or relocation reaches it. |
| `DAT_0046dcc0` | The zero word between the sound-name literals and the visible-entity count; no instruction or relocation reaches it. |
| `DAT_0046dcd4` | The zero word between the frame tallies and DAT_0046dcd8; no instruction or relocation reaches it. |
| `DAT_0046dcd8` | One constant (74) in two unrelated roles: the forward leg of the lean angle in UpdateRacerSteering @ 0x00438c70 and the base road-contact value at racer +0x160 in UpdateRacerVerticalMotion @ 0x0043a190; no single name fits both. |
| `DAT_0046dcdc` | The word 1 after DAT_0046dcd8; nothing reads it. |
| `DAT_0046dda8` | The word 0x1010 after the rough-steering coefficients, not another row of them; nothing reads it. |
| `DAT_00474848` | A second copy of the ScL entries after the club lists. LoadRacerAnimations @ 0x00445a60 reads the first pair at 0x004747c8 and 0x004747d8, never this one. |
| `DAT_00474858` | The matching second copy of the ScR entries, equally unread. |
| `DAT_00474d90` | The string "Car.Opt" after g_pTrafficArchive; no loader opens it. |
| `DAT_00474d98` | The zero word after DAT_00474d90, ahead of the car request tables; no instruction or relocation reaches it. |
| `DAT_00475338` | The zero word between the course chunk pointers and the stream config; no instruction or relocation reaches it. |
| `DAT_00475340` | Known-zero layout range of 32 bytes at `0x00475340..0x0047535f`, after the stream config, purpose unidentified. Fresh direct xrefs are empty and none of retail's 11,704 HIGHLOW relocations points into it; indexed access is not excluded. |
| `DAT_00475690` | The bytes {0, 1, 0, 0xff} before g_aTrafficTypeSpeedSign; separate from that live table, and nothing reads them. |
| `DAT_00475760` | The zero word ahead of the pending-light id; no instruction or relocation reaches it. |
| `DAT_00476cb0` | The word 1 after the four POV angles, not a fifth angle; nothing reads it. |
| `DAT_004977cc` | Write-only: ProcessNetworkTransmit @ 0x0043b6f0 zeroes it before BuildNetworkPacket on the TAPI path and nothing in retail reads it, so its meaning cannot be shown. |
| `DAT_004c3e88` | No instruction reads or writes these eight bytes; the only reference is CalculateRaceStandings @ 0x00437a14 using the address as the end of g_aRaceFinishOrder, so it has no role of its own to name. |
| `DAT_004c4300` | Only reference is ClearRiderCommands @ 0x00432b60 storing zero into a racer's slot; nothing in retail reads it, so its meaning cannot be shown. |
| `FUN_00422c70` | Its integer-slope/double-divide arithmetic is verified and its 1996 source presence is maintainer-confirmed. No surviving caller establishes the intended geometric use or valid input domain, and the truncated integer slope makes a generic line-intersection name misleading. The integration retains the neutral secondary identifier rather than implying a recovered retail symbol. It is discarded by the normal link; see the intercept verifier for the explicit zero-slope compiler difference. |
