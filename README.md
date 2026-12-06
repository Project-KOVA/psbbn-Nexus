# PSBBN Nexus

Nexus represents a new direction for the PlayStation Broadband Navigator, with a vision for what comes next. Building upon the foundations of the original, Nexus introduces new possibilities in functionality, accessibility, and customization while preserving the distinctive experience of the PlayStation 2. Nexus replaces individual APA launcher partitions with a single shared runtime, reducing partition overhead and simplifying library management. Game Collection becomes a persistent, self-managed library, with game discovery, registration, and configuration handled directly within the Navigator. Simply copy your ISO files into the CD or DVD folders and refresh the library on the console. No specialized game installation utilities, manual launcher partition management, or PC-side Game Collection rebuilding.

Nexus supports the official Sony Network Adapter and third-party internal HDD/SATA adapters. The December RC7 release includes separate system images for each. [Download](https://github.com/Project-KOVA/psbbn-Nexus/releases/tag/psbbn-nexus-rc7)

[Game Collection](#game-collection) · [Technology](#technology) · [Nexus Manager](#orbitps2-manager) · [Getting started](#getting-started) · [Credits](#credits-and-license)

<p align="center">
  <img src="docs/screenshots/collection-carousel.png" alt="Soulcalibur II selected in the Nexus Game Collection Carousel, with the other game covers fanned out behind it" width="640">
</p>

Nexus pairs the native APA system partitions with an exFAT volume for games, applications and music. In Windows File Explorer, PS2 games are ordinary ISO files in `CD/` and `DVD/`. On the console, those files become catalog entries that launch through a single shared runtime. The library can grow without creating another launcher partition or rebuilding the collection on a PC.

## Game Collection

**Refresh Library** registers new games from the drive and removes missing titles. At startup, the Navigator opens the saved catalog.

**Carousel** retains the original animated cover view. **List** fits twelve titles on screen and keeps the selected cover in view when Options slides in beside it. **Favorites** groups marked games, and **R1** jumps to a letter in the collection.

<p align="center">
  <img src="docs/screenshots/game-collection.gif" alt="Four Game Collection screens showing Soulcalibur II in Carousel, the A–Z picker, the twelve-row List and title Options" width="640"><br>
 
</p>

View each screen at full resolution. [Carousel](docs/screenshots/collection-carousel.png) · [A–Z picker](docs/screenshots/collection-letter-jump.png) · [List](docs/screenshots/collection-list.png) · [List Options](docs/screenshots/collection-list-options.png)

| Control | Game Collection action |
| --- | --- |
| **X** | Launch the selected game |
| **Triangle** | Open its Options |
| **Square** | Switch between Carousel and List |
| **Back** | Return from Options to the same game |

Physical discs retain their own **Play Disc** entry on the Top Menu.

### Two PS2 cores and per-game configuration

Nexus integrates custom **Open PS2 Loader (OPL)** and **Neutrino** cores through a launch path adapted from **LUNA**. OPL is the default for internal-drive PS2 games in the current package. Global preferences apply across the collection, and each title can override them.

Profiles cover loader selection, compatibility modes, display presets, the PS2 startup logo, physical or virtual memory cards and in-game return to the Navigator.

| Title Options | Game Settings |
| --- | --- |
| ![Soulcalibur II Options with Add to Favorites, Game Settings, Information and Add to Navigator Menu](docs/screenshots/collection-carousel-options.png) | ![Soulcalibur II Game Settings with Core, Display, Compatibility, Memory Card, in-game return and PS2 logo controls](docs/screenshots/collection-game-settings.png) |

### PlayStation 1 games

RC8 registers PlayStation games as `.VCD` files in Game Collection, with Favorites and a jewel-case frame for each title.

**PS1 setup for RC8.** Orbit Beta 3 creates `POPS/`, the volume marker, and blank shared virtual memory cards during installation. To enable PS1 playback, copy your own `POPS.ELF` and `IOPRP252.IMG` into `POPS/` at the root of the internal drive’s exFAT games partition. Keep your existing `POPS/` files and saves when updating.

Use **Orbit → Import Games → PS1 / PSXCore** to prepare VCDs, then run **System Configuration → Refresh Library** on the PS2. Put all discs for a multi-disc game in the same folder and use a common title with ` (Disc 1)`, ` (Disc 2)`, and so on. Use **Triangle → Launch Disc** to pick the starting disc or **Triangle → Game Settings → Disc Assignment** to review the set.

When the game asks for another disc, hold **L2 + R2 + Select** on controller 1 and press **Up** for Disc 1, **Right** for Disc 2, **Down** for Disc 3, or **Left** for Disc 4. Release all buttons to insert the selected disc. [RC8 release notes](https://github.com/Project-KOVA/psbbn-Nexus/releases/tag/psbbn-nexus-rc8)

## Channels and customization

### Internet Channel

All **twelve original publisher entries** point to content archived on the internal drive. The channel serves English pages where available and retains the Japanese pages as a fallback. Nexus bypasses network setup and removes the obsolete payment and update entries.

### Apps and Music

The **Apps Channel** indexes homebrew on the internal exFAT volume and in either physical memory card slot. Applications supply their names through OPL-style `title.cfg` files and appear in the original animated cube interface. A native app launcher is in development builds. Launches from the drive and memory cards await console verification.

<p align="center">
  <img src="docs/screenshots/apps-channel.png" alt="Apps Channel selected in the Navigator’s channel browser" width="480">
</p>

The **Music Channel** has an MP3 playback preview built around the original player. Coming soon. 

### Customize

**System Configuration → Customize** includes three wallpaper treatments. **Original** retains the stock background. **Crystal Nebula** and **Nexus Eclipse** add animated alternatives, with controls for wallpaper motion and the Eclipse cloud effect. Menu Accents and Breathing Glow adjust the palette and pulse while preserving the full-sized PSBBN selection highlight.

Logo artwork can use the Nexus identity or the original PlayStation BB logo.

| Customize | Game Collection with Nexus Eclipse |
| --- | --- |
| ![Customize menu with green accents and purple cubes against the eclipse wallpaper](docs/screenshots/customize.png) | ![Twelve-row List with Soulcalibur II artwork against the eclipse wallpaper](docs/screenshots/collection-custom-list.png) |

<details>
<summary>See the same accents in per-game settings</summary>

<img src="docs/screenshots/collection-custom-settings.png" alt="Portrait cover of Soulcalibur II beside green Game Settings text on the eclipse background" width="560">

</details>

### Memory cards and save data

Game profiles can inherit a global card preference or specify a physical card or shared **64 MiB PS2 virtual card**.

## Technology

### A single runtime for the entire PS2 library

PSBBN traditionally registers each PS2 game in its own APA launcher partition. Nexus gives the game a catalog entry and shares one runtime partition across the collection. Adding a title changes the catalog without changing the partition layout.

1. **Discover.** Refresh Library reads the content volume and records game identities.
2. **Publish.** Nexus writes catalog entries in the format the original dashboard reads. The Navigator uses those entries to populate Game Collection.
3. **Launch.** The shared runtime starts the selected title with its assigned OPL or Neutrino core.

### Hybrid APA and exFAT storage

The internal HDD or SSD reserves approximately **8.03 GiB** for the APA system and update area, including PSBBN, OSDMenu and the Nexus runtime. The remaining space forms an **exFAT content volume** accessible directly from a PC. It holds `CD/` and `DVD/` game images, applications, music and library data.

USB exFAT is an experimental **game source**. An earlier test launched a USB title through Neutrino. USB discovery, catalog integration and reconnect handling are still in development.

### Startup and recovery

The **OSDMenu MBR** boots Nexus directly from the internal drive. **Triangle** at startup invokes the installed recovery path.

<p align="center">
  <img src="docs/screenshots/top-menu.png" alt="Nexus Top Menu after startup, with Game Collection selected beside the Navigator’s blue channel cubes" width="640">
</p>

## OrbitPS2 Manager

**Windows x64 download** · [Beta 3 portable ZIP](https://github.com/dnunezx/OrbitPS2-Manager-LUNA-edition/releases/download/v2.0.0-beta.3/OrbitPS2-Manager-LUNA-Edition-2.0.0-beta.3-win-x64-portable.zip) · [Beta 3 installer, checksums and release notes](https://github.com/dnunezx/OrbitPS2-Manager-LUNA-edition/releases/tag/v2.0.0-beta.3)

**OrbitPS2 Manager** is the Windows companion for Nexus. Its **Nexus Manager** module verifies image packages, prepares drives and updates compatible installations while preserving games, saves and settings. The preview includes operation progress, readback verification and rollback journaling. Orbit also imports discs and transfers games to the content volume.

<p align="center">
  <a href="docs/screenshots/nexus-manager.png"><img src="docs/screenshots/nexus-manager.png" alt="Nexus Manager on Windows with Update only selected. The example drive shows an 8.03 GiB Nexus reservation and 141.02 GiB for games and apps." width="760"></a><br>
  <em>OrbitPS2 Manager – LUNA Edition v0.1.1. The drive layout shows how much capacity remains for games and apps.</em>
</p>

## Getting started

Choose the ZIP for your adapter. Extract it into its own folder and keep the image, manifest and exFAT template together for Nexus Manager.

- [Official Sony Network Adapter ](https://github.com/Project-KOVA/psbbn-Nexus/releases/download/psbbn-nexus-rc7/PSBBN-Nexus-Official-Sony-Network-Adapter-vrc7.zip)
- [Third-party internal HDD/SATA adapter ](https://github.com/Project-KOVA/psbbn-Nexus/releases/download/psbbn-nexus-rc7/PSBBN-Nexus-Third-Party-HDD-SATA-vrc7.zip)

### Installation and library setup

> [!WARNING]
> A fresh installation erases the selected drive. Back up the drive before installing or updating, and confirm the target in Nexus Manager.

1. Match the image to the installed adapter and check the package’s drive requirements. Connect the target HDD or SSD to a Windows PC and open **Nexus Manager** in OrbitPS2 Manager.
2. Select the image and target drive. Choose **Format drive and install fresh** for a new installation or **Update only** for a compatible Nexus installation. Allow readback verification to finish.
3. Copy ISO images from your own PS2 discs to the exFAT volume, using `CD/` for CD titles and `DVD/` for DVD titles. Safely disconnect the drive and fit it to the powered-off console.
4. In Nexus, select **System Configuration → Refresh Library**. Registered titles appear in **Game Collection**, where **Triangle** opens each title’s launch profile.

### Contributing

Contributions are welcome in hardware testing, compatibility research, preservation, translation, artwork and documentation. A useful test report identifies the Nexus build, console model or emulator, adapter and drive, and the steps that produced the result. For a game-specific issue, include the title and loader. Attach relevant logs or screenshots and omit copyrighted game and system files.

## Credits and license

### Navigator preservation, translation and artwork

- **CosmicScale and the PSBBN Definitive Project contributors** preserved and translated the Navigator. Their installer documents the original system layout, and their Linux 2.4.17 kernel is the starting point for the Nexus kernel. [PSBBN Definitive Project](https://github.com/CosmicScale/PSBBN-Definitive-Project) · [PSBBN kernel source](https://github.com/CosmicScale/PSBBN-Definitive-Patch-Kernel)
- **The PSBBN translation contributors** made the dashboard and publisher pages accessible in more languages. For the Internet Channel, **vitas155** hosted and translated archived pages into English. **CosmicScale** translated the PlayStation Now! and Konami channels. [Translation credits](https://github.com/CosmicScale/PSBBN-Definitive-Project#credits) · [vitas155’s PlayStation BB portal](https://psbbn.ru/)
- **Matteo Turri** reconstructed `bn`, the Navigator’s main executable. The byte-for-byte rebuild from **open-bn** gives Nexus a reference for how the original menus, focus and animations behave. [open-bn](https://github.com/MatteoTurri/open-bn)
- **PSBBN Unbound** contributed research into dashboard scripts and local page loading. **PSBBN MMCE** provided separate kernel and emulator research used during Nexus development. [PSBBN MMCE project release](https://github.com/dnunezx/PSBBN-Definitive-Project/releases/tag/psbbn-mmce-v10-preview)
- **The PSBBN Art Database and OPL Manager artwork contributors** supplied the art shown in the Game Collection preview. The square Carousel jackets come from CosmicScale’s database. The portrait covers and disc labels come from the OPL Manager collection. [PSBBN Art Database](https://github.com/CosmicScale/psbbn-art-database) · [OPL Manager](https://oplmanager.com/site/)

### Boot, storage and game loading

- **dnunezx — LUNA.** Nexus adapts LUNA’s launch code to hand a selected game and its settings from Game Collection to the custom OPL and Neutrino cores. [LUNA](https://github.com/dnunezx/LUNA) · [dnunezx](https://github.com/dnunezx)
- **Open PS2 Loader (OPL)** — Ifcaro, jimmikaelkael, Polo and the OPL community developed the loader behind Nexus’s default core for internal-drive PS2 games. Game Collection launches those titles through a custom OPL build adapted from LUNA’s fork. [Official OPL repository](https://github.com/ps2homebrew/Open-PS2-Loader)
- **Neutrino** — Maximus32 developed the modular PS2 device emulator behind Nexus’s Neutrino core. Game Collection can select it for an individual title through that game’s launch profile. [Neutrino repository](https://github.com/ps2max32/neutrino)
- **pcm720** developed OSDMenu, which handles direct HDD startup and the Triangle recovery route. Its OSDSYS patches build on Free McBoot by **Neme and jimmikaelkael**. [OSDMenu](https://github.com/pcm720/OSDMenu) · [Free McBoot](https://funtuna-team.github.io/FreeMcBoot-Installer/)
- **Berion** developed APA-Jail, the disk layout that informed how Nexus keeps native APA system partitions and a PC-readable exFAT volume on one drive. [APA-Jail layout and attribution](https://github.com/CosmicScale/PSBBN-Definitive-Project#apa-jail)

### Libraries, desktop tools and emulation

- **The PS2DEV community** maintains the toolchain and SDK used to build native PS2 components, including the DEV9 and ATA modules for internal storage. **ChaN’s FatFs** supplies filesystem code used by the loading stack. [PS2DEV toolchain](https://github.com/ps2dev/ps2dev) · [PS2SDK](https://github.com/ps2dev/ps2sdk) · [FatFs](https://elm-chan.org/fsw/ff/)
- **SQLite** provides the database engine. **The minimp3 contributors** provide the decoder used by the Music Channel’s MP3 player. [SQLite](https://sqlite.org/) · [minimp3](https://github.com/lieff/minimp3)
- **Luden02 and the OrbitPS2 Manager contributors** developed the desktop library manager. **dnunezx’s LUNA Edition** is the base for the Nexus Manager integration shown in this README. [OrbitPS2 Manager](https://github.com/Luden02/OrbitPS2-Manager) · [OrbitPS2 Manager – LUNA Edition](https://github.com/dnunezx/OrbitPS2-Manager-LUNA-edition)
- **The PCSX2 team** develops the emulator used to test dashboard navigation and capture the Nexus previews in this README. [PCSX2](https://github.com/PCSX2/pcsx2)

### License

Copyright (C) 2026 Danny Nunez (dnunezx) and PSBBN-Nexus contributors.
Licensed under the Academic Free License version 3.0.

AFL-3.0 applies to original Nexus work unless a file specifies a different license. Files marked MIT use the MIT License. Third-party components retain their own licenses and notices. Original Sony software and assets remain the property of their respective rights holders. [Academic Free License 3.0](LICENSE) · [MIT License](licenses/Nexus-MIT.txt) · [Third-party notices](THIRD-PARTY-NOTICES.md)

PSBBN Nexus is an independent community project. Sony Interactive Entertainment has no affiliation with or endorsement of PSBBN Nexus. PlayStation, PlayStation 2 and PlayStation Broadband Navigator are trademarks of their respective owners.
