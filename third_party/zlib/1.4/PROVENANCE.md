# zlib 1.4 provenance

- Upstream project: https://www.zlib.net/
- Upstream release: https://github.com/madler/zlib/releases/tag/v1.4
- Source archive: `artifacts/zlib-1.4.tar.gz`
- Published/retrieved SHA-256: `02DD159783677A749C04ADBDD02B55B8A2BCC7E054F51B76B549199A916AD584`
- Release date reported upstream: 2026-11-04
- SFX use: statically linked DEFLATE support for the pinned libarchive build.

The source archive is retained byte-for-byte. The build extracts it only into
the generated build tree, verifies the SHA-256 before extraction, and disables
the shared library, examples/tests, and installation outside that generated
tree.

The upstream license is copied verbatim in `LICENSE.txt`.

Retrieved December 27, 2026. Verified against the upstream GitHub release asset digest. The optional host library and the separate NewsWire-X program have their own version records.
