# Sony adapter development source updates

- The Sony shutdown launcher starts the power-off helper after the dashboard session has exited. The launcher patch utility expects the pinned Sony PS1 Sets `rc.bn` file and writes a separate output file.
- Game Collection uses the shared PS1 pair by default on Refresh Library for eligible titles. Game Settings offers Shared PS1 Pair. Existing saved card bindings are still read.
- The Music Channel accepts the stock PCM batch size and can recover the saved catalog from a verified checkpoint when used with the paired boot launcher.
- The NetLink development sources include the native game catalog, edition guides, artwork references, Favorites and the latest reported activity. The prototype includes a local provider worker and local preview helpers.

The Sony adapter RC7 download predates this source export. Development images use separately pinned system and runtime inputs.
