# DeuceSSH source and build

- Upstream repository https://github.com/RealDeuce/DeuceSSH
- Stable release 1.0.0 (https://github.com/RealDeuce/DeuceSSH/releases/tag/1.0.0)
- Commit 974ee8377925a0481f59527cf46fabb1b4b248e3
- Source archive third_party/deucessh/974ee83/artifacts/DeuceSSH-974ee83.zip
- Archive SHA-256 a9d978b0c0620de51642df57058cdd255b0c503206dc0719196dd8804ee0071e

Windows builds the upstream source. Linux and FreeBSD apply the POSIX host-key file-stream adapter in third_party/deucessh/974ee83/patches/posix-key-stream/. The adapter preserves SFX host-key ownership checks and uses the upstream parser and writer. All three platforms use the upstream stream and window handling.

The upstream LICENSE.md includes BSD-2-Clause terms and the bundled libcrux and Eurydice notices. The libcrux notice is also supplied separately.
