# Spitfire-X BBS

Spitfire-X is a bulletin board system for Windows, Linux, and FreeBSD, inspired by Mike Woltz’s original SPITFIRE BBS. It supports Telnet and SSH, messages, file transfers, FTN networking, QWK offline mail, and native Doors. DOS Doors are supported on Windows, Linux, and FreeBSD. Compatible terminals can display BIG and IGS artwork.

## Download the public beta

### Install or upgrade

Download your platform package from [GitHub Releases](../../releases) and open
the **README.txt** at the top of the extracted folder. Pick the guide below
for the install or upgrade commands.

- [Windows install](docs/sysop/get-ready.html#windows-first-run) and [upgrade](docs/sysop/updates-help.html#windows-update)
- [Linux install](docs/sysop/linux-controls.html#first-run) and [upgrade](docs/sysop/linux-controls.html#update)
- [FreeBSD install](docs/sysop/freebsd-controls.html#install) and [upgrade](docs/sysop/freebsd-controls.html#upgrade)

### Build from source

Use the matching source archive and the pinned inputs in the [Windows and Linux build guide](distribution/BUILDING.txt) or the [FreeBSD build and staging guide](distribution/freebsd/BUILDING.txt). See the [third-party notices](distribution/ThirdParty/) and [MIT license](LICENSE).

## Features

- **CP437 and UTF-8 callers** — SFX checks the terminal at login. Use **Y** then **G** (Graphics) to select **6** Auto, **7** CP437 or **8** UTF-8. [Caller settings](docs/sysop/callers-chat.html#terminal-encoding)
- **Door translation** — Keep classic ANSI artwork readable on UTF-8 calls. Enable **Translate Character Set** for CP437 games, including those reached over RLogin or outbound Telnet. Leave it off for a Door that handles its own encoding or sends binary files. [Translation guide](docs/sysop/doors.html#translate-character-set)

- **Caller graphics** — Choose ANSI, ASCII, IGS, BIG, or APC. Enter at login selects ANSI. On all three platforms, use the number shown for your format. [Display formats and artwork](docs/sysop/customization-reference.html#files)
- **Library Vault** — Browse text, BIG, IGS, and image artwork. Compatible terminals can open JPEG XL directly. [Library Vault guide](docs/sysop/customization-reference.html#library-vault)
- **Door games** — Run native and DOS Doors, and import setup settings for supported DOS games. Windows Setup leaves existing Guess installations alone and omits this starter on fresh installs. On Linux and FreeBSD, bundled SFX Guess r2 offers ANSI, BIG, and 256-color DDO F/X with sound, themes, and mouse controls on compatible terminals. [Door setup](docs/sysop/doors.html)
- **Terminal Sysop tools (Linux and FreeBSD)** — Use `sfx-top` to monitor live nodes and start, stop, or restart the BBS. Open `sfx-config` to edit board settings and manage caller accounts. Both work from a local terminal or over SSH. [Linux guide](docs/sysop/linux-controls.html#terminal-sfxconfig) · [FreeBSD guide](docs/sysop/freebsd-controls.html#terminal-sfxconfig)
- **Finger** — Query who’s online, board statistics, and the SFX version from a Finger client. The service is off by default and supports a configurable TCP port. [Finger setup](docs/sysop/get-ready.html#finger)
- **Update checks** — Use **Help > Check for updates** in the desktop or browser Control Panel to look for public releases, including betas. [Update help](docs/sysop/updates-help.html)

Optional SFX Doors and their installation guides are listed in the [Door catalog](doors/README.md).

![Spitfire-X BBS Windows Control Panel](screenshots/windows-control-panel-v1.0.0b1.png)

## About SFX

**Owner:** xbit @ [x-bit.org](https://x-bit.org/info)<br>
**Co-Authored-By:** `OpenAI Codex (GPT-6.3 Astra)`

Spitfire-X was born out of a love for Mike Woltz’s [original SPITFIRE BBS](https://x-bit.org/spitfire/). Our goal was to recreate the look, feel and simplicity that made SPITFIRE special, while bringing it into the modern era with today's technology.

Written entirely from the ground up, Spitfire-X carries forward Mike’s vision with the features, security and cross-platform support expected of a modern BBS.

If you ran a SPITFIRE board back in the day, we hope firing up Spitfire-X feels like coming home.

*In memory of Mike Woltz (1945–2022), creator of SPITFIRE BBS.*
