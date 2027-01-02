# Safe C++ migration plan for Doom Legacy 2.x

Written 2026-12-31 from a local Safe C++ 0.5.32 scan. Analysis only at the time of writing: no engine code was changed. This copy lives in the repository as `src/docs/SAFE_CPP_MIGRATION_PLAN.md`. Paths below point at repo locations (`tools/safec/`, `src/`, `.github/`) rather than the original scan machine.

## 1. What was run

| Item | Value |
| --- | --- |
| Tool | Safe C 0.5.32 (Clang 24.0.0git), official installer, into ~/.safe-c, commands in ~/.local/bin |
| Repo | main at 5c03e74a. That is 893be9e plus PR #181, which added only tools/safec, .github/workflows/safec.yml and a section in AGENTS.md. No src/ changes |
| Build | Out-of-tree GCC 13 Release build in `src/build`, `CMAKE_EXPORT_COMPILE_COMMANDS=ON`, SDL3 3.4.2 + SDL3_mixer built by `src/build_sdl3.sh` |
| Scan | `tools/safec/safec_ratchet.py` (the original measurement also used a one-off scan script), `-fsyntax-only -fsafe-c-bounds=proven -ferror-limit=0`, GoogleTest skipped |
| Result | 521 compile records / 348 unique files, 0 timeouts, 65 s |
| Known failures, same as before | thirdparty/zdbsp/main.cpp crashes the analyzer (UNREACHABLE in LifetimeSafety/Checker.cpp); thirdparty/zdbsp/view.cpp CLI variant fails on windows.h |
| Clean TUs | util_base/m_swap.cpp, and the library build of zdbsp view.cpp |

### Totals compared with the earlier cloud scan

The earlier summarizer counts a unique site as file:line:col:code:message. On that definition:

| Origin | Earlier scan | Local scan |
| --- | --- | --- |
| project | 36,489 | 36,519 |
| tests | 50,174 | 50,247 |
| thirdparty | 2,094 | 2,130 |
| system / SDL / libc headers | 1,145 | 1,145 |
| all unique errors | 89,917 | 90,055 |
| raw error emissions | 724,498 | 724,745 |

The small rise comes from the SDL3 headers: this box built SDL3 3.4.2, and the diagnostics inside SDL headers land in the SDL bucket or in project files that use them.

The merged ratchet (`tools/safec`, PR #181) counts a site as file:line:col:code and leaves out grammars' generated files. Running `tools/safec/safec_ratchet.py scan` on the original local machine gave **34,491 project sites in 360 files**. The committed baseline said **34,461**. The whole difference was SCX0028 +139 and SCX0030 -109, in 22 files (`g_input.cpp`, `headless.cpp`, `g_decorate.cpp`, `oglrenderer.cpp` and others). The sources were identical, so this was an environment effect: the same call is reported as "not on the library list" (SCX0028) or "raw pointer passed to unchecked library function" (SCX0030) depending on which headers are found. A later measurement also showed that SDL3 headers under `/usr/include` or `/usr/local/include` are treated as system headers even with `-I`, while a prefix such as `~/sdl3` is a user header, and that alone moves hundreds of `SCX0028` sites.

**Addressed.** The ratchet now stages SDL3 / SDL3_mixer headers onto a non-system `-I` path, pins `-stdlib=libc++`, and compares `SCX0028` and `SCX0030` as one per-file bucket. See `tools/safec/README.md`. CI still builds SDL3 3.4.2 from `src/build_sdl3.sh` through `.github/actions/linux-deps`.

The tables below keep the original local-scan ratchet definition (34,491 project sites). After the stability fix, the environment-independent project total is the committed baseline.

## 2. Where the sites are

### By directory

| Directory | Sites | SCX0036 | SCX0228 | SCX0016 | SCX0028 | SCX0024 | SCX0026 | SCX0056 | SCX0194 | SCX0055 | SCX0030 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| engine (core) | 9,505 | 2,946 | 1,112 | 252 | 463 | 438 | 415 | 443 | 149 | 221 | 271 |
| video/hardware (OpenGL) | 4,382 | 1,070 | 318 | 100 | 1,108 | 219 | 135 | 381 | 125 | 62 | 35 |
| video (software) | 3,940 | 1,448 | 305 | 121 | 321 | 336 | 124 | 177 | 132 | 366 | 33 |
| include | 3,271 | 104 | 70 | 1,384 | 37 | 504 | 68 | 65 | 359 | 9 | 20 |
| engine/menu | 2,773 | 469 | 440 | 141 | 64 | 270 | 511 | 93 | 185 | 38 | 132 |
| util | 2,269 | 634 | 141 | 128 | 376 | 109 | 125 | 95 | 43 | 183 | 127 |
| net | 1,392 | 120 | 253 | 6 | 117 | 148 | 69 | 90 | 131 | 18 | 84 |
| engine/scripting | 1,312 | 582 | 119 | 6 | 47 | 37 | 111 | 64 | 20 | 111 | 49 |
| engine/bots | 916 | 247 | 136 | 34 | 14 | 56 | 24 | 31 | 35 | 2 | 9 |
| interface | 915 | 163 | 78 | 33 | 145 | 96 | 40 | 73 | 32 | 31 | 58 |
| engine/hud | 888 | 293 | 72 | 23 | 7 | 100 | 67 | 79 | 52 | 2 | 63 |
| util_base | 706 | 223 | 97 | 15 | 52 | 10 | 22 | 40 | 2 | 136 | 19 |
| include/hardware | 510 | 6 | 0 | 376 | 0 | 11 | 0 | 0 | 8 | 0 | 0 |
| audio | 505 | 69 | 89 | 35 | 36 | 48 | 22 | 18 | 31 | 45 | 23 |
| engine/finale | 406 | 106 | 93 | 23 | 9 | 60 | 9 | 12 | 39 | 4 | 2 |
| include/game | 342 | 4 | 4 | 185 | 0 | 19 | 4 | 6 | 7 | 0 | 2 |
| engine/automap | 192 | 60 | 10 | 1 | 11 | 51 | 0 | 23 | 4 | 4 | 0 |
| include/data | 150 | 0 | 3 | 127 | 0 | 7 | 1 | 0 | 2 | 0 | 4 |
| include/core | 74 | 9 | 2 | 21 | 1 | 4 | 0 | 17 | 3 | 0 | 2 |
| grammars, include/net, include_stubs | 43 | | | | | | | | | | |

Headers hold 4,513 of the 34,491 sites (159 headers). They matter more than that share suggests, because a header diagnostic is re-emitted in every TU that includes it. include/cvars.h alone accounts for 31,422 raw emissions.

### Sensitive areas (behavior must stay identical)

| Area | Sites | Main codes |
| --- | --- | --- |
| engine/p_* (32 files, game simulation) | 4,797 | SCX0036 1,661, SCX0095 541, SCX0228 293, SCX0056 245, SCX0103 219, SCX0001 196 |
| engine/p_saveg.cpp (savegames) | 593 | SCX0036 134, SCX0228 62, SCX0022 61, SCX0177 59 |
| demo files (4 files incl. util_base/demo_format.cpp, engine/g_game.cpp) | 506 | SCX0036 143, SCX0055 135 |
| net (31 files, net/ plus *net* files) | 1,846 | SCX0228 308, SCX0036 176, SCX0024 168 |
| engine/scripting (FraggleScript, ACS) | 1,312 | SCX0036 582 |
| util/m_random.cpp | 15 | SCX0024 9, SCX0036 5 |
| m_fixed (include/core/m_fixed.h + util_base/m_fixed.cpp) | 12 | SCX0016 7 |

## 3. The top codes: what they mean and how mechanical the fix is

Counts are ratchet-definition project sites.

| # | Code | Sites | Meaning | Real example | Safe replacement | How mechanical |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | SCX0036 | 8,553 | Subscript of a C array or raw pointer, bounds not checked | engine/p_pspr.cpp:70 ammo[weaponinfo[i].ammo] (the known ammo[-1] bug); video/r_main.cpp:227 finesine[anglea >> ANGLETOFINESHIFT] | std::span / std::array with .at() or a proven index; for fixed tables, std::array<fixed_t, N> | Partly. 2,759 sites use a constant numeric index and 984 distinct base names appear. Container change is invasive in p_* and the renderer. Also 356 sites are "this subscript", many from macros such as GOTMEDIKIT = text[TXT_GOTMEDIKIT] (include/data/dstrings.h:425) |
| 2 | SCX0228 | 3,342 | Bounds could not be proven (size unknown here, iterator arithmetic, unproven range) | mobjinfo[t] without 0 <= t < NUMMOBJTYPES; iterator i-> | Range checks or masks next to the access, span with known size, index types | Low to medium. Needs a proof per site; masks like col & widthmask can be expressed but not always recognized |
| 3 | SCX0016 | 3,032 | Field or constructor leaves a value unset | include/core/m_fixed.h:48/64 fixed_t() leaves val unset; include/data/doomdata.h:80 mapvertex_t x, y | Default member initializer (int n = 0;) or initializer list | Very mechanical, but 2,208 are in headers and 389 of those are in headers with packed WAD structs (r_defs.h, doomdata.h, r_data.h, md3.h). Adding initializers changes triviality; keep layout with static_assert(sizeof/offsetof). fixed_t() zeroing changes behavior for any code that reads an uninitialized fixed_t, so it needs the full parity suite |
| 4 | SCX0028 | 2,811 | Callee not on the Safe C++ library list | strcasecmp (283), memcpy (111), memset (103), snprintf (98), fprintf (98); 1,068 are gl* calls | Small checked wrappers (std::string_view compare, std::copy/std::fill over spans, std::snprintf into std::array); for GL/SDL, a vouched wrapper marked __unsafe / SAFE_CXX_VOUCHED or [[clang::trusted_interface]] | Mechanical at the wrapper level: about 1,400 sites are C library calls and 1,068 are OpenGL. Wrappers clear call sites without touching logic |
| 5 | SCX0024 | 2,523 | Mutable global or static | include/cvars.h: 205 extern consvar_t cv_* declarations; cv_* names account for 471 | Group related globals into one state object passed by reference; const where never written | Low. Doom's architecture is global state. 471 are console variables. Not worth redesigning; mark legacy hot paths and leave |
| 6 | SCX0026 | 1,751 | Borrow hidden inside a class or temporary | 1,330 are "temporary of a class that holds a borrow"; 281 of those sit on lines with new (thinkers, HUD widgets), 612 on lines with push_back or brace init | Pass the reference/view itself; give owning classes lifetime parameters; std::unique_ptr instead of raw new | Low. Mostly follows from how containers and owning pointers are used |
| 7 | SCX0056 | 1,709 | Taking the address of an object | video/hardware/oglrenderer.cpp:3915 seg_t *sg = &mp->glsegs[si]; out-params such as SDL_GetWindowSize(..., &ww, &wh) and strtol(name, &tail, 10) | References, return values, std::optional, std::from_chars | Low to medium. Out-parameters and GL/SDL APIs force addresses |
| 8 | SCX0194 | 1,359 | Static or global holds a pointer, reference or view | include/cvars.h: 203 sites, one per consvar_t (it holds name, PossibleValue, next pointers) | Owning types (std::string), or const tables | Low, same reason as SCX0024 |
| 9 | SCX0055 | 1,232 | Pointer arithmetic | util_base/demo_format.cpp:161 o.staylift = *p++; video/r_draw16.cpp dest += vid.width | Index-based loops over std::span, p[i] with bounds | Medium. demo_format.cpp alone has 116 |
| 10 | SCX0030 | 933 | Raw pointer handed to a library function (std::string, vector, atoi, strlen...) | basic_string 168, push_back 146, vector 138, atoi 92 | std::string_view, std::span ranges (v.assign(s.begin(), s.end())), std::from_chars | Medium, mechanical once the pointer's length is known |
| 11 | SCX0014 | 737 | Struct field borrows memory it doesn't own | include/s_sound.h:93 void *sdata | Owning member (std::vector, unique_ptr) or lifetime parameter | Low to medium |
| 12 | SCX0095 | 692 | Reading a view class's borrow from outside | mo->target = NULL; if (!a->subsector) | Accessors on the class | Low. 541 are in engine/p_* |
| 13 | SCX0218 | 658 | Uninitialized local, or possibly uninitialized use | util/command.cpp:173 char line[1024]; (written by memcpy on the next line) | Value-initialize: char line[1024]{}; | Mostly mechanical and safe. Many are false positives from out-parameters; a few are real (g_mapinfo.cpp:239 Compress failure path) |
| 14 | SCX0145 | 554 | Direct use of map/set/list/deque iterator | for (t = clustermap.begin(); t != clustermap.end(); t++) | Range-for | Mechanical, low risk |
| 15 | SCX0199 | 425 | Global built at run time | 118 are static fixed_t variables (fixed_t has a user default constructor); std::map/std::vector globals | constexpr where possible; function-local statics | Low priority |
| 16 | SCX0048 / SCX0049 | 372 / 141 | new / delete | engine/p_doors.cpp:261 new vdoor_t(...); engine/g_map.cpp:191 delete DeletionList[i]; | std::unique_ptr / std::make_unique, containers | Medium. Thinkers own themselves through the thinker list, so ownership is a design question |
| 17 | SCX0004 / SCX0001 | 365 / 373 | Borrow invalidated by a later call / overlapping mutable borrows | mostly conservative | Review queue | Review, not bulk fix |
| 18 | SCX0215 | 115 | Lifetime / dangling | 68 are borrowing lambdas; t_vari.cpp:408 and :484 t_argv = argv (real dangling global) | Fix real ones; annotate [[clang::lifetimebound]] | Review queue |

Other codes worth knowing: SCX0220 354 (322 goto/label), SCX0054 317 (C-style pointer casts), SCX0103 305, SCX0050 147 (reinterpret_cast), SCX0047 235 (GL enum constants reported as mutable library variables).

## 4. Highest-leverage fixes

Ranked by sites removed per change. "Sites" are upper bounds: they count the sites the change targets, not a measured result.

| Rank | Change | Codes | Sites targeted | Risk | Notes |
| --- | --- | --- | --- | --- | --- |
| 1 | Checked wrappers for C library calls: case-insensitive compare (strcasecmp/strncasecmp, about 320), memcpy/memset/memmove, snprintf/sprintf, string length/compare | SCX0028, SCX0030 | up to about 1,400 SCX0028 plus part of SCX0030 | Low outside simulation; wrappers must be byte-identical | One header of inline wrappers, then mechanical call-site replacement per directory |
| 2 | Default member initializers on plain data structs in headers, excluding packed WAD structs at first | SCX0016 | up to about 1,800 of the 2,208 header sites (2,208 minus 389 in packed-struct headers) | Low to medium: triviality and aggregate initialization change; check sizeof/offsetof and brace-init call sites | A handful of headers carry most: oglrenderer.hpp 123, compat.h 100, g_map.h 56, acbot.h 54, g_player.h 52, info.h 51 |
| 3 | Vouched wrappers for OpenGL (and any SDL calls not covered by Safe C's SDL annotations) | SCX0028 (1,068 gl*), SCX0047 (235) | up to about 1,300 | Low: rendering only, checked by frame tests | Does not make GL safe; it draws a reviewed boundary |
| 4 | Range-for over map/set/list iteration | SCX0145 | 554 | Low | Mechanical |
| 5 | Value-initialize locals | SCX0218 | up to 658, minus false positives | Low, but zeroing can hide a real uninitialized read; review each | Cheap |
| 6 | Decide policy for globals: accept console variables and engine globals as legacy, mark the declaring headers' usage as out of scope | SCX0024, SCX0194 | 3,882 combined, of which cvars.h alone is 408 | None if policy only | Removing them is a redesign with no parity benefit |
| 7 | demo_format.cpp pointer walking to span + index | SCX0055 116, SCX0036 75 | 195 in that file | Medium: demo file format, must round-trip exactly | Self-contained, good pilot |
| 8 | text[] string macros (GOTMEDIKIT etc.) | SCX0036 "this subscript" | part of 356 | Low | Could become a small accessor |

Not high leverage: SCX0036 in general. It is spread over 984 base names, and the big arrays (sectors, lines, mobjinfo, states) are global pointers whose type is used everywhere, including simulation.

## 5. Small modules that can get close to zero first

Sites counted in the .cpp itself; included headers are counted in the header files.

| File | Sites | Codes | Why |
| --- | --- | --- | --- |
| util_base/m_swap.cpp | 0 | | Already clean |
| util_base/netchat.cpp | 1 | SCX0030 | Trivial |
| interface/sdl/i_net.cpp | 1 | SCX0028 | Trivial |
| util_base/m_fixed.cpp | 2 | SCX0024, SCX0199 | Serialization of fixed_t; sensitive but tiny |
| util_base/netserver.cpp | 3 | | |
| util_base/palettecopy.cpp | 3 | | Has test_palettecopy_gtest |
| engine/g_team.cpp | 3 | SCX0016 | |
| util_base/compat_mbf.cpp | 7 | SCX0036 5 | |
| util_base/botcfg.cpp | 9 | | |
| util_base/compat_deh.cpp | 11 | | |
| util_base/netwait.cpp | 15 | | |
| util_base/debug_cats.cpp | 22 | | |
| util_base (whole folder) | 706 | SCX0036 223, SCX0055 136, SCX0228 97 | Small, self-contained, unit-tested pieces (ticstream, netrepair, palettecopy) |
| audio/qmus2mid.cpp | 123 | SCX0036 39, SCX0055 30 | Recently fixed converter with its own test |
| util/md5.cpp | 120 | SCX0036 68 | Self-contained |

Already at zero in their own file, though not necessarily analyzed as separate TUs: debug_init.cpp, several *_provider_adapter.cpp, engine/menu/backends/SoftwareRenderBackend.cpp.

## 6. Goals and non-goals

Goals
- Stop new unsafe patterns from coming in (ratchet, already merged).
- Remove real defects the checker points at, and make the common bug classes (unchecked indexing, uninitialized data, raw ownership) rarer.
- Bring small, self-contained modules to zero or near zero, so there is a known-good style to copy.
- Keep every change behavior-identical against 1.48.18.

Non-goals
- Not a rewrite, and not "the whole engine passes Safe C++". Global state, WAD-mapped packed structs, the zone allocator, OpenGL and SDL make full compliance impractical.
- No change to demo playback, savegame format, net protocol or demo file format.
- No switch of the production compiler to safec++. It stays a checker.
- Tests and thirdparty code are out of scope for now.

## 7. Guardrails

1. Ratchet CI (`tools/safec`) on every PR; lower `tools/safec/baseline.json` whenever counts fall. The SCX0028/SCX0030 environment sensitivity noted in section 1 is fixed in the ratchet.
2. Parity suite on every migration PR: shareware and registered demo comparisons, Doom order cases, frame comparisons (software and GL), Heretic/Hexen comparisons, unit and smoke tests. Use the trace tools in src/tests/parity to bisect any divergence.
3. One module or one diagnostic category per PR. No mixing of cleanup with features.
4. Sensitive areas (section 2) change only with the full parity suite, and only in ways that keep arithmetic identical: no reordering of fixed-point operations, no change to evaluation order, no change to table sizes or masks.
5. Legacy hot paths that will not be migrated (globals, packed WAD structs, GL calls, zone memory) get an explicit boundary: __unsafe / SAFE_CXX_VOUCHED wrappers or a documented "accepted legacy" list, rather than being rewritten.
6. Layout checks: static_assert on sizeof and offsetof for any struct that gets default member initializers or changes type.

## 8. Phases

Effort is rough developer time for one person or agent, including tests.

### Phase 0: bug fixes and measurement (in progress elsewhere)
- Fix the three confirmed bugs: p_pspr.cpp:70 ammo[-1], t_vari.cpp:408/:484 dangling t_argv, g_mapinfo.cpp:239 unchecked Compress failure. Still present on main at 5c03e74a.
- Make the ratchet independent of SDL3 header location (section 1). **Addressed** by the ratchet-stability pull request: SDL headers are scanned from a non-system include path, and `SCX0028`/`SCX0030` share one compare bucket.
- Review the "unclear" lifetime findings from the earlier scan: d_main.cpp:1138, r_things.cpp:1549, t_func.cpp:2043, acs.cpp args, p_user.cpp:530, s_sndseq.cpp:174.
- Effort: small. Gate: parity suite.

### Phase 1: cheap mechanical hygiene (low risk)
- Value-initialize locals (SCX0218) outside p_* first.
- Range-for for map/set/list iterators (SCX0145, 554).
- Default member initializers in non-packed headers (SCX0016).
- Expected reduction: roughly 1,500 to 2,500 sites if most candidates are safe. Estimate, not measured.
- Effort: a few days spread over several PRs. Gate: build, unit tests, parity suite, layout static_asserts.

### Phase 2: library boundary
- Add src/include/safe/ wrappers for C library calls and vouched GL wrappers.
- Replace call sites directory by directory, non-simulation first (video, menu, interface, util), simulation last.
- Expected reduction: up to about 2,500 SCX0028/SCX0030/SCX0047 sites. Estimate.
- Effort: about a week including review. Gate: parity plus frame tests.

### Phase 3: pilot modules to zero
- util_base (706 sites), audio/qmus2mid.cpp (123), util/md5.cpp (120).
- Convert raw indexing and pointer walking to std::span/std::array plus indices; new/delete to unique_ptr where ownership is clear.
- Effort: one to two weeks. Gate: unit tests for those modules plus demo format round-trip and parity.

### Phase 4: rendering and UI
- video software, video/hardware, engine/menu, engine/hud. Large counts (about 12,000 combined) but not simulation.
- Effort: weeks. Gate: software and GL frame comparisons.

### Phase 5: simulation, savegames, netcode, scripting
- engine/p_*, p_saveg, demo, net, scripting, m_random, m_fixed. Only after Phases 1 to 4 have settled the patterns.
- Mark what stays legacy as accepted, with the ratchet keeping it from growing.
- Effort: large; do it opportunistically when touching code for other reasons.

## 9. First pull requests

1. **Ratchet stability.** **Done.** SDL3 3.4.2 stays pinned in `src/build_sdl3.sh` and CI; the ratchet re-homes SDL headers and buckets `SCX0028`/`SCX0030`. No engine code.
2. **Library wrappers.** **Done.** `src/include/safe/cstr.h` adds bounds-checked wrappers for case-insensitive compare, copy/move/fill, and snprintf. util_base and audio call sites use them. `src/include/safe/gl.h` adds vouched OpenGL wrappers, and `src/video/hardware` call sites use them. Other GL call sites (`video/*.cpp`, automap) stay for a later rendering pass.
3. **Header initialization.** **Done.** Default member initializers for the non-packed structs in `include/compat.h`, `include/hardware/oglrenderer.hpp`, `include/game/g_player.h`, and `include/acbot.h`, with layout checks. Packed WAD structs are unchanged.
4. **util_base pilot.** **Done.** demo_format.cpp, ticstream.cpp, netrepair.cpp, and palettecopy.cpp read and write buffers by index through bounds-checked helpers. Pointer walking is gone from those files.
5. **Iterator loops and locals.** **Done.** Video, menu, and interface map lookups use `count` and `at`, full-map walks use range-for, and locals that the checker reported as unset are value-initialized. A few iterator uses stay where replacing them raised another diagnostic.

The three real bug fixes landed in PR #183, ahead of these.

## 9a. Progress

- Ratchet and plan: merged (#181, #184). Scan bugs: merged (#183).
- C library wrappers: merged (#190). Unique project sites went from 34,458 to 34,402 (−56), all in the `SCX0028`/`SCX0030` bucket, in util_base, audio, and `include/netfile_core.h`.
- OpenGL wrappers: merged (#192). Unique project sites went from 34,402 to 33,151 (−1,251): `SCX0028` −932, `SCX0047` −225, `SCX0152` −94.
- Header initialization: merged (#193). Unique project sites went from 33,151 to 32,816 (−335), all `SCX0016`, in those four headers and the constructors that include them.
- util_base pilot: merged (#194). Unique project sites went from 32,816 to 32,556 (−260). `demo_format.cpp`, `netrepair.cpp`, and `palettecopy.cpp` are at zero sites in their own files. `ticstream.cpp` keeps the map and iterator sites the checker still reports.
- Iterator loops and locals: merged (#195). Unique project sites went from 32,556 to 32,150 (−406). No `(file, code)` count rose.
- OpenGL wrappers in `v_video.cpp`: merged (#196). Unique project sites went from 32,150 to 32,114 (−36), all in the `SCX0028`/`SCX0030` bucket.
- OpenGL wrappers in `v_canvas.cpp`: merged (#197). Unique project sites went from 32,114 to 32,066 (−48). The `SCX0028`/`SCX0030` bucket fell by 45 and `SCX0047` by 3.
- OpenGL wrappers in `r_data.cpp`: merged (#198). Unique project sites went from 32,066 to 32,045 (−21), all in the `SCX0028`/`SCX0030` bucket. `safe/gl.h` now also wraps `gluBuild2DMipmaps`.
- OpenGL wrappers in `r_font.cpp`: merged (#199). Unique project sites went from 32,045 to 32,038 (−7), all in the `SCX0028`/`SCX0030` bucket.
- OpenGL wrappers in the automap: merged (#200). Unique project sites went from 32,038 to 32,027 (−11), all in the `SCX0028`/`SCX0030` bucket. `am_map.cpp` has no remaining sites in that bucket. `glGetError` calls in `g_game.cpp` and `p_setup.cpp` stay for Phase 5.
- Software coronas: merged (#203). Unique project sites went from 32,027 to 32,025 (−2). `r_corona.cpp` reads and writes the corona image and the 8-bit screen pixel through bounds-checked helpers. `SCX0036` in that file fell from 6 to 4.
- Software splats: merged (#205). Unique project sites went from 32,025 to 32,022 (−3), all in the `SCX0028`/`SCX0030` bucket. `r_splats.cpp` clears splat storage through `safe::fill` and takes the segment length with `std::sqrt`.
- Fog and water table: merged (#207). Unique project sites went from 32,022 to 32,020 (−2), all in the `SCX0028`/`SCX0030` bucket. `r_fogwater.cpp` copies and clears the grown table through `safe::copy` and `safe::fill`.
- Chat HUD: merged (#209). Unique project sites went from 31,860 to 31,858 (−2), all in the `SCX0028`/`SCX0030` bucket. `chat.cpp` builds the hint pairs from `std::string` instead of raw C strings.
- Point-parameter declarations in `oglrenderer.hpp`: merged (#201). The Windows fallback declarations of `glPointParameterf` and `glPointParameterfv` are gone. GLEW already declares them, and the renderer calls the wrappers in `safe/gl.h`. The committed baseline stayed at 31,858 because the checker did not count those declarations.
- Console library calls: merged (#222). Unique project sites went from 31,851 to 31,848 (−3), all in the `SCX0028`/`SCX0030` bucket. `console.cpp` copies the console buffer and a completion string through `safe::copy`, and formats the debug line through `safe::snprintf`.
- Animation definitions: merged (#224). Unique project sites went from 31,736 to 31,731 (−5), all in the `SCX0028`/`SCX0030` bucket. `r_anim.cpp` compares ANIMDEFS tokens through `safe::strcasecmp`.
- Skin colour names: merged (#226). Unique project sites went from 31,731 to 31,717 (−14), all in the `SCX0028`/`SCX0030` bucket. `r_skin.cpp` compares colour names and sprite prefixes through `safe::strcasecmp` and `safe::strncasecmp`.
- Font glyph pixels: merged (#228). Unique project sites went from 31,717 to 31,716 (−1), all in the `SCX0028`/`SCX0030` bucket. `r_font.cpp` copies each glyph colour through `safe::copy`.
- Plane clears: merged (#240). Unique project sites went from 31,707 to 31,703 (−4), all in the `SCX0028`/`SCX0030` bucket. `r_plane.cpp` clears the height cache and visplane tops through `safe::fill`.
- Software screen copies: this change. Unique project sites in the committed baseline go from 31,676 to 31,671 (−5), all in the `SCX0028`/`SCX0030` bucket. `r_draw.cpp` copies the status-bar erase, wipe screens, and the column-major transpose through `safe::copy`.

## 10. Metrics

- Total project sites from `tools/safec/safec_ratchet.py scan` (committed baseline 31,671 after the software screen copies; 31,676 on main after #244; 31,678 on main after #238; 31,703 after the plane clears; 31,707 on main after #234; 31,716 after the font glyph copy; 31,717 after the skin colour compares; 31,731 after the animation definition compares; 31,736 on main after #223; 31,848 after the console library calls; 31,851 on main after #220; 31,858 after the chat HUD string pairs; 31,860 on main after #216; 31,861 on main after #215; 31,884 on main after #212; 31,886 on main after #210; 31,889 on main after #208; 32,020 after the fog and water table copies; 32,022 after the software splat library calls; 32,025 after the software corona bounds checks; 32,027 after the automap OpenGL wrappers; 32,038 after the `r_font.cpp` OpenGL wrappers; 32,045 after the `r_data.cpp` OpenGL wrappers; 32,066 after the `v_canvas.cpp` OpenGL wrappers; 32,114 after the `v_video.cpp` OpenGL wrappers; 32,150 after iterator loops and locals; 32,556 after the util_base pilot; 32,816 after header initialization; 33,151 after the hardware OpenGL wrappers; 34,402 after the util_base/audio C library wrappers; 34,458 before that conversion; the original local scan measured 34,491 before the environment fix).
- Sites per code, especially SCX0036, SCX0228, SCX0016, SCX0028, SCX0030, SCX0218, SCX0145.
- Number of files at zero sites (today: util_base/m_swap.cpp among analyzed project TUs, plus files not built as separate TUs).
- Open review-queue items in SCX0215, SCX0218, SCX0004, SCX0001 that have a recorded verdict.
- Parity results per PR: must stay unchanged.
- clang -Wunsafe-buffer-usage count (below) as a second opinion on indexing.

## 11. Complementary tools

- **clang -Wunsafe-buffer-usage.** Measured locally with the clang 24 bundled in Safe C, project TUs only, -w removed from the build flags (the Release build passes -w, which silences it). Result: **7,232 unique project warnings** (6,159 unsafe buffer access, 1,070 unsafe pointer arithmetic, 3 unsafe .data()). 5,776 of 5,869 warned lines are also Safe C++ SCX0036/SCX0055/SCX0228 lines, so it largely agrees and is cheaper to run. It could be a report-only CI artifact.
- **_GLIBCXX_ASSERTIONS** in debug and CI builds: turns on bounds checks in libstdc++ operator[] and similar. Cheap; GCC only.
- **_FORTIFY_SOURCE=2** is already in the Release flags.
- **ASan + UBSan** already run daily on main (.github/workflows/build.yml, sanitizer-check). They catch the overflow and shift issues Safe C++ analysis mode missed (m_fixed.h:156, negative shifts). Both are defined since the game is built with `-fwrapv`, so UBSan no longer reports them.
- **Cppcheck** already runs weekly (.github/workflows/static-analysis.yml).

## 12. Files

The original scan artifacts lived on the measurement machine and are not in this repository. Rebuild what you need from the tree:

- Ratchet, baseline, installer, and scan commands: `tools/safec/` (`README.md`, `safec_ratchet.py`, `baseline.json`, `install.sh`)
- CI job: `.github/workflows/safec.yml` and `.github/actions/linux-deps`
- SDL3 / SDL3_mixer pin: `src/build_sdl3.sh`
- Out-of-tree analysis build: `src/build` with `CMAKE_EXPORT_COMPILE_COMMANDS=ON`
- Optional per-TU logs: `python3 tools/safec/safec_ratchet.py scan --keep-logs DIR`
