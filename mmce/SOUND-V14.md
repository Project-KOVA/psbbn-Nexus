# Nexus MMCE 4 GiB v14 sound-wait test

With the console off, back up your existing PSBBN folder and launcher. Extract
the package at the card root. Keep your DVD and CD folders. Launch NEXUS-MMCE.ELF.

Time from launching the ELF until a directional press moves the Top Menu
selection. Listen for the background music and the move or confirm sound, and
report each separately. Shut down from the dashboard and keep the tested image
for log readback.

This build forwards the music stop and status calls. If the first eight
Top Menu status queries all report an error, the script takes its existing
timeout exit early. The dashboard log records that decision and sampled
status values. The earlier delay between Linux launching the dashboard and
the Top Menu making its first query is still under investigation.
