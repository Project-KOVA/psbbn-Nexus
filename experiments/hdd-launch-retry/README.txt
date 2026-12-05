PSBBN-Nexus internal HDD game launch experiment v01

This file replaces the shared Neutrino/OPL game receiver. It tries the
selected ISO immediately. If the HDD volume is still unavailable it
retries every 250 ms for up to five seconds. If the ISO remains
unavailable, the failure screen shows the relevant open error.

Use only on an installed third-party HDD/SATA Nexus runtime whose
original PP.NEXUS.RUNTIME:/neutrino/neutrino.elf has SHA-256
e01dc9bb7bcdbaf2061a503a72d9831bdd78445fdd6c8a856796f7b32fe6f620.
This is the receiver read back from the signed Hitachi v22 PSM package.
The baseline and replacement identities are in build-receipt.json.

This artifact is for a technician with a PFS-capable maintenance tool.
Copy the installed receiver to a PC and verify its SHA-256 above before
replacing it. Keep that backup for rollback. Place the new neutrino.elf
at the same path in PP.NEXUS.RUNTIME and read it back to verify its hash
against SHA256SUMS.txt. Restore the original receiver from the backup to
roll back. The boot path continues to load the shared receiver from PFS.

Start Nexus the usual way, open Game Collection, and press X on the
same title that failed. Report the selected core and whether the game
starts. If it stops, photograph the complete error screen.

The exact receiver build sources and Neutrino license are in
receiver-source.zip. The PS2SDK license is included separately.
The offline build used the retained ps2max/dev toolchain (local image
ID in build-receipt.json). From the receiver source directory, build
with make -C ee/loader neutrino_unpacked.elf DEBUG=0 EESIO_DEBUG=0
LOAD_DEBUG_MODULES=0 inside that PS2SDK environment.
