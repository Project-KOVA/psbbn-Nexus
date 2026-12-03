# Nexus MMCE Library v05

This package boots from the MemCard PRO2, opens the saved Nexus library at startup and scans the microSD when you select **Refresh Library**. The launcher banner reads **Nexus MMCE saved library v05**.

1. With the console off, use a spare test card or back up the working v02 launcher and the entire existing `PSBBN` folder. The supplied image starts with a fresh dashboard catalog. Extract the new `PSBBN` folder and `NEXUS-MMCE.ELF` to the card root together. Use a clean `PSBBN` folder so an older journal cannot be replayed against the new image.
2. Keep your uncompressed PS2 ISO in `DVD/` or `CD/` at the card root. Start `NEXUS-MMCE.ELF` from that card. Only one card should contain a boot profile. The internal HDD is optional.
3. Select **Refresh Library**, let it finish, then open **Game Collection**. On a card with Sonic Heroes the expected game ID is `SLUS_207.18`. After a normal shutdown and reboot, open Game Collection again to check that the saved title persists without a refresh. Use Refresh Library again after adding or removing games.

This preview tests PS2 ISO discovery. The existing MMCE game-launch gate is still enabled. Sound retains the resident-return driver that booted in v02. Use the dashboard shutdown action before removing the card.
