# Nexus Forwarder

`NEXUS-FORWARDER.ELF` is a manual startup option for a fat PS2 with Nexus RC8
on its internal HDD or SATA SSD. Use the same ELF with either the official
Sony Network Adapter or a third-party HDD/SATA adapter. It starts the loader
used by the OSDMenu `$PSBBN` boot entry.

1. Copy `NEXUS-FORWARDER.ELF` to a memory card your existing homebrew launcher
   can read. For example, use `mc0:/BOOT/NEXUS-FORWARDER.ELF`.
2. Start your usual homebrew launcher, such as wLaunchELF, and open the ELF.
3. Wait for Nexus to start from the internal drive. If the forwarder displays
   an error, record the message and code before resetting the PS2.

The forwarder mounts `hdd0:__system` read-only and launches the installed
`/p2lboot/osdboot.elf`. Automatic HDD startup and cold-boot Triangle recovery
remain available. If the forwarder stops before the dashboard, record the
console model, adapter, Nexus image and last message.

## Build and verification

Use the PS2DEV v2.0.0 Linux toolchain with `PS2SDK` set and its EE, IOP and
SDK binaries on `PATH`. Run `sh tools/build_nexus_forwarder.sh` from the Nexus
checkout. The build compiles the PS2SDK-derived storage driver in
`vendor/dev9` and records its hash alongside the other PS2SDK modules.
The ELF and checksum are in `build/nexus-forwarder-v01`. The Actions test
artifact includes the ELF, checksum, these instructions and licenses.

Host checks identified the same installed loader in both RC8 system images.
Launch from a memory-card launcher on both hardware profiles is pending.

The original forwarder source uses AFL-3.0. PS2SDK components retain their
own license. The artifact includes both license texts. The HDD handoff
follows the [pinned OSDMenu source](https://github.com/pcm720/OSDMenu/tree/a2b847a2d1b319483fe1fa84d4dc14493b7bbc6f).
