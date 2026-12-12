# Sony RC8 dashboard

The Sony Splash Handoff v01 dashboard supports single-pass keyboard setup,
startup settings reuse, a precomputed sine table, batched photo-cache writes,
fixed-point photo scaling and verified script reuse across Top Menu and Game
Collection visits. The menu cache checks the current signed bytes on each
visit. A changed script goes back through the stock verifier.

## Rebuilding the components

Use the extracted `/bn/bn` and `/etc/rc.d/rc.bn` from the Sony RC8 Splash
Handoff v01 image (SHA-256
`dd05f7926f04f40d3b6436aa9f19074facc1b13bb16b9bb28da8651fa06d6867`).
From Windows with Python and the project’s R5900-capable MIPS toolchain in
Ubuntu-24.04 on WSL, run the following with your verified English reference
executable and a new output directory.

```powershell
python tools/installer/build_sony_dashboard.py inputs/bn inputs/bn-english.elf inputs/rc.bn build/sony-dashboard
```

The builder checks the inputs and the final SHA-256 digests before writing
`bn` and `rc.bn` at the top of the output directory. The rebuilt dashboard
matched the reviewed RC8 executable byte for byte. A host test using the
Sony menu scripts and a counting verifier double observed 18 verifier calls
on the first pass and zero on the second. Packaging and Sony console testing
are separate steps.

The adaptations reference ReNavi open-bn. [Startup](https://github.com/ReNavi-ps2/open-bn/commit/ffacb0dd50413b60416e55189ac451201d3c96f7) · [Sine table](https://github.com/ReNavi-ps2/open-bn/commit/84db4243f42f28cef953115876758f88c641f133) · [Photo scaler](https://github.com/ReNavi-ps2/open-bn/commit/5f6a7ed625c6324e1f4ec04cb398c7d08b260317) · [Cache writer](https://github.com/ReNavi-ps2/open-bn/commit/c0ebfd7d051144bd2e365a1cbf4dc18db42c538d) · [Script cache](https://github.com/ReNavi-ps2/open-bn/commit/2730fdbc6a2b72f83338197b100ea6c65dee1a4b) · [MIT license](../licenses/ReNavi-open-bn-MIT.txt)
