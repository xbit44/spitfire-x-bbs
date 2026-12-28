# libarchive 3.8.12 provenance

- Upstream project: https://www.libarchive.org/
- Upstream release: https://github.com/libarchive/libarchive/releases/tag/v3.8.12
- Source archive: `artifacts/libarchive-3.8.12.zip`
- Published/retrieved SHA-256: `5E147A7C090CADB9E4750CF943E2E021F4F5FDE8FD4BF8E0917D05306445082C`
- Release date reported upstream: 2026-12-22
- SFX use: statically linked ZIP/Zip64 creation and inspection through the
  libarchive API. Upstream command-line programs are disabled and are not
  packaged.

The release ZIP is retained byte-for-byte. CMake verifies SHA-256 before
extraction. Bundled builds enable ZIP with zlib and platform character
conversion. FreeBSD may select libarchive 3.8.12 or newer if it passes
the ZIP read/write check. Windows, Linux and FreeBSD binary packages
for this candidate use the bundled copy.

The license summary comes from upstream COPYING. Individual source
notices apply.
