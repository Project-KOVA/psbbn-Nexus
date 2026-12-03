# Nexus MMCE 4 GiB v13

Back up the previous PSBBN folder and launcher together with the console off. Extract this package to a clean PSBBN folder at the card root and use its NEXUS-MMCE.ELF. Keep DVD and CD in place.

**Top Menu.** Time from launching the ELF until the first directional press moves the selection. The quiet boot, dashboard audio and separate diagnostic launcher are included. The image records Linux boot stages and sampled Top Menu sound-status calls.

**Game Collection.** Choose System Configuration → Refresh Library → Open Scan Controls → Start Scan, then Check Status. After “MMCE library updated,” open Game Collection and look for Sonic Heroes. If it stalls, keep the tested image for readback. The last native card operation is recorded in `/opt0/bn/nexus/library/card-stage.log` inside the image.

The splash helper and its wait script come from the MIT-licensed regular PSBBN-MMCE v11c startup candidate. The original Top Menu sound call is forwarded with its result intact.
