Spitfire-X BBS @VERSION@ for FreeBSD amd64

This README covers the prebuilt FreeBSD package. For a source build or a
package staging install, see distribution/freebsd/BUILDING.txt in the SFX
source tree.

Display/menu changes
Compared with spitfire-x-1.0.0b34-freebsd-amd64.tar.gz

Changed stock screens
  display/your.ans  ANSI     G now reads Graphics & Encoding.
  display/your.asc  Text     G now reads Graphics & Encoding.
No added or retired screens. No security-specific changes.

Setup preserves your artwork. Back up your local files. Compare these
copies in the update archive with the two files above. Merge the label
or deliberately replace the local files if you want the stock screens.
  Display-Updates/display/your.ans
  Display-Updates/display/your.asc

SFX draws the Graphics & Encoding choices, chat borders and archive viewer.
From Your Info / Settings use G instead of the old separate U command.
Choose 6 Auto, 7 CP437 or 8 UTF-8. Match your terminal. Press Q to return.
An older screen labeled Graphics still works.

NewsWire-X RSS security update
After updating, open the Door from your menu. Select an HTTPS feed,
press R to refresh, then open the feed and an article.
Check the results for your Door folder. Setup checks NewsWire-X-RSS,
the short newswire folder and saved native paths under Doors. Unix uses
lowercase paths. Verify wrappers and external locations manually.
Stop SFX, management and all Doors. Back up the board and run the normal
upgrade. Setup updates recognized stock NewsWire-X RSS programs and the
November CA bundle separately. It keeps your feeds and settings. If you
removed a file, Setup leaves it removed. Review custom programs, custom
trust files and alternate locations before enabling the Door. Check an
HTTPS feed and an article. See the Sysop Wiki under Doors for details.
For manual repairs see optional/newswire-x-rss. The supplied program uses
Mbed TLS 3.6.8 (CVE-2026-115490). The new CA file is dated 2026-12-03.

Requirements
Use FreeBSD 15.1 amd64, Python 3, and a private directory owned by your
normal account on local UFS or a local ZFS dataset. SFX uses base OpenSSL.

Run directly from the archive
-----------------------------
For a new board, extract into an empty directory on local storage as
the normal board account. Keep the whole payload folder, including its
hidden files. From the extracted version folder:

    cd payload
    ./spitfire-x --print-url

Open the private link, finish setup and choose Start BBS. This directory
is now your live board. Keep it when cleaning up downloads. The launcher
opens local management and writes logs and state under this board.
It does not install system services. No chmod or installer is needed
with a normal tar extraction. Keep the board and private folders at
0700. Help under docs may use 0755 for folders and 0644 for files.
Keep docs owned by the board account and deny writes by others.

To upgrade, stop the BBS and management. Extract the newer package
elsewhere. Run its install.py with --prefix pointing to your original
board directory (including payload if used), first with --check and
then with --upgrade. Never extract an update over a working board.

The spitfire-x and sfx-top launchers use /bin/sh. The terminal console,
settings and preparation tools still need Python 3.9+ with curses.
Use Ctrl+G in place of Esc to go back over a remote terminal.

Optional LAN controls
---------------------
Finish setup locally. Under Security > Web Access, choose the numeric
IP of one interface and a free HTTPS port. Enter Approved IPs and
networks one per line, up to 32. Start with one trusted computer.
192.168.10.0/24 permits the entire subnet. Use a network address with
zero host bits. Host names, wildcards and /0 are refused. Check the
certificate fingerprint locally. LAN sign-in requires the SU Password.
Local controls stay available. Telnet and SSH callers still use numeric
IPv4 only. A host name such as localhost will fail in those fields.

For optional rc.d startup, see MANUAL-INSTALL.txt.

Fresh install using the installer
Extract this TAR outside the board directory. From the extracted folder run:

    python3 install.py --prefix "$HOME/sfx-freebsd"

Open the one-time Control Panel link printed by the installer. Complete
Set Up Your BBS, then choose Start BBS. To get a new link, run:

    "$HOME/sfx-freebsd/spitfire-x" --print-url

Use 127.0.0.1 for local callers. Use the LAN address or 0.0.0.0 for callers
on the LAN. Caller SSH uses a separate port.

Open the Control Panel from another computer
Forward the port from the printed URL through SSH. Replace PORT, ACCOUNT,
and HOST. Then paste the complete one-time URL into the browser.

    ssh -N -L 127.0.0.1:PORT:127.0.0.1:PORT ACCOUNT@HOST

Upgrade an existing FreeBSD board
Stop the BBS and close management. From the extracted newer package run:

    "$HOME/sfx-freebsd/spitfire-x" --stop-management
    python3 install.py --prefix "$HOME/sfx-freebsd" --check
    python3 install.py --prefix "$HOME/sfx-freebsd" --upgrade

The installer prints the path to the verified pre-upgrade snapshot under
backup/installer. Use the launcher to reopen management. To undo an
upgrade, stop management and run install.py with --prefix and
--restore-snapshot SNAPSHOT_FILENAME.

Sysop Console
Complete first-time board setup in the Control Panel. From the installed
board folder, run ./sfx-top or ./sfx-config in a terminal or SSH session.
Press S in the dashboard to open Settings and D in Settings to return.
Use B for BBS Controls in the dashboard. Settings and the paired console need
Python 3.9 or newer with curses. The installer requires Python 3.8 or newer.

Files and offline mail
Use File Menu for transfers. Use Message Menu > QWK / Offline Mail for QWK
downloads and REP uploads over ZMODEM. Match your reader's board ID to SFX.

Starter doors
Fresh boards include SFX Guess a Number, NewsWire-X RSS, and X-Gate Game
Server. Upgrades preserve the existing doors and menu. Local starters use
Socket I/O and DOORDROP.INI in the node directory. X-Gate uses RLogin.
DOS doors use the optional libDOSBox component in bin/tools. This build
uses revision 2324ce7b for DOS SHARE and byte-range locking. Keep multiple
callers disabled unless the game supports simultaneous play. Use a local
filesystem with working locks. Back up shared game files before testing.
If a Telnet caller hangs up during Stop BBS, the board now tolerates a
reset when restoring the DOS socket setting. Other cleanup errors still
require attention. See the
FreeBSD Sysop Wiki for COM1 setup, drop-file paths, and the current ANSI
speed. For held caller uploads, open File Manager and choose Held Uploads.

See docs/sysop/freebsd-controls.html for the FreeBSD guide. The matching
source archive includes the native transfer helpers and starter door
sources. Third-party notices are under docs/thirdparty.

Management command reference
----------------------------
Use the board account. From the installed directory run:

    ./spitfire-x                    Open setup or reconnect to management
    ./spitfire-x --print-url        Request a private sign-in link
    ./spitfire-x --status           Read PID, port and BBS state
    ./sfx-config                    Open terminal settings after setup
    ./sfx-top                       Open the dashboard
    ./spitfire-x --stop-management  Close idle management after Stop BBS

Setup leaves the BBS stopped. Use Start BBS to accept callers. To exit,
choose Stop BBS, then Shutdown SFX in the local browser. Closing a tab
leaves the process running. Busy boards and services can refuse shutdown.
Use ./prepare-sfx explicitly after moving a stopped board.

The management process appears as sfxweb in ps. Status returns 0 if
reachable and 1 if unavailable. An unreachable interface does not prove
that every process stopped. Keep one-time links private.

A POSIX shell wrapper for a prepared board can use:

    #!/bin/sh
    set -eu
    cd /absolute/path/to/board
    board=$(pwd -P)
    exec "$board/bin/sfxweb" --launch --root "$board" --tzdata "$board/bin/tzdata" --print-url

Use bin/sfxweb --status --root "$board" for native status.
Use bin/sfxweb --stop-management --root "$board" for shutdown.
Successful commands return zero. Check stderr on failure.
To run management in the foreground on a stopped board, use:

    bin/sfxweb --root "$board" --tzdata "$board/bin/tzdata" --port 0

WEB_READY shows the port. Request a link from a second terminal.
bin/sfxruntime --root "$board" --tzdata "$board/bin/tzdata" --development-console
is for development. Never run it beside management. bin/sfx-top is the
dashboard backend. bin/tools/sfxfiletransfer and sfxqwktransfer use
internal protocols. Let SFX start them.

Check logs/system.log for startup and listener activity. Check private
logs/web-start.log and Linux logs/browser-launch.log for diagnostics.
Redact URLs before sharing. Use a private local path without symlinks.
SFX checks writes, flushing, atomic replacement and locking. A local lock
test cannot prove that network storage supports SQLite WAL shared memory.
Keep data/sfx.db local. Never open one live database from multiple hosts.
