# Third-Party Components

Only approved external libraries/components may be placed here.

For every component, record:

- exact name, source location, version/commit, and upstream project;
- copyright, license, notices, attribution, and redistribution obligations;
- source/binary provenance and integrity information;
- dependencies and build instructions;
- Win32 x86, Linux x86-64 and FreeBSD amd64 impact;
- security/maintenance status;
- isolation/API boundary and reason for inclusion;
- approval record.

Do not place unreviewed third-party source or binaries here. Presence of historical third-party material under read-only `reference\` is not approval to reuse or redistribute it.

Synchronet-derived/adapted code additionally requires a compatibility and redistribution review. See distribution/ThirdParty/notices for the included notices. SFX is not a Synchronet fork.

Examples of approved components

- `libsodium/1.0.23`: the bundled password library uses the official 1.0.23 source. See [the build and license details](libsodium/1.0.23/PROVENANCE.md) for platform options and the ISC notice.
- `seclists/2026.1`: exact reviewed Strong-mode 10,000-password resource and MIT notice; it is hash-verified before use and has no runtime updater.

See CMake recipes and manifests for pinned inputs and linkage. Each platform includes THIRD_PARTY.txt and matching notices.
