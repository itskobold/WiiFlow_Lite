# Open Issues

---

## 1. Guitar Hero: World Tour (`SXAE52`) — "Content library is out of date"

- **Status:** Fixed 2026-12-22, confirmed on the Wii
- **Causes found (2026-12-22):**
  1. **Song catalog missing from the emuNAND.** The game reads its song list from `sXAE` content 1 on the NAND, never from the SD card. `000000ca.app` and `000000c0.app` were added to `title/00010005/73584145/content`.
  2. **DLC files encrypted with the wrong key.** To restore a song, the IOS uses an all-zero key for `sXA*` titles instead of the console's PRNG key (hardcoded in ES; `sZA*`–`sZH*`, Rock Band, too). The files used the PRNG key, so the hash check fails (ES `-1022`), which the game reports as "out of date", asking to re-download. GH5 (`sXEE`) isn't on that list, so its files are fine. All 154 files in `_DLC_GHWT_1` and `_DLC_GHWT_2` were re-encrypted with the zero key. Convert World Tour WADs with wad2bin's null-key option from now on.
- **Observed behavior:**
  - With `_DLC_SDSC` (single 3840 MiB FAT32 SDSC v1.1 card holding all 150 `sXAE` songs `002.bin`–`151.bin`), GH:WT detected the DLC cleanly, but hit its **120-song maximum**.
  - After splitting `sXAE` across two 2000 MiB FAT16 SDSC v1.0 cards ([_DLC_GHWT_1/sd.000](file:///Volumes/WIISAVES/VIRTUAL%20SD/_DLC_GHWT_1/sd.000) with `000.bin`, `001.bin`, `002.bin`–`076.bin` = 75 songs; [_DLC_GHWT_2/sd.000](file:///Volumes/WIISAVES/VIRTUAL%20SD/_DLC_GHWT_2/sd.000) with `000.bin`, `001.bin`, `077.bin`–`151.bin` = 75 songs), GH:WT reports:
    > **DLC can't be read because the content library is out of date.**
- **Log evidence:**
  - [wiiflow.log](file:///Volumes/WIISOFTWARE/wiiflow.log#L11569): `Virtual SD card usb1:/VIRTUAL SD/_DLC_GHWT_1 for SXAE52: 81 run(s)`
  - [_DLC_GHWT_1/sdemu.log](file:///Volumes/WIISAVES/VIRTUAL%20SD/_DLC_GHWT_1/sdemu.log): `image 003e8000 00000051 00000001` / `open 003e8000 00000001 00000000` (card mounted cleanly).
- **Likely causes / next-session leads to investigate:**
  1. **Real NAND vs. emuNAND `sXAE` index / `001.bin` (`catalog_info.qb.ngc`) version mismatch:** Check whether `00010005-73584145` (`sXAE`) on emuNAND vs. `000.bin`/`001.bin` (TMD `v41`) or the cached song list in `GH4Progress` (`usb1:/WII SAVES/nands/default/title/00010000/53584145/data/nocopy/GH4Progress`) triggers the "content library is out of date" check when indices `077`–`151` are absent or when `001.bin` was generated from the full 152-content WAD.
  2. **Re-check `CNTSDGetCatalogStatus` / `DLCGetSongListSorted` in `ghwt_main.dol`:** Disassemble `CNTSDGetCatalogStatus` (`0x804bbc2a` script entry) to see the exact condition that raises "content library is out of date" (e.g., whether `001.bin` needs to be installed on NAND/emuNAND as well as SD, or whether the real-NAND `sXAE` bogus WAD wasn't installed / differs from emuNAND).
  3. **Alternative if 120-song limit is purely a QB script constant:** Check if GH:WT's 120-song limit can be raised via an Ocarina/Gecko cheat code so all 150 songs load from a single `_DLC_SDSC` card without splitting.
