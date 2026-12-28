# curl 8.24.0

Unmodified upstream source, release 2026-12-09, retrieved 2026-12-27 over
certificate-verified HTTPS from https://curl.se/download/curl-8.24.0.tar.xz.
SHA-256: `FC2186817A3966CC99567DA5D7284BCD5ED0538D654A634F666EBEEEEBE4B174`.
This is the recorded intake identity; no independent signature verification is
claimed. Archive includes complete COPYING (curl permissive license), shipped
with the owner package. Source is preserved offline and hash checked by CMake.

One build-local integration patch in `cmake/SfxBotGateTLS.cmake` replaces
`keylog_file_name = getenv("SSLKEYLOGFILE");` with a NULL assignment in
`lib/vtls/keylog.c`. This disables creation/writing of optional TLS secret logs,
including when the process inherits that debugging environment variable.
No certificate-validation or TLS-protocol code is changed. Upstream source
archive stays exact. A changed upstream patch context fails configuration.
The archive SHA-256 matches the curl-8_24_0 release asset on GitHub. The integration patch affects only the build tree.

Build: MSVC v143 Win32 static /MT, Windows 7 target, HTTP-only libcurl with
OpenSSL 3.5.8. No curl executable, DLL, proxy, native CA store, CA filesystem
fallback, auth, cookies, netrc, HSTS, alt-svc or OpenSSL configuration autoload.
BotGate, update checks and ClamAV use HTTPS. The FTN EchoList reader retains its explicit HTTP option. Embedded URL credentials are disallowed.
Threaded resolver; 3-second connect, 30-second whole transfer, 3-second stalled
transfer, cancellation and 16-MiB size bound. Not an inbound TLS service.
Upstream INSTALL.md supports Vista/Server 2008 minimum; that is a compatibility
claim, not evidence of our genuine Windows 7/10 execution.

Linux and FreeBSD also support the pinned build with their selected OpenSSL backend. The FreeBSD system curl option is separate. Its system libraries are maintained by the host.
