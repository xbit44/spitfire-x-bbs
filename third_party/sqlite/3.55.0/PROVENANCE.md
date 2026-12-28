# SQLite 3.55.0 provenance

- **Component:** SQLite 3.55.0 canonical source and amalgamation
- **Purpose and owning adapter:** Private embedded storage engine for `sfx_storage_sqlite`; never exposed as a public or dynamic database ABI
- **Upstream project:** SQLite
- **Authoritative location:** <https://www.sqlite.org/download.html>
- **Release record:** <https://www.sqlite.org/releaselog/3_55_0.html>
- **Pinned version:** 3.55.0, release 2026-12-07
- **Source ID:** `2026-12-07 14:18:39 c63252be05c68d554991a6c822b67595ea358916c16f2c27d1c611000e56a985`

## Exact artifacts

| File | Bytes | Official SHA3-256 | Measured SHA-256 |
|---|---:|---|---|
| `artifacts/sqlite-src-3550000.zip` | 15,252,110 | `1f452f4ec87773effe57e6cb21a437383b90837d4ad68873de3cecca3c193f0f` | `253298B330BB5C78035DB3334610B7AAD3F03F92F6079A667AB22D58E3C91A8F` |
| `artifacts/sqlite-amalgamation-3550000.zip` | 3,076,745 | `d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214` | `C3408626159420E3096FF78825648787EB92E3E1250ECBAE1EA096CFEB1FD782` |
| `sqlite3.c` | 9,796,105 | `0ec0baba5c3f7d2a1b50193495f90d4336bf218d7d10ee29af0c7dedf16d3156` | `D16663A4682AED21B2E595C68D94758B94C1EFBA655636093CF18F12B4C1DF5A` |
| `sqlite3.h` | 699,967 | — | `40F64C4288BB9EC835D5F8926BFCBB610E715AF625D4041A4D82BEAAA3945ED6` |
| `sqlite3ext.h` | 39,547 | — | `48963ABFEFB41AC329EF9D706ACB5EADBA952A99A748285C9DED6B5E0942721B` |
| `LICENSE.md` | 3,829 | — | `C9053892D578840A196D588FF68BAA9BC0F5240EB215FB9CF91CD6B0B3209305` |

`sqlite3.c`, `sqlite3.h`, and `sqlite3ext.h` are byte-for-byte copies from the pinned amalgamation archive. The canonical source archive is retained for provenance and upstream-suite qualification.

## License and notices

SQLite identifies the primary source, tests, extensions, amalgamation, command-line shell, and listed utility code as public domain. The exact upstream `LICENSE.md` is retained beside the build input. No upstream patch is applied.

## Build and isolation

- Static private linkage only; the SQLite target is not exported.
- MSVC builds inherit the repository's static CRT policy and Win32/x86 requirement.
- Windows compilation retains the Windows 7 API and subsystem floor.
- Linux GCC and Clang builds are portability verification only.
- Final compile definitions are maintained once in the root `CMakeLists.txt` and checked by storage qualification tests.
- Final definitions: SQLITE_THREADSAFE=1, SQLITE_DQS=0, SQLITE_OMIT_LOAD_EXTENSION, SQLITE_OMIT_SHARED_CACHE, SQLITE_ENABLE_API_ARMOR, SQLITE_SECURE_DELETE=1, and SQLITE_LIKE_DOESNT_MATCH_BLOBS.
- Foreign keys and trusted-schema restrictions are explicitly enforced and verified per SFX connection rather than changing upstream compile defaults required by the canonical test suite.
- Extension loading and shared-cache support are omitted. Foreign keys, API armor, defensive connections, trusted-schema restrictions, strict validation, WAL/full synchronization, and local-path enforcement are applied by the adapter.

## Update policy

Review SQLite releases monthly and published critical security/corruption fixes within 72 hours. Version changes require a newly pinned official artifact, hashes and license evidence, full rebuild, upstream-suite run under SFX compile options, adapter/fault tests, Win32/x86 PE/import review, Windows 7/10/11 execution, and Linux GCC/Clang verification. Release builds perform no network dependency resolution.

## Approval

On 2026-12-27 xbit approved SQLite 3.55.0 for private b35-rc16 after the independent three-platform RC15 comparison. Qualification of the final packages and field acceptance are separate.
