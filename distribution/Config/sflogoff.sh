# sflogoff.sh - Spitfire-X BBS
# Replaces the post-call role of the original Spitfire SFINIT.BAT.
# After the completed caller log entry, including Quick Logoff and disconnects.
# A shared background queue runs one script at a time. Limit: 60 seconds per run.
# Working directory: the BBS root. No caller arguments or terminal input.
# Use foreground commands. Keep a copy of your changes. No restart needed.
# Remove the leading # from the example below to test. Use LF and mode 600.
# echo logoff >> logs/sflogoff-test.txt
