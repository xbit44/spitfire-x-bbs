NetMail Center for Spitfire-X BBS v1.0.0b8

Install or upgrade SFX before installing this optional Door. The Windows ZIP
and Linux TAR marked Door-only each contain one folder, the program, its ANSI
artwork and this guide. Install the package for the computer hosting the BBS.

Windows x86
Extract the NetMailCenter folder into the board's Doors folder. The command
line is netmailcenter.exe.

Linux x86-64
As the board account, extract the Door-only TAR into the board's doors folder.
For the default installation:
  tar -xzf NetMail-Center-1.0.0b8-Door-only-Linux-x86_64.tar.gz -C "$HOME/sfx/doors"
The start-up directory is doors/netmailcenter. The command is netmailcenter.

The included users and data directories start empty. When upgrading an
existing Door, keep those directories, the board settings and the menu key.
Replace only the program, netmail.ans and README.txt while the Door is idle.

Register the Door once in the Windows or Linux Sysop configuration
1. Windows: in Doors / Main Doors, if a category such as "1 Main" is open,
   click Back. Click All Configured Doors, then Add Door. Adding the Door
   here saves its settings without giving it a numbered Door Menu entry.
   Linux Web: on the Doors / Main Doors page, open More Actions and choose
   Add Unplaced / Event Door.
   Name the Door NetMail Center and set its unique code to NETMAILCENTER.
2. On the Program tab in Windows, change Program Type from DOS program to
   Native program first. The I/O Method list updates. Choose Standard
   input/output. On Linux, also use a native program with standard I/O.
   Set the startup folder to Doors\NetMailCenter on Windows or
   doors/netmailcenter on Linux (relative to the board). Enter just the
   program name shown above in the command line. Choose DOORDROP.INI and
   Node Directory or Temporary Directory. Leave Run using command shell
   unchecked. Enable the Door and set its access level for your callers.
3. Under Doors / Menu Doors, choose Add Command and add NetMail
   Center to the Message Menu.
   Use N if free, otherwise choose another available key. Save the changes.
   If you use custom Message Menu artwork, you can add the chosen hotkey to it.
4. In FTN Networking, each enabled network can have a Local nodelist file.
   Use an extracted text nodelist. A caller can enter an address even when a
   network has no nodelist. Set up the normal hub route before sending mail.

Caller keys
W lets you choose a network for manual entry, or enter A to address mail
from your saved contacts. Selecting a contact here opens the Subject prompt.
A on the main menu opens the caller's Address Book.
N browses the nodelist. Q returns to the Message Menu. At the opening menu,
press the letter. At numbered lists and text prompts, press Enter to submit.
Lists use the board colors and caller's light-bar preference on ANSI 80x24
screens. Up/Down highlights a row and Enter opens it. Q or Escape goes back
one screen. In numbered mode, Enter at an empty selection goes back.
Type / followed by a BBS, Sysop, network name or address to filter a list. Type / on its
own to clear the filter. Use N and P to move one page at a time.
The address book can add, list, remove or write to contacts. Save inbox
sender lists distinct remote senders from up to 512 visible inbox headers.
The selected address opens the ordinary SFX message editor. Saving there
queues the message for normal SFX routing and returns to NetMail Center.
Confirming an editor abort also returns to the Door. Choose Q on the Door's
main menu to return to the SFX Message Menu.
Direct dialing is parked.

Backup and test
Back up users alongside the SFX database. Each .add file belongs to the
stable SFX account key. Callers with the same display name keep separate
books. The data folder is private session workspace. Original nodelists stay
where configured. For a check, save one test message, confirm the Door menu reopens, and
verify receipt at the destination BBS.
