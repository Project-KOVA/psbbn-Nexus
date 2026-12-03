# Nexus MMCE Library v06

1. With the console off, back up the existing test image and launcher, or use a spare card. Extract the ZIP's `PSBBN` folder into a clean location at the card root and put `NEXUS-MMCE.ELF` alongside it. Keep your existing `DVD` and `CD` folders. The image starts with a fresh saved catalog.
2. Boot the included launcher. Its banner still reads **saved library v05** because v06 updates the dashboard image. Open **System Configuration → Refresh Library**. The scan runs when you select this action.
3. On the Sonic Heroes card, look for **MMCE library updated**, then choose **Open Game Collection**. The expected title ID is `SLUS_207.18`. After a normal dashboard shutdown and reboot, open Game Collection to check the saved entry.

If discovery fails, the result screen distinguishes an empty scan, a card read error and a catalog error. The guest also records the latest action in `/opt0/bn/nexus/library/refresh-last.log` inside the image. The boot log ends before this action runs. This preview covers discovery and persistence. MMCE game launch remains gated.
