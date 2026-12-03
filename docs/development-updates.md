# Nexus development source updates

- Game Collection uses the shared PS1 memory card pair by default on Refresh Library when a title has no saved card choice, per-game card files, or disc assignment. Game Settings offers Shared PS1 Pair. Existing saved card bindings are still read.
- Game Collection groups compatible numbered PS1 discs, offers Disc Assignment and Launch Disc, and prepares swap descriptors during Refresh Library. The refresh checks each disc once while preparing the card and starting-disc variants.
- The Music Channel player accepts the stock PCM batch size. The Music refresh worker saves a checked catalog checkpoint and the packaged launcher can recover it at startup after an interruption.
- Nexus Manager Update only supports installing the optional PsxCore partition and applying the paired Sony shutdown launcher on recognized system layouts. The version 2 manifest verifies required Sony components during both install modes.

These source changes target development builds. The current public RC7 images predate this export. PCSX2, host validation, and physical console results are tracked separately.
