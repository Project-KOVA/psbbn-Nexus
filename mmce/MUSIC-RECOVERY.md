# Nexus MMCE 4 GiB Music recovery

This local successor to v15 includes the Music Channel PCM read fix and
checks the catalog before the dashboard launches. The recovery worker uses
the catalog on the card. Music discovery and playback still use the internal
IDE device at `/dev/hdc` for the exFAT source.

A healthy boot creates a checkpoint, and Refresh Music renews it around a
successful update. On a later boot the worker can restore a readable
checkpoint, preserve the damaged copy and reconcile the playback map. The
latest valid checkpoint determines which catalog changes survive.

Build the Music payloads using `mmce/build_card_workers.py` with
`--music-recovery` and the main Nexus checkout as its input. Run
`mmce/stage_music_recovery.py` against the pinned v15 ZIP using the existing
Linux staging tools. Package that delta with `mmce/package_live_card.py`,
the same v15 ZIP, a new destination and `--version music-recovery-4g`.
The v15 launcher, diagnostics and non-Music dashboard payloads are retained.
The Music recovery successor still needs runtime and hardware validation.
