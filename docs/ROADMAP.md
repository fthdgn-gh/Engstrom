# Roadmap

What Juiced does, how far each part is understood in the original
(**decoded**) and how far Engstrom does it (**ported**), and the order we
work in. Update the tables in the same commit as the work.

Status: **done**; **partial** (what is missing is in the notes); **—** not
started. *Decoded* means documented in `docs/` with the game's own
behaviour (formats, rules); *ported* means in `src/` and checked
against the original (tests, replays, side-by-side runs).

## Milestones

The order we stick to. Each one ends with something you can run.

| # | Milestone | What "done" means | Status |
|---|---|---|---|
| 1 | **Foundations** | The game's files and systems understood well enough to start porting | done |
| 2 | **Viewers** | Cars and tracks render as in the game | done (first pass) |
| 3 | **One race, as the game plays it** | An arcade race with the game's rules, start, opponents (its AI), HUD and sound, matching the original side by side | partial |
| 4 | **Arcade mode** | All race types, the 75 races, unlocks and `ArcadeUnlock.sav`, reached from the menus | partial (series, races, unlocks and news from the menus; progress and lap records read from the player's profile and saved to the port's copy; custom race) |
| 5 | **Front end** | The menus from `ui.dat`, options, all 8 languages | partial (boot, profile manager, main menu, options, arcade and custom race, 8 languages) |
| 6 | **Garage** | Buying, selling and tuning cars: parts, upgrades and their effect on handling, paint, decals, wheels, neon, dyno | partial (the career's workshop: parts, styling, paint, the tuning sliders, dyno with its engine sound, test drive with its cut scene, scheme) |
| 7 | **Career** | The crews, the calendar, races, bets, respect, crew members, money, and saves compatible with the game's | partial (playable from a new career's intro through events, the grid walk, bets, pink slips, results, respect, the dealership, the workshop (repair, sell, car spec, customise, tuning, paint, scheme, dyno, test drive), hosting, the phone, advice, the crew and the stats, saved in the game's format) |
| 8 | **Audio and video** | Engine and world sounds, music, speech, movies | partial (engines and car sounds, world sounds, the soundtrack, the movies with their sound, speech; no reverb, as the game sounds without EAX hardware: [formats/audio-banks.md](formats/audio-banks.md#reverb)) |
| 9 | **More players** | The hidden split screen; the game's MULTIPLAY and online modes (races, the online career with its stakes, voice) over LAN and the port's own network play in place of GameSpy | partial (two-player split screen) |
| 10 | **Platforms** | Linux, macOS, x86_64 and ARM, beside Windows; then PS Vita, iOS and Android, PS4 and PS5 (PSP a stretch goal) | partial (Windows, Linux and macOS on x64 and ARM64; PS Vita runs races; PS5 and Switch 2 as homebrew builds) |
| 11 | **Mods** | Cars, routes, parts, music and game modes added from a `mods/` folder without copying the game's files; Lua for mode rules; Time Trial as the first mode ([port/modding.md](port/modding.md)) | partial (mods/ folder and file layers; packs to any depth; the MODS screen switches and orders mods and reads the game again without a restart; GET MODS installs, updates and removes mods from catalogs over HTTPS; the original game's modding tools: unpacked installs, and J1CustomCars / OpenJuice cars in custom race, in the career (dealer, rivals, makes, J1CustomCars.sav), CCM gearboxes (shift times, 8 gears, variants in the workshop) and .j1car packages imported as mods) |

Bugs and fidelity gaps found along the way go into the tables below, under
the feature they belong to.

## Files and assets

| Feature | Decoded | Ported | Notes |
|---|---|---|---|
| Archives (`.dat`) | done | done | [formats/dat-archive.md](formats/dat-archive.md) |
| Textures (`.ddt`, `.dds`) | done | done | [formats/ddt-texture.md](formats/ddt-texture.md) |
| Materials (`.pmd`) and material programs | done | partial | Car body and glass and most track programs ported (`gfx::Shading`; [formats/material-programs.md](formats/material-programs.md)); the track programs decoded in full ported (Anim Alpha-Add, Standard Alpha Test, Building Opaque, AmbientLit, Standard Fade-Out, Shiny Opaque, Chrome, Specular Opaque, Shiny Unlit Opaque, Sea); still partial: the rest in [port/rendering-audit.md](port/rendering-audit.md) |
| Effects (`.fxo` shaders) | partial | partial | [formats/effects.md](formats/effects.md): Tarmac (`road3`, by day and night), Water, building glass, car paint and glass, motion blur and exposure ported; depth of field (the TV shots' trackside view) too; glow and the rest in [port/rendering-audit.md](port/rendering-audit.md) |
| Meshes (`.d8m`), model hierarchies (`.boh`) | done | done | [formats/d8m-mesh.md](formats/d8m-mesh.md), [formats/boh-model.md](formats/boh-model.md) |
| Tracks: worlds, layers, routes, collision, shadow maps, atmosphere | partial | partial | [formats/track.md](formats/track.md); the moving objects on splines (`scene::SplineMover`) with their lights and sounds, the spinning and nodding nodes (rotors, oil pumps, clouds), tunnels, the knock-over props' collision meshes read; the knock-over props never placed by any route (none in the game's races) |
| Car definitions, parts, paints (`cardefs.txt`) | partial | partial | [formats/car-defs.md](formats/car-defs.md); the upgrade catalogues (the part files) decoded and ported ([formats/car-dynamics.md](formats/car-dynamics.md#upgrades)); `STATE` and the `DECAL`, `HEADLIGHTS`, `REARLIGHTS` and mirror nodes open |
| Car handling (`dynamic_*.txt`) | done | done | [formats/car-dynamics.md](formats/car-dynamics.md) |
| UI windows (`.ui`), captions and fonts (`.d8f`) | done | partial | [formats/ui-windows.md](formats/ui-windows.md); drawn (boxes, text with Multiline, dials, meters, menus, movies, the race map), stretched or anchored, with their transitions; tickers, sliders, colour charts and the showroom, turntable and city-map 3D views drawn; `UVScroll`'s direction against the code's rule open (no window drifts in v) |
| Text in 8 languages (1.1 adds Czech, Polish, Russian) | done | done | [formats/startup.md](formats/startup.md) "Languages"; `config/languages.toml`; English where an install lacks a file or line; the GAME page's LANGUAGE row |
| Cameras (`.cam`) | done | done | Track intros: all 107 read; [formats/cameras.md](formats/cameras.md) |
| Audio banks | done | done | [formats/audio-banks.md](formats/audio-banks.md); sampled banks read and playable (`soundcheck`); streamed (WMA) decoded with FFmpeg as they play (`audio::Stream`) |
| Movies (Bink 1) | done | partial | [formats/movies.md](formats/movies.md); played through a small static FFmpeg (Bink, and WebM / Ogg for mods), with their sound, the tutorial movies' five language tracks too (`assets::Language::movieTrack`); the career's "VIEW SHOWOFF TUTORIAL?" too |
| Attract-mode replays (`attracts/*.hdr`, `.dat`) | done | done | [formats/replays.md](formats/replays.md): the replay files' header, car records and keyframes; read by `game::readReplayFile` |

## Rendering

| Feature | Decoded | Ported | Notes |
|---|---|---|---|
| Cars: body, parts, wheels, paints, reflections | done | done | Exhausts on both nodes since 2509045 |
| Cars: lights, brake and reverse lights, damage | partial | partial | Lights and their flares switched by the game's rule and the night headlight beam ([formats/boh-model.md](formats/boh-model.md#lights)); damage: the deformer, the failures (lights, nitrous leak, blown turbo, bent steering), their messages and warning ported ([formats/damage.md](formats/damage.md)); the dents drawn (`CarModel::dent`), a restart repairs; a career car keeps its damage and failures between races, the workshop repairs it; saved dents replayed on the workshop's car view (no car races damaged) |
| Tracks: static geometry, shadow maps, reflections | done | done | The wet roads' puddles mirror the track ([formats/effects.md](formats/effects.md#water-the-wet-races-puddles)); the mirror holds the track, the sky and the light streaks (no cars, as in the game). The view and the cars' reflection cube skip what they cannot show |
| Track shaders, program by program | partial | partial | [port/rendering-audit.md](port/rendering-audit.md): every program the tracks use with its status; Tarmac (`road3`) with its cloud shadows and Water ported; the technique choice settled there ("Tarmac") |
| Tracks: dynamic objects, lights, sky gradient | partial | partial | Sky dome gradient, fog front/back colour and the sun's and the lamps' flares and their reflections in the cars' environment map and the wet-road streaks done ([formats/effects.md](formats/effects.md)) |
| Distance culling by the first LOD band | partial | partial | The main view keeps each object within its first distance pair while driving ([formats/track.md](formats/track.md)); to the bounding sphere's centre, as the game  |
| Time of day, weather, fog | done | done | |
| Effects: smoke, sparks, skid marks, nitro and exhaust flames, rain | partial | partial | Rain streaks and splashes, drain steam, leaves, skid marks, tyre smoke and spray, sparks, flakes, wheel sand, nitro sparks and flame meshes, the drops on the screen done (none in tunnels, `game::TrackZones`), the Xbox game's ground rush behind `--xbox-effects`; the heat haze over the cars and the chimney smoke are the Xbox game's (seen there, not drawn on PC: for `--xbox-effects`); whether passing cars stir the leaves open; the rest listed in [port/rendering-audit.md](port/rendering-audit.md) |
| Race HUD (gauges, positions, map) | partial | partial | [formats/race-hud.md](formats/race-hud.md): place, laps, times, speed, gear, gauges, countdown, wrong way, lap messages, map, HUD colours; "behind you" triangles, lap records, driving aids, splits and the gaps to the cars ahead and behind |
| Cameras: chase, bumper, bonnet, replay | partial | partial | The chase camera with its wall test, the track intro and pre-start sweep, the field of view ([formats/cameras.md](formats/cameras.md)); the TV shots after the finish and in replays; the in-car camera (`ChaseCamera::View::InCar`) and the crash jolt; the intro's and the TV shots' cut transition ([formats/cameras.md](formats/cameras.md#cut-transition)); the in-car modes 3 and 4 and the TV shots' sound dips open |

## Driving and physics

| Feature | Decoded | Ported | Notes |
|---|---|---|---|
| Vehicle model: suspension, tyres, engine, clutch, gearbox, aids | done | done | [formats/car-dynamics.md](formats/car-dynamics.md) |
| Collisions with the track and other cars | done | partial | The "clipping" seen in `race45.jrp` was the viewer's camera passing through walls (fixed with the game's chase camera); hulls stay within about 25 cm of walls |
| Loose body parts | done | done | A damaged car's bumpers, bonnet and side skirts swing on their mounts by their hits, the car's speed and jolts ([formats/damage.md](formats/damage.md#loose-parts), `game::PartWobble`); nothing comes off in the game (its part bodies are built but never simulated) |
| Surfaces (grip, soft ground) | done | done | |
| Upgrades' effect on handling (turbo, tyres, ...) | done | partial | Every part and the turbo spool ([formats/car-dynamics.md](formats/car-dynamics.md#upgrades)); arcade cars get theirs by mod level; custom spoilers' and bumpers' downforce; damage blows the turbo and leaks the nitro ([formats/damage.md](formats/damage.md)); tyre and brake wear, kept on career cars ([formats/car-dynamics.md](formats/car-dynamics.md#wear)) |
| Off-road drag and jolts | done | done | Sand and grass slow the car and jolt it ([formats/car-dynamics.md](formats/car-dynamics.md#off-road-drag)); the torque's lever a GUESS |
| Nitro | partial | partial | Burn, rev limit and the torque factor from the nitro part ported ([formats/car-dynamics.md](formats/car-dynamics.md#upgrades)); the AI's nitro and `ExtremeNitro` races ported ([formats/opponents.md](formats/opponents.md#nitro)), by the driver's mode |
| Slipstream | done | done | [formats/car-dynamics.md](formats/car-dynamics.md); the position the game measures from (centre of gravity assumed) not checked |
| Input: keyboard, gamepads, wheels, the game's actions and bindings | done | done | [formats/controls.md](formats/controls.md) |
| Steering: stick curve, slider default, speed-sensitive option | done | partial | Defaults from the game's WHEEL OPTIONS (sensitivity 5/10, speed dependent on); the WHEEL OPTIONS page's toggles in effect |
| Force feedback | done | partial | [formats/force-feedback.md](formats/force-feedback.md): the wheel's spring, damper, body roll, road and nitro rumble and crash jolts; a pad's motors by the game's rule table; untested on a real wheel (left to a volunteer with one) |

## Races

| Feature | Decoded | Ported | Notes |
|---|---|---|---|
| Race session: grid, laps, positions, finish | partial | partial | Laps, finish, race distance and places as the game counts them ([formats/game-modes.md](formats/game-modes.md#race-progress)); grid order ported (the player starts on pole); race and lap times, best lap, the splits (`game::RaceHud`) and the lap records (read, and new ones saved) ported; the finishers' staggered stop too; the grid's hold as the game's (pinned, on handbrakes, the player's pedals from 10 s before the go); there is no roll-out ([formats/opponents.md](formats/opponents.md)) |
| Start: countdown and start hold | done | done | The track intro with its caption, the pre-start sweep, then 4 s to the go with 3-2-1 and the airhorn as the game ([formats/game-modes.md](formats/game-modes.md#race-progress)) |
| Race types: Circuit, P2P | partial | partial | Run in the port; a point-to-point route has no laps: it runs once, as a sprint does ([formats/game-modes.md](formats/game-modes.md#custom-race)) |
| Race types: Speed, PerfectLap, TimedLap | done | done | [formats/game-modes.md](formats/game-modes.md#challenges-timedlap-perfectlap-speed): the end rules, hud_solo's target, the finish texts |
| Race type: Sprint (drag) | done | done | [formats/game-modes.md](formats/game-modes.md#sprint): manual gears, shift messages, three heats with points |
| Race type: ShowOff (the game's Cruise) | done | partial | [formats/game-modes.md](formats/game-modes.md#show-off): the moves, chain, combo, specials, HUD and finish, the bonus-move zones (`game::ShowOff`) and the crowds' shouts (`game::RaceAudio`); the move list by name (its points column off-screen, as the game), the wear factor in the car multiplier, the music's dip during cheers and boos. Cruise is the game's internal name for Show Off (its `cruise` files, items and `CRUISE_` keys); no separate mode was found |
| Opponents (the game's AI) | partial | partial | Ported ([formats/opponents.md](formats/opponents.md)): line choice, steering, speed, traffic, the crew drivers' skills, driver modes and their meter, car classes, rubber band, mistakes, reversing, reset, nitro; the oversteer correction and a physics change by car class (open, need a live read) not yet |
| Respect points, bets, pink slips | partial | partial | In the career ([formats/career.md](formats/career.md)): respect by category and its update after a race (with the lead/behind gap bonus), the race's live respect on the HUD (its estimate, the place, gap, bet and damage messages) and on the finish screens (the best car's and car collection's lines), the side bets (raise, lower, the rival bet bonus), pink slips handed over, the betting slip of a watched race, the respect overview, the leaders' spoken lines |
| Replays | done | done | The port records its own input replays (`tests/replays/`, on autopilot); the results' REPLAY plays the race under `hud_replay` with its controls and cameras ([formats/race-hud.md](formats/race-hud.md#the-replay)); the game's replay files read and the attract demo played ([formats/replays.md](formats/replays.md)); saving replays is not in the PC game (row below) |
| Saved replays | done | — | Not in the PC game: SAVE REPLAY and LOAD REPLAY are compiled in but no menu opens them ([formats/replays.md](formats/replays.md#where-they-are-used)); a port addition if wanted, in the same file format, written to the port's own folder |

## Modes

| Feature | Decoded | Ported | Notes |
|---|---|---|---|
| Arcade | partial | partial | All 75 races parse and run; the game app's series and race lists, loading screen, races and progress ([formats/game-modes.md](formats/game-modes.md#series-and-progress)), the progress read from the player's profile and saved to the port's copy of it ([formats/saves.md](formats/saves.md)), with the AUTOSAVING notice after a win |
| Career ("CMS"): crews, calendar, phone, grid walk, bets, crew members, spectator races | partial | partial | [formats/career.md](formats/career.md): the data files, the state and `CMSGlobal.sav` read and written byte for byte, a new career, the clock, the events (keeping the list full, the calendar's own, making one, the entry check), the dealer's stock, the rival car pool, unlocks, crew mates' join offers, the career's end (`game::career`, checked by `careercheck` against the game's own profiles). Playable in `engstrom.exe`: a new career's opening (the city map with the narrator) and intro (T.K.'s challenge, the lent car's race, his outro and repair bill), the hub, the calendar, the meeting (its panel and route map), choosing drivers and cars, the grid walk, side bets and pink slips with the leaders' Bink clips, watching a race (the betting slip, a race with no player car, the followed car), the race from the event's grid, the results, the leader after the race, the race summary, the respect update and popups, the dealership and the purchase in its showroom, the workshop's car collection and a car's menu (repair, sell), CAR SPEC (own and other cars, the makers' logos), hosting an event (its three screens), the mobile phone (calls, contacts, answers, another phone), the crew, respect overview and stats screens (the graph, the car collection, the city map), the workshop's tuning shop (upgrade packs), the leaders' spoken lines (phone, respect update) and the city map's narration, the crew's cars keeping their damage, saving, the garage after a race (on the car raced), the workshop's CUSTOMIZE (parts by category, level and maker; the exhausts by maker; ride height, engine chip and gear ratios; styling: body kits, rims, vinyls with their colour chart, sponsor decals, tints, neon, dials, ICE, horns; paint: base, metallic, pearlescent with their shine, rim colour), the crew car scheme, the dynamometer (with the engine's sound) and the test drive with its cut scene, a Poor car's damage, the name tags over the cars in a race; the advice (its chooser, the crew challenge that opens it by itself, where following it leads; the values behind the game's protection in `config/career.toml`); `careercheck --soak` plays thousands of events checking the state and the save, `--advice` runs the chooser on a saved career |
| Custom race (the game's quick race) | partial | partial | [formats/game-modes.md](formats/game-modes.md#custom-race): groups, car, mods, type, setup pages, grid, locks from the arcade progress; SOLO runs; the Show Off tutorial videos ([formats/movies.md](formats/movies.md#the-show-off-tutorials)); the HUD colours redrawn at random on each colour change; open: the game's own district captions |
| Split screen (hidden on PC) | done | done (two players) | [formats/split-screen.md](formats/split-screen.md): MULTIPLAY's menu (SPLITSCREEN with two devices), the shared group and setup, the two players' car screen (player 2 joins with START), the race in two views with a HUD each, each player's input, rumble, AUTO-GEARS and camera, the pause either player opens (their own OPTIONS rules), the results, records and replays with both players, the sound from the nearer camera; player 2's own controls from their pause (Engstrom's); a few points Open in the game (the pre-start sweep, the countdown's place, player 2's name); 3–4 players later (Engstrom's, not on the Vita); the viewer's `--split` races two players |
| LAN races (MULTIPLAY) | partial | partial | The game's own LAN session: search, lobby, car select, the race. The transport is written up ([formats/network.md](formats/network.md)) and ported (`net::lan::LanTransport`: search, hosting, joining, reliable delivery, keep-alive, time-outs; tested over an in-memory network, not yet against the original); the session's messages too (`net/lan/session_messages.h`: car block, player info, roster, car state, clock); the session from the lobby to the launch (`net::lan::LanSession`: players met and known, the host's set-up, stages, the 30 s launch count, the roster per receiver, late joiners watch, leavers); the race (`net::lan::LanSession`, `play::LanRace`: loading, the start clock kept with the host's, the other machines' cars driven by their states, places, the leader, finishes, the race's end and the lobby points); the windows ([formats/front-end.md](formats/front-end.md#lan): the game list, the lobby, the custom race's group and setup shared by the host, the car choice, BACK's questions, the host lost), tested with two copies on one machine (`--lan-ports`); next: the car views on the car choice, the watcher's view, and a check against the original; GameSpy is gone, so this is the port's way to race others, on every target and across them (cross-play: a PC, a Switch and a Vita in one race), so one protocol for all, as the game's own |
| Online modes over the network | — | — | Online arcade races (create, search, results), the online career (its race setups, crew races, grid walk, stakes and pink slips won and lost), spectating a race; to run over LAN and the port's own play |
| Voice chat | — | — | Speex voice between players and the VOICE options page; voice mail does nothing on PC (its calls are stubs) |
| Accounts, friends, rankings, stats | — | — | GameSpy's services (logon, friends and messages, world rankings, player stats): the servers are gone; the plan is OpenSpy, a community GameSpy server, rather than a server of our own |

## Garage and customisation

| Feature | Decoded | Ported | Notes |
|---|---|---|---|
| Stock parts and the paint palette | done | done | Viewer |
| Aftermarket parts, decals, neon, wheels | done | partial | [formats/car-defs.md](formats/car-defs.md#visual-parts): arcade races dress their cars (kits, vinyls, rims, paint, neon, tint, ride height); the career's workshop sells them all ([formats/career.md](formats/career.md#styling)); the sponsor stickers ([formats/car-defs.md](formats/car-defs.md#sponsor-stickers)); the arcade kits come from the port's own random numbers, not the game's sequence, and the opponents' palette entries are a GUESS |
| Performance upgrades | done | done | Arcade mod levels; the career's tuning shop (upgrade packs) and workshop (parts by category, level and maker; ride height, engine chip, gear ratios), raced with the record's chip and gears ([formats/career.md](formats/career.md#buying-parts)) |
| Dyno | partial | partial | The career's dynamometer ([formats/career.md](formats/career.md#dynamometer)): the run on the car's physics, its readouts, curves and last run, the engine's sound; its open points there (the dyno's 3D sound settings, the rollers' place) |
| Dealership: buying and selling | done | partial | The career's dealer ([formats/career.md](formats/career.md)): the stock list, prices, buying in the showroom (a Poor car dented in the scrapyard), repairs; selling from the workshop |

## Front end and settings

| Feature | Decoded | Ported | Notes |
|---|---|---|---|
| Window manager and menus | partial | partial | Moving between windows, menus, input repeat, transitions, the boot and main menu decoded ([formats/front-end.md](formats/front-end.md), [formats/ui-windows.md](formats/ui-windows.md)); the logic ported and tested (`src/frontend/`), drawn (`scene::UiScreen`) and run by the game app (`engstrom.exe`); the menu sounds' choice of sample to check by ear ([port/frontend.md](port/frontend.md)) |
| Race pause, leaving a race | partial | partial | [formats/race-hud.md](formats/race-hud.md#the-pause): `hud_pause` freezing the race, RESTART (in place, with the intro), ABANDON RACE (not judged), "Quit Replay?" and the in-race OPTIONS ported (`play::PauseMenu`); the lap-record check on leaving (`TrackSession::submitBestLap`) too; the way back through the loading screen's own art too; the "Win all races" cheat (WIN., [formats/front-end.md](formats/front-end.md)) too |
| Attract demo | done | done | After 100 s on the title screen: `attract1`, then `attract2`, the cars put where the keys say, the demo HUD, ended by any button or at 80 % ([formats/replays.md](formats/replays.md#the-attract-demo)); the camera follows the first car (the game's opening shot open); no music (whether the game plays any open) |
| Options: graphics, sound, controls | partial | partial | The pages and `settings.toml` (`game::Options`); in effect: volumes, units, map, aids, stick sensitivity, motion blur, reflections, light flares (exposure), AUTO-GEARS, A.I. DIFFICULTY, BRIGHTNESS, the wheel page's USE STEERING WHEEL and SPEED DEPENDENT STEERING, CONTROLS (the port's own mapping page, `play::ControlsScreen`); SHADOWS (projected shadow, by day), TRACK DETAIL, SOUNDTRACKS, LANGUAGE (the port's), USE FORCE FEEDBACK and its STRENGTH, DEPTH OF FIELD (the trackside TV shots, [formats/effects.md](formats/effects.md#depth-of-field)); not yet: voice. Registry settings mapped ([formats/startup.md](formats/startup.md#settings)); the controls page gets an in-game mapping screen of the port's own in place of DirectInput's dialog ([port/frontend.md](port/frontend.md#control-mapping-a-screen-of-our-own)); what `JuicedConfig.exe` sets outside the game becomes an in-game Setup page ([port/frontend.md](port/frontend.md#setup-what-juicedconfig-sets-in-the-game)) |
| Profiles and saves (`juicey.dat`, `CMSGlobal.sav`, ...) | partial | partial | [formats/saves.md](formats/saves.md): the container, the profile folders, `ArcadeUnlock.sav` read; `settings.dat` the driver's options (read as they are taken up, written back as they change); the profile manager with CREATE NEW DRIVER (all four sections, as the game writes a new driver's: the game loads it) and DELETE; Engstrom's own per-profile sections in `engstrom.dat` (the driver's controls); the arcade progress, new lap records and the career (`CMSGlobal.sav`, byte for byte) written to the port's own copies (the game's saves never written) |

## Audio and video

| Feature | Decoded | Ported | Notes |
|---|---|---|---|
| Engine and car sounds | partial | partial | [formats/audio-banks.md](formats/audio-banks.md): engines, transmission, turbo, nitro, gears, pops, road noise, horns, the start's airhorn, skids, scrapes, crashes, the crunch, the wet road and the rain (with the weather's bursts, its fade with the camera's height, silent in tunnels) ported (`game::EngineSound`, `game::CarSounds`, `game::CarEffects`, `game::RaceAudio`); Doppler (the game's own, factors read live); the aircraft's sounds on their moving objects; the tunnels' reverb send (EAX) open |
| World sounds, 3D positioning | partial | partial | DirectSound + EAX in the game; Doppler and the 3D rolloffs decoded ([formats/audio-banks.md](formats/audio-banks.md#playing-it)); the port's software mixer (`audio::Mixer`) and SDL3 output; the reverb (EAX) left out for now: a software stand-in for EAX later ([formats/audio-banks.md](formats/audio-banks.md#reverb)) |
| Music (streamed WMA) | partial | partial | The race soundtrack ([formats/audio-banks.md](formats/audio-banks.md#the-soundtrack), `play::MusicPlayer`); the SOUNDTRACKS page (`play::SoundtrackScreen`); the workshop car menu's switch from the menu music to the soundtrack (the game's "car select") and the dyno's quarter-volume soundtrack |
| Speech (crew, announcer) | done | partial | The phone, the respect update, the city map and the career's opening in the front end; career races' crew mates and rival leader ([formats/audio-banks.md](formats/audio-banks.md#race-speech), `config/speech.toml`); the game has no announcer; hosted, challenge and Show Off events have no speaking rival (as remembered from the game) |
| Movies | done | partial | The boot's logos and intro with their sound, the menus' backgrounds |

## Platforms

| Feature | Decoded | Ported | Notes |
|---|---|---|---|
| Windows (x86_64, ARM64) | — | done | [port/building.md](port/building.md); ARM64 cross-built with llvm-mingw, its tests not run in CI |
| Linux, macOS (x86_64, ARM) | — | partial | Built by CI with the tests on Linux x64 and ARM64 and macOS on Apple silicon; the game window run on Ubuntu (WSLg); macOS as an app bundle with Metal shaders ([port/building.md](port/building.md)). Floating-point differences: replays compare finish times and order there |
| PS Vita | — | partial | The game runs on the console through vitaGL, with sound, music and movies: a 6-car race at 15-23 fps, CPU-bound; career races play. A loading screen sometimes shows uninitialised texture memory (console only, open). Faster draws and the reflection cube's cost open ([port/vita.md](port/vita.md)) |
| iOS, Android | — | — | SDL3 and SDL GPU; an on-screen controller for the action layer; game files under the platforms' storage rules |
| PS4, PS5 | — | partial | PS5: a homebrew build through SDL_gpu on RADV (its CI job, `cmake/ps5`, [port/ps5.md](port/ps5.md), with its open points there); PS4 not started |
| Switch 2 | — | partial | A homebrew NRO through SDL_gpu on OunceVK (Mesa's NVK), libounce and sdl3-nx (its CI job, `cmake/switch2`, [port/switch2.md](port/switch2.md)); a lone Joy-Con held sideways, and a Joy-Con pair split for split screen (the system's controller screen), built but not yet run on the console; a full race's speed on the console open |
| PSP | — | — | Stretch goal, after iOS and Android, if the Vita ever runs well: converted, reduced assets |
