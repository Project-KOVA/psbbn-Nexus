# Nexus MMCE card scan v03

This is an on-demand PS2 game scan for the Nexus v01 test image and the card that booted with the v02 sound launcher. The scanner runs before Linux starts. Launching it can update the saved collection inside `PSBBN/psbbn.img`.

1. Shut down the console. Keep the existing v02 ELF and a backup of your test card's `PSBBN` folder. Copy only `NEXUS-MMCE-SCAN-V03.ELF` from this ZIP to the root of the same microSD.
2. For the first test, put a known uncompressed PS2 DVD ISO directly in `DVD/`, or a PS2 CD ISO with 2048-byte sectors directly in `CD/`. Use the card that holds `PSBBN/psbbn.img`. Nested folders, BIN/CUE, ZSO and CHD are outside this scanner's scope.
3. Start `NEXUS-MMCE-SCAN-V03.ELF` manually using the same launcher and slot that booted v02. The first screen identifies **Nexus MMCE card scan v03**. Allow it to finish and open **Game Collection**. The internal HDD is optional. The dashboard's **Refresh Library** button still uses the internal-drive worker.
4. If the title is missing, shut down normally and copy `PSBBN/NEXUS-BOOT.log` before booting again. The `MMCE game:` lines identify the files actually read. The scan summary, collection commit and readback lines distinguish card enumeration, image publication and dashboard visibility.

The scan reconciles its own collection entries on the selected card. A complete inventory can remove entries for deleted ISOs. An incomplete directory listing retains the previous inventory. The test covers discovery and display. Game launch is still disabled in this Nexus image.
