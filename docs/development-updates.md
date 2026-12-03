# Nexus development source updates

- Game Collection uses the shared PS1 memory card pair by default on Refresh Library when a title has no saved card choice, per-game card files, or disc assignment. Game Settings offers Shared PS1 Pair. Existing saved card bindings are still read.
- Game Collection groups compatible numbered PS1 discs, offers Disc Assignment and Launch Disc, and prepares swap descriptors during Refresh Library. The refresh checks each disc once while preparing the card and starting-disc variants.
- The Music Channel player accepts the stock PCM batch size. The Music refresh worker saves a checked catalog checkpoint and the packaged launcher can recover it at startup after an interruption.
- Nexus Manager Update only supports installing the optional PsxCore partition and applying the paired Sony shutdown launcher on recognized system layouts. The version 2 manifest verifies required Sony components during both install modes.

These source changes target development builds. The current public RC7 images predate this export. PCSX2, host validation, and physical console results are tracked separately.

## Library, Music and Movie Collection updates

- Refresh Library removes deleted HDD PS2 ISOs and PS1 VCDs. An explicit refresh hides games from an unplugged USB drive and restores their saved identities and Favorites when that drive is refreshed again.
- Music import avoids unnecessary decode work and reuses the catalog when files are unchanged. The dashboard offers the stock progress and results dialogs for both refresh actions. Build this dashboard variant with `NEXUS_MUSIC_REFRESH=1 NEXUS_STOCK_REFRESH=1` and pair it with the corresponding workers and page payloads.
- Installer verification uses the checked capacity of Windows raw drives. The updated manifest checks the required components for the third-party and Sony development packages.
- The Movie Collection experiment adds an original-file MPEG-4 Part 2 and AAC path and an optional PCSX2 IPU patch for the stock player. The codec and link scripts use pinned FFmpeg and compiler-rt source archives, a provisioned PS2 Linux kit and compatible runtime libraries. The image staging and integration fixtures are local development inputs. Real-console playback, audio sync and file import from the dashboard remain open.

Host checks cover catalog changes and result routing. The raw-drive fix passed a physical third-party fresh-install retry. The RC7 release images predate these changes.
