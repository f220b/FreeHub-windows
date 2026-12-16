# Plan

Phase 1 output: an analysis of FreeHub-macOS plus the Windows milestones. No app code exists yet.
Citations like `Addons.swift:382` point into `/Users/parth.sarthi/FreeHub-macOS` (paths under `FreeHubStream/` are shortened). The stack is chosen in `decision.md`: Qt 6.12 Quick + C++, libmpv, libtorrent 2.1.2 + patch, Inno Setup, and GitHub Actions.

Note: `Improvements.md` predates the current code. Several of its items are already done in the tree, for example warm-at-launch (`FreeHubStreamApp.swift:15`), alerts instead of polling (`TorrentEngine.swift:194-210`), the 180 s linger (`TorrentEngine.swift:87`) and ranking (`Addons.swift:443-449`). This plan follows the code.

## 1. Traced flows (macOS)

**Add-on → catalog.**
1. An add-on is installed by URL or by `stremio://` link. `AddonClient.normalizeManifestURL` (`Addons.swift:286-298`) adds `https://` and `/manifest.json`.
2. `fetchAddon` (`:316-324`) rejects anything that doesn't decode as a `Manifest`.
3. `AddonStore.add` (`AddonStore.swift:39-46`) replaces the installed add-on with the same URL or manifest id, then saves.
4. Browse shows one row per catalog of each enabled add-on, skipping catalogs that need an extra (`BrowseView.swift:37-41`).
5. Each row GETs `<base>/catalog/<type>/<id>.json` and pages with `/skip=N.json` while the catalog lists `skip` (`Addons.swift:327-333`, `BrowseView.swift:339-347`).

**Meta.** A poster pushes `MetaDetailView`. It asks each add-on that `supports("meta", type, id)` (`Addons.swift:20-25`) in order, and the first answer wins (`:350-358`). The description is the fuller of the preview's and the meta's (`:188-200`), and episodes are sorted with specials last (`:156-162`).

**Streams.**
1. Play pushes a `StreamsRoute` (`MetaDetailView.swift:89`).
2. `client.streams` queries every supporting add-on in parallel. It reports partial lists as each one answers and keeps a torrent once, under the first add-on that lists it (`Addons.swift:382-411`).
3. Streams are grouped by add-on and ranked: seeders ≥ 5, then quality, then seeders (`StreamsView.swift:23-32`, `Addons.swift:443-449`).
4. A click goes one of four ways (`StreamsView.swift:85-96`):
   - a direct http(s) URL plays in the app
   - an externalUrl or ytId opens in the browser
   - a torrent with Torrent Streaming on plays in the app
   - a torrent with it off shows the disclosure prompt (`:68-77`)

**Play (HTTP).** `RootView.play` swaps the window to `DirectPlayerView` (`FreeHubStreamApp.swift:204-216`). That is AVPlayer with the add-on's proxy headers (`StreamsView.swift:182-185`). It reports the position every 5 s (`:231-238`) and closes on failure or end (`:241-248`).

**Play (torrent).**
1. `TorrentPlayerView` → `TorrentPlayback.run` (`TorrentPlayerView.swift:399-450`).
2. `TorrentEngine.open` (`TorrentEngine.swift:111-160`):
   1. adds the magnet, built from the info hash plus the listed and fallback trackers (`Torrent.swift:24-40`)
   2. waits up to 30 s for metadata
   3. picks a file: fileIdx, else filename, else the largest video (`Torrent.swift:45-54`)
   4. checks free space (file + 1 GB)
   5. selects only that file
   6. sets deadlines on the first 10 MB and the last 2 MB
3. `LocalStreamServer` serves `http://127.0.0.1:<port>/<hash>/<idx>.<ext>` with Range support (`LocalStreamServer.swift:65-94`).
4. Each 256 KB chunk calls `waitForBytes`, which moves the read-ahead window (max(30 MB, size/60)) and clears deadlines on a seek (`TorrentEngine.swift:164-192`).
5. VLC plays with `:start-time` and `:network-caching=1000` (`TorrentPlayerView.swift:419-429`) and is polled at 4 Hz (`:431-442`).
6. On close the torrent is kept for 180 s, then removed with its files (`TorrentEngine.swift:264-284`). The cache is wiped at launch and at quit (`FreeHubStreamApp.swift:13, 52`).

**My List.** `MyListStore` keeps `[SavedTitle]` (id, type, name, poster), newest first and without duplicates. It is saved as JSON in UserDefaults key `myList` (`MyList.swift:5-48`).

**Watch history.**
- `WatchStore` keeps `[Watched]` (route + position + length), most recent first and capped at 50, in key `watching` (`Watching.swift:39-75`).
- The player reports progress every 5 s (`FreeHubStreamApp.swift:270-272`).
- Past 95 % of a video, the title moves on to the next episode, or is dropped when there is none (`Watching.swift:56-65`).
- The start position is restored only when the same episode is replayed (`FreeHubStreamApp.swift:264-268`).

**Other persisted keys:**
- `installedAddons`, `disabledAddons` (`AddonStore.swift:8-9`)
- `torrentStreaming` (`StreamsView.swift:7`)
- `volume` (`TorrentPlayerView.swift:384-389`)
- `networkCachingMs` (`TorrentPlayerView.swift:424`)

All live in the sandbox container (`README.md:31`).

## 2. Feature inventory

| # | Feature | macOS source | Windows approach | Milestone |
|---|---|---|---|---|
| 1 | Install add-on by URL / `stremio://` / bare host; reject non-manifests | `Addons.swift:286-324`, `AddonsView.swift:64-91` | `AddonClient` in C++ over `QNetworkAccessManager` (15 s timeout) | M2 |
| 2 | "Add Cinemeta" one-click install on the empty state | `AddonsView.swift:44-55` | Same button | M2 |
| 3 | Enable/disable, remove, drag-reorder add-ons (query order) | `AddonStore.swift:48-61`, `AddonsView.swift:14-37` | QML ListView with a switch, a context menu and drag-reorder | M2 |
| 4 | Capability badges (Catalogs/Details/Streams/Subtitles) | `Addons.swift:28-33`, `AddonsView.swift:110-112` | Same; Subtitles badge kept for parity (open question 7) | M2 |
| 5 | Resource matching (`types`/`idPrefixes` overrides) | `Addons.swift:20-25` | Ported 1:1 | M2 |
| 6 | Lenient JSON decoding (string-or-number fields) | `Addons.swift:459-473` | Helper over `QJsonValue` | M2 |
| 7 | Browse rows per catalog, placeholders, retry, "Nothing here yet", infinite paging | `BrowseView.swift:278-347` | Horizontal ListViews, loading more on reaching the end | M2 |
| 8 | Empty states (no add-ons / no catalogs) | `BrowseView.swift:126-147` | Same text and actions | M2 |
| 9 | Search across searchable catalogs, 350 ms debounce, stale results dimmed, failed add-ons named + retry | `BrowseView.swift:229-238, 350-410`, `Addons.swift:336-347` | `QTimer` debounce; same states | M2 |
| 10 | Search filters (type, rating bucket, year, country) and sort; details fetched 6 at a time with progress | `SearchRefine.swift:1-90`, `BrowseView.swift:161-226`, `AddonStore.swift:64-75`, `Addons.swift:362-377` | Ported; name sort through `QCollator` (case- and diacritic-insensitive) | M2 |
| 11 | Detail page: large Cinemeta poster, title, details line, fullest description, Director/Status/Starring/Country, wide/narrow layout, blurred backdrop | `MetaDetailView.swift:29-56, 57-157, 190-211` | QML page; `MultiEffect` blur; width breakpoint 1020 px | M2 |
| 12 | Season picker + episode list (12 rows max, specials last) | `MetaDetailView.swift:159-188, 214-246`, `Addons.swift:156-162` | Same | M2 |
| 13 | Streams page: parallel fetch, partial results, torrent dedupe, grouping by add-on, ranking, quality/size/seeders columns, tooltip with full text, reload | `Addons.swift:382-457`, `StreamsView.swift:12-161` | Ported; Ctrl+R / F5 reloads | M2 |
| 14 | Stream click routing + "Turn On Torrent Streaming?" disclosure | `StreamsView.swift:68-96`, `:6-10` | Same dialog and text | M2 (routing), M4 (torrent play) |
| 15 | Open external links (YouTube, externalUrl) in the browser | `Addons.swift:230-234`, `StreamsView.swift:91-92` | `QDesktopServices::openUrl` | M2 |
| 16 | Direct HTTP playback with proxy headers | `StreamsView.swift:163-255` | libmpv with `http-header-fields` | M3 |
| 17 | Player controls: play/pause, ±10 s, scrubber, elapsed/remaining, volume (persisted), audio + subtitle track menus, auto-hide after 5 s, cursor hide | `TorrentPlayerView.swift:131-248, 108-115, 384-389` | QML overlay over the mpv item; one player for HTTP and torrents | M3 |
| 18 | Player keys: Space, ←/→, ↑/↓, N, M, F, Esc (full screen first, then close) | `FreeHubStreamApp.swift:72-107` | QML `Shortcut`s active only while the player is shown | M3 |
| 19 | Full screen with hidden chrome; back button in full screen | `TorrentPlayerView.swift:54-57, 542-607` | `Window.FullScreen`; overlay back button | M3 |
| 20 | Keep the display awake while playing | `TorrentPlayerView.swift:123-128` | `SetThreadExecutionState` | M3 |
| 21 | Playback error alert with "Try Next Stream" / "Open in Browser" | `FreeHubStreamApp.swift:162-172, 275-279` | Same dialog; errors come from mpv `end-file` with reason `error`, not "stopped with time > 0" (fixes `Improvements.md:44`) | M3 |
| 22 | Window returns to its pre-player size and full-screen state | `FreeHubStreamApp.swift:302-326` | Save and restore window geometry/visibility | M3 |
| 23 | Torrent ref: hash validation, magnet, fallback trackers, file selection | `Torrent.swift:4-55` | Ported 1:1 | M4 |
| 24 | libtorrent session settings, DHT routers, alerts as the progress cue | `TorrentKit.mm:141-193` | Same `settings_pack`; `set_alert_notify` → queued Qt signal | M4 |
| 25 | libtorrent start-up patch | `TorrentKit/libtorrent-first-piece.patch` | vcpkg overlay port patch | M1 (build), M4 (used) |
| 26 | Engine: metadata timeout 30 s, free-space check, select one file, head/tail deadlines, moving read-ahead window, seek detection, 180 s linger, removed-handle guard | `TorrentEngine.swift:77-292` | `TorrentEngine` C++ class on its own thread; `try/catch` on every handle call | M4 |
| 27 | Cache wiped at launch and at quit; warm the session at launch when torrents are on | `FreeHubStreamApp.swift:12-16, 52`, `TorrentEngine.swift:102-108` | Same, in `%LOCALAPPDATA%\FreeHub\Torrents` | M4 |
| 28 | Loopback Range server with wait-for-pieces and hang-up on seek | `LocalStreamServer.swift:1-151`, `Torrent.swift:57-79` | `QTcpServer` on 127.0.0.1 | M4 |
| 29 | Waiting UI: "Finding peers…/Getting the file list…/Buffering", seconds waited, spinner delay 0.5 s, "Try Next Stream" after 10 s with 0 peers, buffer %, peers, rate, downloaded bar | `TorrentPlayerView.swift:27-32, 97-107, 250-301, 324-343` | Same text and timings | M4 |
| 30 | Network caching override (default 1000 ms), start position | `TorrentPlayerView.swift:419-427` | mpv `cache`/`demuxer` options, `start` | M3 |
| 31 | Play timing log (click → magnet → metadata → first piece → first byte → playing) and per-second swarm line | `TorrentEngine.swift:30-61`, `TorrentKit.mm:83-134` | `QLoggingCategory("play")` → `play.log` | M4 |
| 32 | My List add/remove on the detail page, grid, empty state | `MyList.swift`, `MyListView.swift`, `MetaDetailView.swift:96-112` | JSON store + QML grid | M5 |
| 33 | Watch history: progress every 5 s, 95 % rule, cap 50, resume start position, "Resume S2E5 · 31:20" label, open on the watched season | `Watching.swift`, `FreeHubStreamApp.swift:264-272`, `MetaDetailView.swift:36-47, 154` | Same store and rules | M5 |
| 34 | Continue Watching row + remove | `BrowseView.swift:253-276` | Same | M5 |
| 35 | Next episode: in-player button in the last 90 s, N key, auto-finds the successor stream (same torrent, else same bingeGroup, else best) | `Watching.swift:31-36`, `FreeHubStreamApp.swift:283-298`, `Addons.swift:453-456`, `TorrentPlayerView.swift:28, 59-67` | Same | M5 |
| 36 | Settings: "Play Torrent Streams" toggle + disclosure | `FreeHubStreamApp.swift:330-348` | Settings page; Ctrl+, | M4 |
| 37 | Back/Forward history across pages and search, per section | `BrowseView.swift:29-35, 89-123`, `MyListView.swift:9-44` | Same logic over a QML StackView; Alt+←/→ and mouse X buttons | M6 |
| 38 | Trackpad swipe navigation | `SwipeNavigation.swift` | Replaced by #37 inputs (`decision.md` §10) | M6 |
| 39 | Find (⌘F) jumps to Browse search | `FreeHubStreamApp.swift:29-32, 194-197`, `BrowseView.swift:78-83` | Ctrl+F | M6 |
| 40 | Poster "flight" between card and detail page (spring 0.35 s, no bounce), Reduce Motion respected | `PosterFlight.swift` | Overlay `Image` animating geometry; disabled when Windows animation effects are off | M6 |
| 41 | Hover/press details: save-button accent glow, episode-row hover, 0.96 press scale | `MetaDetailView.swift:102-112, 217-243`, `Components.swift:72-78` | QML states/Behaviors | M6 |
| 42 | `stremio://` link → "Install …?" confirmation | `Info.plist:7-17`, `FreeHubStreamApp.swift:173-193` | Single-instance forward (`QLocalServer`) in M6; HKCU registration by the installer in M7 | M6, M7 |
| 43 | Dark appearance, min window 860×540, sidebar (Browse / My List / Add-ons / Settings) | `FreeHubStreamApp.swift:26, 219-253` | FluentWinUI3 dark theme; same layout | M1 (shell), M2 |
| 44 | Picture in Picture (direct streams only) | `StreamsView.swift:265` | Not planned; open question 6 | — |
| 45 | Install / uninstall with no admin rights | `README.md:10-34` | Inno per-user installer + PowerShell one-liner; uninstall deletes data | M7 |
| 46 | Logic checks runnable without the IDE | `LogicTests/main.swift`, `LogicTests/run.sh` | One `freehub_tests` executable under `ctest`, same cases | M1 (stub), M2–M5 |

Not ported, because nothing in the macOS code uses it: the `.torrent` file-open entitlement (`FreeHubStream.entitlements:13-15`, `Improvements.md:69`).

## 3. Milestones

Effort is for implementation plus verification, assuming Claude writes the code and you run the manual checks. **Total ≈ 86 h.**

Every milestone ends the same way: build green in CI, `ctest` green, the manual check done by you, and your approval before the next milestone starts.

### M1: Skeleton + CI build (≈ 8 h)

**Deliverable.**
- A CMake project in `FreeHub-windows`:
  - `src/main.cpp`, `qml/Main.qml`: an empty dark window, minimum 860×540, with the sidebar showing Browse / My List / Add-ons / Settings
  - `tests/freehub_tests.cpp`
  - `vcpkg.json` + `ports/libtorrent/`: the overlay at v2.1.2 with the patch
  - `.github/workflows/windows.yml`
- CI builds on `windows-latest` and uploads `FreeHub-win64.zip` (a windeployqt'd folder including `libmpv-2.dll`).
- `freehub_tests` checks only that `lt::session` constructs and that `mpv_create()` + `mpv_initialize()` succeed. That proves linking and deployment.

**Verification.**
1. Run:
   ```
   gh workflow run windows.yml && gh run watch --exit-status && gh run download --name FreeHub-win64
   ```
   Pass: exit 0, and the log shows `100% tests passed`.
2. Manual, on Windows: unzip, double-click `FreeHub.exe`. Pass: the dark window opens with the four sidebar items, and no missing-DLL dialog appears.
3. Record the unpacked folder size in `decision.md`, to settle the [unverified] size claims.

**Risks.**
- The first vcpkg libtorrent/Boost build is slow or fails on the patch. Mitigation: build the overlay port alone first; cache the vcpkg archives.
- `install-qt-action@v4` may not yet know Qt 6.12's arch name (`win64_msvc2022_64`) [unverified]. Mitigation: pin `aqtversion`, or fall back to 6.11.
- Needs approval before creating the GitHub repo and workflow, and before CI downloads the mpv archive.

### M2: Add-ons, catalog browsing, search, details, streams list (≈ 18 h)

**Deliverable.**
- Inventory rows 1–15 and 43, without playback. Clicking a playable stream shows "Player arrives in M3".
- Ported core: `Addons`, `SearchRefine`, `Torrent` (parsing only), and the JSON stores for add-ons.
- `freehub_tests` gains every check from `LogicTests/main.swift:24-207, 259-273, 293-296`, translated 1:1, including the canned add-on JSON.

**Verification.**
1. `ctest --test-dir build --output-on-failure` (in CI, and on the Mac if the Mac toolchain is approved). Pass: all checks pass.
2. Manual: install Cinemeta with "Add Cinemeta". Pass: Browse shows its rows, and scrolling to the end of a row loads more.
3. Manual: search `matrix`, filter IMDb 8–10, sort by rating high→low. Pass: the progress bar fills, then the results filter.
4. Manual: open a series. Pass: the season picker shows specials last.
5. Manual: open the streams of a title with a stream add-on installed. Pass: rows are grouped by add-on with quality/size/seeders columns, and they appear as each add-on answers.
6. Manual: quit and relaunch. Pass: add-ons, their order and their enabled state survive.

**Risks.**
- `QCollator` sort order differs from Foundation for some diacritics. Mitigation: the test at `main.swift:198-207` catches it.
- FluentWinUI3 may lack a control the layout needs (the docs once said "some controls are not yet supported") [unverified for 6.12].

### M3: HTTP stream playback with libmpv (≈ 16 h)

**Deliverable.**
- Inventory rows 16–22 and 30: one `Player` QML item on the mpv render API, used for direct URLs.
- Proxy headers are passed through `http-header-fields`.
- Resume start position, and progress reported every 5 s (stored in M5).
- Keys, full screen, display kept awake, error dialog with Try Next / Open in Browser.

**Verification.**
1. `ctest -R player`: opens `tests/media/sample.mkv` (HEVC + AC3 + an SRT track) through libmpv headless (`vo=null`, `ao=null`). Pass: `track-list` has 1 video, 1 audio and 1 sub track, and `end-file` arrives with reason `eof`.
2. Manual on Windows: play a direct-URL stream from an installed add-on, both an MP4 and an MKV if available. Pass for all of these:
   - the video plays with sound
   - ←/→ seeks 10 s
   - the audio and subtitle menus list the tracks
   - F toggles full screen; Esc leaves full screen, then the player
   - the display does not sleep over a 15-minute play (`powercfg /requests` lists FreeHub under DISPLAY)
3. Manual: a 4K HEVC stream if available. Pass: no dropped-frame stutter. If it stutters, switch to the D3D11 render API (`decision.md` §2).

**Risks.**
- OpenGL hwdec interop is slow on some GPUs.
- mpv's render-update callback must hop to Qt's render thread correctly. Mitigation: follow mpv's own Qt example.
- Producing the test sample needs ffmpeg once (open question 4).

### M4: Torrent streaming (≈ 24 h)

**Deliverable.**
- Inventory rows 14 (torrent branch), 23–31 and 36.
- `TorrentEngine` (C++, own thread): the session with the `TorrentKit.mm` settings, alerts as the wake-up cue, and the deadline and read-ahead logic of `TorrentEngine.swift`.
- `LocalStreamServer` (`QTcpServer`).
- The waiting UI and the downloaded bar.
- The Settings toggle + disclosure.
- The `play.log` timing log.

**Verification.**
1. `ctest -R torrent`: the ported checks from `main.swift:93-124` (magnet, file selection, piece math, Range parsing), plus one server test:
   - serve a local file through `LocalStreamServer` with a fake "all pieces present" engine
   - `GET` with `Range: bytes=10-19` returns `206`, `Content-Range: bytes 10-19/<size>`, and the right 10 bytes
   - `bytes=<size>-` returns `416`
2. Manual on Windows: turn on Play Torrent Streams and play a well-seeded public-domain torrent, for example a Blender open movie listed by your stream add-on. Pass for all of these:
   - the waiting text progresses through peers → file list → buffering
   - the video plays
   - a seek to 80 % resumes playback
   - closing and reopening within 3 minutes starts in under ~1 s, which macOS measured at 0.35 s (`streaming-startup-notes.md:29`)
3. Manual: after quitting, `%LOCALAPPDATA%\FreeHub\Torrents` is empty.
4. Compare `play.log`'s summary line with macOS's 18–26 s click-to-first-frame (`streaming-startup-notes.md:7`). Record the number; this step has no pass/fail threshold.
5. Note whether the Windows Firewall prompt appeared, and how many peers connected with it declined.

**Risks.**
- The firewall prompt as a non-admin user may mean fewer peers (`decision.md` §3).
- File sharing between libtorrent writes and `QFile` reads.
- The unflushed-piece question (`Improvements.md:36-39`). Mitigation: in a debug build, hash a served piece against `torrent_info::hash_for_piece`.
- Removed-handle exceptions. Mitigation: the `alive()` guard plus `try/catch`.

### M5: My List, watch history, Continue Watching, next episode (≈ 8 h)

**Deliverable.** Inventory rows 32–35: the `myList` and `watching` JSON stores, the Continue Watching row, the Resume label, the open-on-watched-season behaviour, and the next-episode button, key and successor-stream pick in both players.

**Verification.**
1. `ctest -R store`: the checks from `main.swift:226-257, 275-291` (My List order, dedupe and reload; ranking and successor; next-episode route; 95 % rule; reload). Pass: all pass.
2. Manual: add two titles to My List, quit and relaunch. Pass: they show newest first; removing one from the detail page updates the grid.
3. Manual: play an episode for 1 minute, close, and relaunch. Pass: Continue Watching shows the series, and the detail page says "Resume S1E1 · 1:00" and opens on that season.
4. Manual: seek to the last 90 s. Pass: "Next Episode" appears, N starts the next episode (same torrent or bingeGroup when available), and Continue Watching now points at it.

**Risks.** Low. The logic is already tested on macOS and ported with its tests.

### M6: Polish and Windows conventions (≈ 7 h)

**Deliverable.**
- Inventory rows 37–42: per-section Back/Forward history (Alt+←/→, mouse X buttons), Ctrl+F, the poster flight with a reduce-motion check, the hover/press details.
- Single-instance forwarding of a `stremio://` argument to the running app, with the "Install …?" dialog.

**Verification.**
1. Manual: from Browse, open a title, open its streams, then press Back twice and Forward once with the mouse side buttons. Pass: you land on the detail page. Then search, Back, Forward. Pass: the search is restored.
2. Manual: click a poster. Pass: the poster moves to the detail page and back without a second copy appearing. With Settings → Accessibility → Visual effects → Animation effects off, it does not animate.
3. Manual, with the app running: `FreeHub.exe stremio://v3-cinemeta.strem.io/manifest.json` from a terminal. Pass: the running window shows "Install "Cinemeta"?" and no second window opens.

**Risks.** Low. The poster flight's geometry across a StackView push needs care (macOS needed `PosterFlight.swift`'s whole design for it).

### M7: Installer and release (≈ 5 h)

**Deliverable.**
- `installer/FreeHub.iss`: per-user (`PrivilegesRequired=lowest`), installing to `{localappdata}\Programs\FreeHub`, with a Start Menu shortcut, the HKCU `stremio` protocol key, and uninstall deleting `{localappdata}\FreeHub`.
- CI builds `FreeHub-Setup.exe` on `v*` tags and attaches it to a GitHub Release.
- README gains an Install section (a PowerShell one-liner downloading the latest release and running it), an Uninstall section, and the SmartScreen note.

**Verification.**
1. Run:
   ```
   git tag v0.1.0 && git push origin v0.1.0 && gh run watch --exit-status && gh release view v0.1.0
   ```
   Pass: `FreeHub-Setup.exe` is listed. (You run the push; Claude doesn't.)
2. Manual, on a **standard (non-admin)** Windows account: run the README install command. Pass:
   - no UAC prompt
   - FreeHub is in the Start Menu
   - `start stremio://v3-cinemeta.strem.io/manifest.json` opens the install dialog
3. Manual: uninstall from Settings → Apps. Pass: `%LOCALAPPDATA%\Programs\FreeHub` and `%LOCALAPPDATA%\FreeHub` are gone.
4. Record the installer size in `decision.md`.

**Risks.**
- Unsigned SmartScreen and antivirus warnings (open question 2).
- Inno Setup 7 replacing 6.7.1 on the runner image could change script syntax [unverified].

## 4. Before M1 starts

Your answers needed: the open questions in `decision.md` (licence, signing, test machine, test media, repo visibility).

Approvals needed, per the plan rules:
- create the GitHub repo and the workflow
- let CI download libmpv and build libtorrent
- optionally install the Mac dev toolchain: `brew install cmake ninja qt mpv` (not required; CI alone can carry M1)
