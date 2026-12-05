# Third-party notices

- `src/launch/neutrino-loader.patch` modifies Neutrino by Maximus32 and contributors, with LUNA changes by Danny Nunez, at revision `669acaa3838770481e4f9b5a708c133c3a4e7278`. The patch adds the Nexus bootstrap bindings, 64-bit ISO size validation and the English OSD handoff. The English setting uses the PS2SDK field-selection rule previously applied in PSBBN-MMCE, revision `a141be72790a5a03b1a2f8349aad224df899abc2`, under MIT. Neutrino retains its original notices and [AFL-3.0 license](licenses/Neutrino-AFL-3.0.txt). [Pinned Neutrino source](https://github.com/dnunezx/neutrino-luna/tree/669acaa3838770481e4f9b5a708c133c3a4e7278)
- The native loader and HDD boot setup use PS2SDK APIs. The selected SDK source revision is `0f8c56505148ac42fc1f4158d21aa0f61141d905`. PS2SDK retains its original notices and [AFL-2.0 license](licenses/PS2SDK-LICENSE). [Pinned PS2SDK source](https://github.com/ps2dev/ps2sdk/tree/0f8c56505148ac42fc1f4158d21aa0f61141d905)
- `kernel/nexus-pio.config` derives from the Linux 2.4.17 PS2 `defconfig-ps2`, with PS2 Ethernet and IDE DMA disabled and HDD and sound enabled. `kernel/modern-binutils.patch` adapts R5900 assembler compatibility changes from PSBBN-MMCE. Both follow the kernel's [GPL-2.0 license](licenses/Linux-COPYING). [Pinned PSBBN kernel reference](https://github.com/CosmicScale/PSBBN-Definitive-Patch-Kernel/tree/80b14105512ed6114c1defa8e9dee40679072874)
- OSDMenu by pcm720 and contributors is the HDD boot dependency. The Nexus boot setup uses PS2SDK APIs, informed by the OSDMenu installer at revision `a2b847a2d1b319483fe1fa84d4dc14493b7bbc6f`. [Pinned OSDMenu source](https://github.com/pcm720/OSDMenu/tree/a2b847a2d1b319483fe1fa84d4dc14493b7bbc6f)
- The dashboard extensions use interfaces checked against open-bn by Matteo Turri at revision `28088e111dfec94821314e0735d36f2d1bf4432b` and PSBBN Unbound research. LUNA's List view by Danny Nunez served as a visual reference. The hybrid disk layout was informed by Berion's APA-Jail A2 as used in CosmicScale's PSBBN Definitive Project, revision `77f0dcd7572bfdf075861c45dcf97d017b0e5898`. [Pinned open-bn source](https://github.com/MatteoTurri/open-bn/tree/28088e111dfec94821314e0735d36f2d1bf4432b) · [Pinned Definitive Project source](https://github.com/CosmicScale/PSBBN-Definitive-Project/tree/77f0dcd7572bfdf075861c45dcf97d017b0e5898)

- Apps Channel follows the discovery convention checked against [Open PS2 Loader](https://github.com/ps2homebrew/Open-PS2-Loader/tree/c533f939195847df1cd4d905f089aeb07300c72e). The native receiver uses PS2SDK `libelf-loader-nocolour` by Francisco Javier Trujillo Mata and PS2DEV, under [AFL-2.0](licenses/PS2SDK-LICENSE).
- The OPL binding adapts LUNA's ATA launcher under [AFL-3.0](licenses/Neutrino-AFL-3.0.txt). The PS2 core return hooks preserve their original licenses and notices.

- The MMCE kernel builder uses the separately supplied PSBBN-MMCE source at revision `a141be72790a5a03b1a2f8349aad224df899abc2`. The Linux configuration and dual-storage kernel patch are covered by the [GPL-2.0 license](licenses/Linux-COPYING).

Music Channel uses minimp3 revision `48e3a085f0e1a99446b34614e1e7f17f09dc2e82` under [CC0](vendor/minimp3/LICENSE) and the SQLite 2.7.2 interface. The card worker uses FatFs from the matching PsxCore build. Those dependencies retain their upstream terms.

The MMCE saved-library preview uses the pinned MMCE reference sources for its card driver. Install `mmce/refresh-all.sh` as `/opt0/bn/nexus/library/refresh-all` in a matching preview. Normal startup loads the saved catalog. Selecting Refresh Library queries the card. The v05 console refresh and reboot check is pending.

- Experimental Movie Collection playback uses FFmpeg 6.1.4 under its
  [LGPL-2.1-or-later terms](https://ffmpeg.org/legal.html) and compiler-rt
  18.1.8 builtins under [Apache-2.0 with LLVM exceptions](https://github.com/llvm/llvm-project/blob/llvmorg-18.1.8/compiler-rt/LICENSE.TXT).
  The build scripts pin source archive digests. The PCSX2 IPU patch adapts
  upstream GPL-3.0-or-later code from
  [PCSX2 `337daf7`](https://github.com/PCSX2/pcsx2/commit/337daf7ed9a1529da26abdcbef996407b8071145).
