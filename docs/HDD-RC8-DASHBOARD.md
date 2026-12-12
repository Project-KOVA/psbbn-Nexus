# Third-party HDD RC8 dashboard

The reviewed dashboard adds single-pass keyboard setup,
startup settings reuse, a precomputed sine table, batched photo-cache writes,
fixed-point photo scaling and verified script reuse across Top Menu and Game
Collection visits. The menu cache checks the current signed bytes on each
visit. A changed script goes back through the stock verifier.

## Rebuilding the components

Use the extracted `/bn/bn` and `/etc/rc.d/rc.bn` from the third-party HDD RC8 Splash
Handoff v01 image (SHA-256
`8fe40b16cb92642e1e758736d788890bd39f2eea5032a73b85ce2404ab30d187`).
From Windows with Python and the project’s R5900-capable MIPS toolchain in
Ubuntu-24.04 on WSL, run the following with your verified English reference
executable and a new output directory.

```powershell
python tools/installer/build_hdd_dashboard.py inputs/bn inputs/bn-english.elf inputs/rc.bn build/hdd-dashboard
```

The builder checks the inputs and the final SHA-256 digests before writing
`bn` and `rc.bn` at the top of the output directory. The rebuilt dashboard
matched the reviewed RC8 executable byte for byte. A host test using the
third-party HDD menu scripts and a counting verifier double observed 18 verifier calls
on the first pass and zero on the second. The signed third-party preview passed both Orbit installation modes in file-backed tests.

The adaptations reference ReNavi open-bn. [Startup](https://github.com/ReNavi-ps2/open-bn/commit/ffacb0dd50413b60416e55189ac451201d3c96f7) · [Sine table](https://github.com/ReNavi-ps2/open-bn/commit/84db4243f42f28cef953115876758f88c641f133) · [Photo scaler](https://github.com/ReNavi-ps2/open-bn/commit/5f6a7ed625c6324e1f4ec04cb398c7d08b260317) · [Cache writer](https://github.com/ReNavi-ps2/open-bn/commit/c0ebfd7d051144bd2e365a1cbf4dc18db42c538d) · [Script cache](https://github.com/ReNavi-ps2/open-bn/commit/2730fdbc6a2b72f83338197b100ea6c65dee1a4b) · [MIT license](../licenses/ReNavi-open-bn-MIT.txt)
