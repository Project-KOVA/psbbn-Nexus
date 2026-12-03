# Nexus MMCE 4 GiB v15 boot test

With the console off, back up the v14 launcher and PSBBN folder together.
Extract the ZIP at the card root and start the included NEXUS-MMCE.ELF.
Keep the DVD and CD folders on the card. The extracted PSBBN/psbbn.img is
4,294,967,296 bytes. The console opens that file directly.

On the same console and card, time from launching the ELF until the first
directional press moves the Top Menu selection. Record that time for both
v14 and v15 under matching setup conditions. Listen for background music
and the selection sound. Use the dashboard shutdown command after testing.

V15 optimizes startup checksum calculation using regular PSBBN-MMCE's
MIT-licensed CRC routine, avoids access-time writes for static dashboard
resources, and skips login-profile tools before starting the dashboard.
The normal launcher checks the same image locations and retains journal
recovery. The included diagnostic ELF is the full-preflight launcher.
