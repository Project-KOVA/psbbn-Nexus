# Nexus MMCE 4 GiB v11

With the console off, back up the existing PSBBN folder and launcher together.
Extract the new PSBBN folder to a clean location at the card root and place
NEXUS-MMCE.ELF beside it. Keep your DVD and CD folders.

Use **NEXUS-MMCE.ELF** for normal startup. It displays a short loading message.
It checks the profile, image size, and storage bridge and handles the collection
journal. Boot details go to PSBBN/NEXUS-BOOT.log. For a verbose boot with the
full preflight, start **diagnostics/NEXUS-MMCE-DIAGNOSTIC.ELF** with the same
card image. Its original 4 GiB v07 banner is expected.

For a timing comparison, use the same console and card and measure from launcher
start to the first responsive Top Menu. Then open System Configuration and
return to Top Menu. Check the Nexus logo, menu textures, and dashboard sound.
To try v10's library change, choose Refresh Library, Open Scan Controls,
Start Scan, then Check Status.

The instant scene-fade routine and static texture pack are adapted from the
regular PSBBN-MMCE project. The pack uses this Nexus dashboard's 27 textures.
