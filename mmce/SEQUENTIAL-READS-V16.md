# Nexus MMCE 4 GiB v16 sequential-read test

Start with the v15 image and its matching PSBBN/real-checks.bin. Extract
NEXUS-MMCE-SEQ-READ.ELF beside the v15 NEXUS-MMCE.ELF. Both launchers boot
the same card image. The banner can still identify the launcher as v15.

Cold boot once with each ELF on the same card and console. Time from the
first appearance of the Nexus banner until a directional press moves the
Top Menu selection. Use a configured dashboard for both runs, and shut
down through the dashboard between runs. If the times are close, repeat
in reverse order. To return to v15, launch NEXUS-MMCE.ELF.

The driver adapts regular PSBBN-MMCE v12b's sequential compatibility-read
path. Aligned sector commands and writes use the v15 behavior. A write or
library browse discards the remembered read position.
