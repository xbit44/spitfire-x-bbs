REM SFLOGOFF.BAT - Spitfire-X BBS
REM Replaces the post-call role of the original Spitfire SFINIT.BAT.
REM After the completed caller log entry, including Quick Logoff and disconnects.
REM A shared background queue runs one script at a time. Limit: 60 seconds per run.
REM Working directory: the BBS root. No caller arguments or terminal input.
REM Use foreground commands. Keep a copy of your changes. No restart needed.
REM Remove the first REM from the example below to test.
REM @echo logoff>>Logs\sflogoff-test.txt
