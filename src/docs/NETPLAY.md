# Netplay design

Decisions taken on 2026-12-25, and the work that follows from them. Update this file when a step is
finished or a decision changes.

## Decisions

### 1. Lockstep, with a server

The server collects every player's input, sends the full set out once per tic, and every machine
(server and clients) runs the whole game from those inputs. This is what 1x does.

- A client spawns the map, runs all game logic and draws its own world. No object state is sent in play.
- A client runs a map tic only when the server's inputs for that tic have arrived.
- The server stays the authority: it accepts joins, holds the settings (netvars), kicks and pauses,
  and decides what goes into each tic.

Why: 2x's simulation already replays demos tic for tic, it has savegame join and the 1x consistency
check and repair, and a client needs the whole game state to be able to take over as host (below).

Rejected: replicating state from server to clients. It needs sync code for every object, sector and
effect, and leaves a client without enough state to become the host.

Accepted costs: a client's controls lag by its round trip, and any non-determinism splits the game.

### 2. Two ways to host

| | Hosted by a player (casual) | Dedicated server (owner-run) |
|---|---|---|
| Who sets the rules | Whoever hosts | The server owner |
| If the host goes away | Another player takes over (host migration) | The game ends |

The server owner can set the server up the way they like. Friends playing casually should not lose
their game because the host left.

## Rules that keep host migration possible

- Every machine holds the complete game state. Nothing the game logic needs may exist only on the
  server: players, monsters, scripts (ACS, FraggleScript), hub saves, random number state.
- `game.server` means "has authority over the session", never "runs the game logic".
- Everything that changes the game reaches every machine in the same order as the tic inputs
  (one reliable, ordered channel).
- Settings that affect play are netvars, so a new host already has them.

## Work, in order

1. **A new game stays in sync** (Doom, one server, clients present from the start). *Done.*
   Checks: ctest `enet_worldsync_patrol` and `enet_worldsync_combat`
   (`tests/parity/run_enet_worldsync.py`): every player, monster and the random number index are the
   same on every machine on every tic. Both run on one computer; machines on different platforms
   have not been compared.
2. **Joining and leaving a running game.** *Done* for Doom during a level.
   - The server sends a snapshot marker and the savegame. The joiner holds everything that arrives
     after the marker (tic inputs, roster, netvars, kicks, suicides) until the savegame has loaded,
     then applies it in order and so catches up.
   - A savegame holds the exact simulation state: actor heights and counters, the order of the
     sector, blockmap and monster lists, waiting respawns, and the random number streams (save
     format 4; older saves are refused).
   - A player who is kicked or drops is taken out on every machine before the next tic.
   - The game keeps running while someone joins (decided 2026-12-25; 1.x pauses instead). The
     others are told who joined and who left.
   - Checks: ctest `enet_worldsync_join` and `enet_worldsync_kick`, and `save_exact` (a loaded game
     goes on tic for tic as the one that was saved), `random_gtest`.
3. **Map changes.** *Done* for Doom: exit, intermission, the next level, the end of the game.
   - The server sends tics during intermissions and finales too, and every machine runs them.
   - Pressing fire or use between levels is a vote to skip, shown as "1 of 3 want to skip". The next
     level comes when every player has voted, or after `intermissiontime` seconds (server setting,
     default 15, 0 waits for everyone). Bots and players who joined meanwhile have no vote. A lagging player's last shots do
     not count: nor does a button held since before the level ended. This
     departs from 1.x on purpose (decided 2026-12-25): there, one player's press skips for all. Story
     screens use the same vote, and keep their own timing.
   - The server's `exitlevel` and `map` commands are sent to the clients and happen on every machine.
   - Someone who joins between two levels gets the game once the next level runs, and spawns on the
     map the others are on.
   - A dedicated server counts the intermission without loading its pictures.
   - With `exitmode 2` (players leave one by one) a netgame has no intermission.
   - Checks: ctest `enet_worldsync_maps`, `enet_worldsync_warp`, `enet_worldsync_vote` and
     `enet_worldsync_vote_late`.
   - Not tried: the story screens between Doom 2 clusters, and hubs (step 5).
4. **Loss, delay and failure.** Test with packet loss and jitter. Turn the consistency check into a
   test: no faults over a long game. Then decide whether `sv_netrepair_enforce` can default to on.
   - **Started.** `DL_NETSIM="delay jitter loss"` puts `parity/udp_proxy.py` between the clients
     and the server in the worldsync runs. ctest `enet_netsim_*` runs them at 150 ms, 80 ms of
     jitter and 10% loss each way; 60/40/5 and 400/20/2 were also run by hand.
   - Found and fixed this way: the connect timeout was counted in milliseconds as if they were
     tics; ENet gave up on a lossy link after five lost resends (now 10 to 30 s of silence);
     headless netgames ran on a virtual clock, so their timeouts meant nothing; a clump of inputs
     kept only the last one, losing taps (now queued, `cmdqueue.h`); and presses still waiting
     from the level counted as votes to skip.  So did, now and then, the shots of a player who heard
     more than 7 s late that the level had ended: a repeated input says how old it is in one byte,
     and "255 tics or more" was read as 255.
   - Long game: `enet_worldsync_long` (three clients, 3000 tics, several maps) and every other
     worldsync run fail on a consistency fault. None so far, also run by hand at 150/80/10 and
     400/20/2. Breaking a game on purpose (`kill 1`, server only) does raise faults.
     The first run of this found false faults: a client took its checksum when it sent its next
     input, by which time a suicide or kick message could have changed the world. It now takes it
     as the tic ends, like the server.
   - **Repair** (`sv_netrepair_enforce`, on by default): ctest `enet_worldsync_repair_nudge`,
     `enet_worldsync_repair_massacre` and `enet_netsim_repair_massacre` spoil one client's game
     and require it to end up identical again without a kick. It got one instead, for two reasons:
     reports sent before the repair arrived each counted as a new fault, and one matching tic
     forgave a fault, so repairing the players alone never escalated to resending the game.
     2x now differs from 1x in both: a client's reports are not looked at while it is being
     repaired (up to 60 s), and a fault is forgiven only after 5 s of matching tics.
   - **No waiting for resends** (`ticstream.h`). The server's tics travel unreliably, each packet
     repeating every tic the client has not acknowledged, and a client's inputs repeat the last
     six. Events that change the game stay reliable, stamped with the tic they follow, so they
     still land between the same two tics everywhere.
   - **A lost event holds back only what comes after it.** Tics, inputs and acknowledgements go on
     a channel of their own, because ENet delays everything behind a lost reliable packet on the
     same channel until it has been resent. A tic can therefore overtake an event, so each tic says
     how many events come before it, and waits until they have arrived.
   - **Repeats cost little.** Within a packet each tic is sent as what differs from the one before,
     as most players press the same from one tic to the next. Measured with 32 players (29 of them
     bots, about 150 ms ping): 4175 bytes a packet before, 787 after.
   - **Tics run on an even beat** (`playout.h`, console variable `smoothnet`, on by default). A
     client notes how late each of the last 105 tics came, runs them just late enough that all but
     two would have been in time, and looks for them between its own tics too. That costs about as
     much delay as the connection is uneven, at most 6 tics (171 ms), and next to nothing on an even
     one. The delay follows the connection by running the game up to 5% slower or 2.5% faster.
     `enet_worldsync_smooth` (60 ms, 60 ms of jitter, 2% loss each way) counts the tics that come
     well off the beat: 6 of 549, against 273 with `smoothnet Off`.
   - The evidence so far is with every machine running the same Linux build.
   - **Your own view turns at once** (`LocalView`): a client's screen is drawn at the angle it has
     asked for, not the body's, which follows a round trip later. Shots still go where you looked
     when you fired, as the angle and the button travel together. Moving still waits.
5. **Heretic, Hexen, deathmatch, bots, splitscreen.** Floating-point game logic has to be checked
   for equal results across platforms.
6. **Host migration.** *Done* for Doom co-op (`net/n_migrate.cpp`).
   - `sv_hostmigration`: Auto (default) is on for a game hosted by a player and off for a dedicated
     server, whose game ends with it.
   - While all is well the server names a successor and tells every client its address and port.
     Only a client that is in the game can be named; one still loading follows the new host. The
     client the host names with `sv_nexthost` (name or number; "Next host" in the server options menu)
     comes first; else the lowest round
     trip to the host, where pings within 30 ms count as equal and go by player number.  Each
     client gets a private key to its own players, the successor all of them.
     A player more than 2 s behind the host is passed over while anybody keeps up: taking over,
     it would take everybody back in time.
     A change of successor is made so that no two machines can both think it is them, however far
     one has fallen behind, and so that one of them always does (`successor.h`, where the rules
     are played against random delays in `successor_gtest`).  One successor holds the place: the
     one everybody knows as next, or before there is one, the first told; it keeps it until
     another is confirmed.  Anybody else who was ever told it was them first hears that it is not,
     and answers.  Then everybody but the new one hears that a change is coming, and answers: the
     holder learns to call on the new one first and to host only if nobody is there after 35 s,
     the others learn both places.  Then the new one is told, and answers.  Then everybody hears
     that it is the new one.  A player that stops answering holds the change back until it answers
     or is dropped.  A new successor that does not answer within 2 s is passed over until it
     does; one that has answered before is not timed again.
   - Before that the others try to reach each possible successor on the port it would host on
     (`netprobe.h`, small datagrams, 4 s). Whoever the fewest cannot reach is considered first, ahead
     of the preference and the ping; the host is warned if even they cannot be reached by all.
     Nothing is opened in any router.
   - When the host is lost the successor opens a server, takes over the bots, and waits up to 40 s.
     The others reconnect, reclaim their players by key, and get the game from the successor the way
     a joiner does.  Then the host's players leave and play goes on.  Machines can notice the loss
     30 s apart (ENet's timeout), hence the wait; a survivor retries for 60 s.
   - A client that is not in the game yet is most likely loading and cannot answer. It may be
     silent for 30 s (up to 60) before it is dropped, and a host that leaves waits up to 25 s for it,
     so that it still learns who is next. The host's program stands still meanwhile. It resends to
     that client every second: ENet would otherwise have stretched the gap to longer than what is
     left of the wait when the client is done.
   - The successor's copy of the game wins.  This replaces the earlier plan to resume from the last
     tic all had run: resending the game needs no agreement about tics.
   - Checks: ctest `enet_worldsync_migrate`, `_crash` (the host is killed), `_bots`, `_twice`,
     `_exit` (between levels), `_unheard` (the word never reaches the successor), `_handover` and
     `_halfway` (a player misses a change of successor), and the same as
     `enet_netsim_*`.

## Hosting and joining from the menus

- **Host:** Multiplayer > Online Play > Host Game. "Public Server" on the next screen lists the game
  with the internet master server; it is the owner's choice, and LAN players find the game without it.
- **Join:** Multiplayer > Online Play > Join Game. Games on the local network are listed. "Address"
  takes `host` or `host:port` for a game the search cannot find, then "Join this address".
- A player whose join fails, or who loses the server, is told on screen.
- Checks: ctest `menu_netplay_*` (`tests/parity/run_menu_netplay.py`, which presses keys with
  `-keys`). They run on one computer: two computers on a real network have not been tried, and a
  firewall may need to let the game's UDP port (5029, `-port`) through.

## Known limits now

- **Host migration:** over the internet the successor must be reachable (port forwarding); there is
  no relay, and no second choice if it is not.  A player the server drops for falling too far behind
  cannot tell that from a lost host.  Server settings that are not netvars (player limit and such)
  become the successor's own.  If someone does not come back, the game stands still for 40 s.
- **Bots think on the server only, so thinking must change nothing.**  In a net game their look
  ahead collects no items and pushes no walls, and stopping short of a drop travels as an input
  (`TC_BRAKE`).  1x does both while thinking (`b_game.c` 2658, 2854) and lets its repair catch up.
  Playing alone is as in 1x.
- Both ends need the same network format: raise `NET_PROTOCOL` (`n_connection.h`) with every change
  to the packets.
- Steps 4 and 5 are not finished.
- Server console commands that change the game (`kill <player>`, `kill monsters`, `runacs`,
  `fs_runscript`) are sent to every machine as a `ServerOrder`.  A new one must be too.
- Cheats are off in a net game, as in 1x (which also refuses them in local multiplayer; 2x does
  not).
- Joining with splitscreen is not tested.
- The exact savegame state is checked with Doom, Heretic and Hexen (`save_exact*`), and netgames in
  Heretic and Hexen with `enet_worldsync_{heretic,hexen}_*`: combat, joining, kicking, changing maps,
  deathmatch and bots. These need `heretic.wad` or `hexen.wad` in the build directory, so CI skips
  them. The scenarios also cover Hexen's polyobjs in motion (`polys`), travel between hub maps
  (`hubs`), its three classes (`classes`) and host migration in both games. Only the first few maps
  have been tried, and the classes not with the porkalator or other artifacts.
- The server does not wait for a slow client. One that falls behind runs the queued tics to catch up,
  and its controls lag until it has.
- `smoothnet` evens out what a client sees, not when its inputs reach the server: an input that comes
  too late for its tic is replaced by the one before.
