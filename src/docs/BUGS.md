# Doom Legacy bugs, unfinished stuff and excuses

- Network code works for joining a server, playing and downloading missing files, but it is not complete and has only been tested with the Doom IWADs. See `TODO.md`.
- Doomlegacy.exe can't build glbsp nodes itself but expects them; nodes are built in-process with ZDBSP when a map has none.
