# DeuceSSH source and build

- Upstream repository https://github.com/RealDeuce/DeuceSSH
- Stable release 1.1.0 (https://github.com/RealDeuce/DeuceSSH/releases/tag/1.1.0)
- Commit 98f8f733785a82e2d48ca04f065a55459160d2f3
- Source archive third_party/deucessh/98f8f73/artifacts/DeuceSSH-98f8f73.zip
- Archive SHA-256 b2fc4cf29eddf6e6651653d4ac28fa852f94e1d18a884ef38585dbe10c45fb29

Windows builds the upstream source. Linux and FreeBSD apply the POSIX host-key file-stream adapter in third_party/deucessh/98f8f73/patches/posix-key-stream/. The adapter preserves SFX host-key ownership checks and uses the upstream parser and writer. All three platforms use the upstream stream and window handling.

The upstream LICENSE.md includes BSD-2-Clause terms and the bundled libcrux and Eurydice notices. The libcrux notice is also supplied separately.
