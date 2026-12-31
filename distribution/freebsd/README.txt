Spitfire-X BBS @VERSION@ for FreeBSD amd64

This README covers the prebuilt FreeBSD package. For a source build or a
package staging install, see distribution/freebsd/BUILDING.txt in the SFX
source tree.

Updating from b36 to b37
Extract the whole download into an empty folder outside the board.
Read the Sysop Wiki before installing. Open
payload/docs/sysop/wiki.html.
After installation use Help > SFX Wiki or open docs/sysop/wiki.html.

Stop the BBS and wait for Doors and scheduled jobs to finish. Stop
management and any separate mailer. Back up the entire stopped board,
including local documentation. Follow Upgrade an existing FreeBSD board below.
Check the existing board with --check before --upgrade. Keep the
verified snapshot path in case you need to undo the update.

After startup, check the version and BBS Health Check. Try an existing
login, a Door and a file transfer. Review Live Logs and the next backup.
Setup keeps edited Wiki pages. Search uses the supplied index, so an
older article can differ. Choose Read matching text in search results
or compare the article in the extracted guide before merging local notes.

Display & Menu Changes
Compared with spitfire-x-1.0.0b36-freebsd-amd64.tar.gz
No stock ANSI or ASCII display changes in this release.
Generated menus keep the b36 commands. No screen edits are needed.
Stock screens are in payload/display/. Installed screens are in display/.
Keep custom artwork. To restore a stock screen, back up your files
first and copy only the matching .ans and .asc files for that screen.

NewsWire-X RSS
Check your Door path and any custom CA bundle. The installer updates
recognized stock files and leaves custom copies for review. For manual
repair read optional/newswire-x-rss/README.txt.
After restarting, select an HTTPS feed, press R and open an article.
If verification fails, keep the Door disabled while checking the program,
CA file and system clock. See Doors in the Sysop Wiki.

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

    python3 install.py --prefix "$(realpath "$HOME")/sfx-freebsd"

Open the one-time Control Panel link printed by the installer. Complete
Set Up Your BBS, then choose Start BBS. To get a new link, run:

    "$(realpath "$HOME")/sfx-freebsd/spitfire-x" --print-url

Use 127.0.0.1 for local callers. Use the LAN address or 0.0.0.0 for callers
on the LAN. Caller SSH uses a separate port.

Open the Control Panel from another computer
Forward the port from the printed URL through SSH. Replace PORT, ACCOUNT,
and HOST. Then paste the complete one-time URL into the browser.

    ssh -N -L 127.0.0.1:PORT:127.0.0.1:PORT ACCOUNT@HOST

Upgrade an existing FreeBSD board
Stop the BBS and close management. From the extracted newer package run:

    "$(realpath "$HOME")/sfx-freebsd/spitfire-x" --stop-management
    python3 install.py --prefix "$(realpath "$HOME")/sfx-freebsd" --check
    python3 install.py --prefix "$(realpath "$HOME")/sfx-freebsd" --upgrade

The installer prints the verified snapshot path under backup/installer.
Keep that path. Use the launcher to reopen management.

Undoing an update
Stop the BBS and management again. From the extracted update package,
set board to your installed folder. Replace SNAPSHOT with the exact
snapshot filename printed by the installer.

    board="$(realpath "$HOME")/sfx-freebsd"
    python3 install.py --prefix "$board" --restore-snapshot SNAPSHOT

The installer saves the replaced board in a sibling folder. Keep both
copies until you have checked startup, callers and mail. Leave backup/
in place. If the check fails, keep the message and your original backup.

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
logs/web-start.log for management startup diagnostics.
Redact URLs before sharing. Use a private local path without symlinks.
SFX checks writes, flushing, atomic replacement and locking. A local lock
test cannot prove that network storage supports SQLite WAL shared memory.
Keep data/sfx.db local. Never open one live database from multiple hosts.
