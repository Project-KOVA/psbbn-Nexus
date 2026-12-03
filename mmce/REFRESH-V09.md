# Nexus MMCE 4 GiB v09 refresh test

With the PS2 off, back up the tested v08 `PSBBN` folder and launcher together.
Extract this ZIP's `PSBBN` folder and `NEXUS-MMCE.ELF` to a clean location at
the card root. Keep your existing `DVD` and `CD` folders. The launcher still
shows the 4 GiB v07 banner.

1. Choose **System Configuration → Refresh Library**. The existing menu should show **Open Scan Controls**. This step stays in the current menu.
2. Choose **Open Scan Controls**. A separate page should show **MMCE scan controls** and **Start Scan**. The worker is still idle.
3. Choose **Start Scan**, then **Check Status**. When the library reports an update, open Game Collection and check for Sonic Heroes (`SLUS_207.18`).

If the banner appears alone, record which selection immediately preceded it.
Keep the tested image for readback. The dashboard log is `/tmp/bn.log`. The
worker checkpoints and card results are under `/opt0/bn/nexus/library/` in
`refresh-last.log` and `refresh-card-last.log`.
