# MMCE development source updates

- Work on the 4 GiB card layout includes manual library refresh and status reporting, startup changes through v15, and the v16 sequential-read experiment. The fast path retains write behavior and invalidates the remembered read position when switching to directory browsing.
- The Music Channel port accepts the stock PCM batch size and the paired launcher can restore a verified catalog checkpoint at startup.
- The PS1 library worker uses the shared pair by default for eligible titles on Refresh Library. Game Settings offers Shared PS1 Pair and existing saved card bindings are still read. Native PS1 launch on this branch is currently disabled.

The sequential-read and Music recovery changes have host and image-readback evidence. Console startup timing and playback on the new builds still need verification.

## Refresh updates

- Music import skips redundant decoding work, reuses an unchanged catalog and reports completion automatically.
- An explicit Refresh Library hides entries for an unplugged USB game drive and restores their saved IDs and Favorites after a refresh with the same drive connected.

The branch passed focused host checks. Console verification of these updates remains open.
