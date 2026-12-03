# minimp3 input

Upstream: https://github.com/lieff/minimp3

Revision: `48e3a085f0e1a99446b34614e1e7f17f09dc2e82`.
`minimp3.h` SHA256: `eb4b44812cfe77a358aa1820462cc877473a8d97206009ebecd18b60a123875a`.

Header and CC0 license are unchanged. Nexus selects the MP3-only scalar build
in its own translation unit. The kit-only fixed-width integer header lives
under `tools/media/compat`; host compilation uses the host's standard header.
