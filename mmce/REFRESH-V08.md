# Nexus MMCE 4 GiB v08

Use `Nexus-MMCE-4GiB-v08.zip` for this test.

1. With the PS2 off, back up the existing `PSBBN` folder and launcher, or use a spare exFAT MMCE card. Extract the ZIP's `PSBBN` folder and `NEXUS-MMCE.ELF` to the card root together. Keep your `DVD` and `CD` folders.
2. Start the included launcher. Its **4 GiB v07** banner is expected with the v08 dashboard.
3. Select **System Configuration → Refresh Library**. The dashboard should show **Refreshing MMCE library** while the scan runs. Select **Check Status** to see the result. When it reports **MMCE library updated**, select **Open Game Collection** and look for Sonic Heroes (`SLUS_207.18`).

Use a normal dashboard shutdown before removing the card. The latest worker result is recorded inside the image at `/opt0/bn/nexus/library/refresh-last.log`. The test covers discovery and persistence.
