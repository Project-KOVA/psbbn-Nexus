# Nexus MMCE 4 GiB v12

With the PS2 off, back up the existing launcher and PSBBN folder together. Extract the launcher and a clean PSBBN folder from this ZIP at the card root. Keep the existing DVD and CD folders. Normal startup uses NEXUS-MMCE.ELF. The diagnostics folder contains the v11 full-preflight launcher.

Choose **System Configuration → Refresh Library → Open Scan Controls → Start Scan**. Select **Check Status**. On **MMCE library updated**, open Game Collection and look for **Sonic Heroes** (`SLUS_207.18`). A normal shutdown and reboot lets you check whether the entry persisted.

If the scan fails, note the exact on-screen label. Use **Back to System Configuration** if offered. If the menu freezes, keep the tested PSBBN folder for readback. The image contains a synchronized refresh report in `/opt0/bn/nexus/library/refresh-last.log` and a second copy in `/tmp/nexus-mmce-refresh.log`. It records the two write checks, worker output, mount options and MMCE driver counters. The launcher boot log covers startup only.
