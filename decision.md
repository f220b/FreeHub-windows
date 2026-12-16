# Decisions

Written 2026-12-16, before any code. Append new decisions; don't rewrite these.
Citations like `Addons.swift:382` point into `/Users/parth.sarthi/FreeHub-macOS`.
Version facts were checked on 2026-12-16 against the sources listed at the bottom. Anything not checked is marked [unverified].

Criteria used throughout: (1) playback codec coverage, (2) how hard libtorrent integration is, (3) how the UI looks on Windows 10 and 11, (4) installer size, (5) whether a non-admin user can install it, (6) how much I can do from the Mac.

---

## 1. UI shell: Qt 6.12 LTS, Qt Quick (QML) with the FluentWinUI3 style, C++17

**Decision.** Use one C++ codebase: Qt Quick for the UI, with the `FluentWinUI3` Quick Controls style, built with CMake and MSVC 2022. Pin Qt 6.12, the LTS release.

**Rationale.**
- **libtorrent (2):** libtorrent is C++. In C++ the engine needs no FFI layer: `TorrentKit.mm` (209 lines) becomes a plain C++ class, and the logic moves over nearly line for line. Every other shell needs a C ABI wrapper plus bindings.
- **Video (1):** mpv's render API can draw into a Qt Quick item. Video therefore composites like any other item, so the floating controls, spinner and "Next Episode" button can sit on top of it, as they do on macOS (`TorrentPlayerView.swift:40-72`). A child-HWND player (mpv `wid`, or VLC's HWND output) can't have XAML or QML drawn over it.
- **Look (3):** FluentWinUI3 has been available since Qt 6.8 and is "designed for platforms running Windows 11 and above". It still runs on Windows 10, which Qt 6.12 supports ("Windows 10 (1809 or later)"), so Windows 10 gets the same Windows 11 look rather than a native Windows 10 one.
- **Mac (6):** Qt, libmpv and libtorrent all build on macOS. The same CMake project can therefore build and run on the Mac for UI and logic work. That is a development convenience only, not a shipped target. Windows-only code (sleep prevention, protocol registration) sits behind `#ifdef Q_OS_WIN`.
- **Non-admin (5):** a Qt app is a folder of DLLs plus an exe, so it installs per-user with no runtime prerequisites except the MSVC runtime, which windeployqt can bundle [unverified for 6.12].

**Rejected alternatives.**
- WinUI 3 / .NET: the best Windows 11 look, but nothing runs on the Mac. libtorrent needs a C ABI plus P/Invoke, and mpv would need D3D11 swap-chain interop from C#.
- Avalonia (C#): runs on the Mac, but has the same C ABI/P/Invoke cost for libtorrent, a less proven mpv embedding, and a non-native look.
- Tauri: web UI over native video needs a transparent-webview hack, and Rust libtorrent bindings are immature. The macOS review already rejected a Rust engine (`Improvements.md:126-127`).
- Qt Widgets: overlay controls over video are harder than in Quick, and it looks dated on Windows 11.

**Cost/risk.**
- I write the app logic in C++ instead of Swift. JSON, regex, HTTP and collation come from Qt (`QJsonDocument`, `QRegularExpression`, `QNetworkAccessManager`, `QCollator`).
- Qt 6.12 is "the last version to support Windows 10", so Windows 10 support ends with this LTS line.
- Qt is LGPLv3, linked dynamically (DLLs), which is fine.
- Deployed Qt adds roughly 40–60 MB to the install [unverified until M1 measures it].

## 2. Video playback: libmpv (shinchiro `mpv-dev-x86_64` builds), render API (OpenGL) inside Qt Quick

**Decision.** Use one player, libmpv, for both direct HTTP streams and torrent streams. Render through `mpv_render_context` with `MPV_RENDER_API_TYPE_OPENGL` into a Qt Quick item, with Qt's scene graph forced to OpenGL. Hardware decoding uses `hwdec=auto-safe`. Pin one dated shinchiro release (newest checked: 20261210, `mpv-dev-x86_64-20261210-git-afd386480c.7z`, 30.7 MB).

**Rationale.**
- **Codecs (1):** mpv's FFmpeg build covers MKV, HEVC, AC3/DTS and embedded subtitles. That is the reason the macOS app uses VLC for torrents (`TorrentPlayerView.swift:5-6`).
- **One player:** macOS sends direct URLs to AVPlayer, which cannot play MKV. Such streams fail with "Can't Play This Stream" (`Improvements.md:47-50`, `StreamsView.swift:240-245`). One player removes both that split and that bug.
- **Request headers:** mpv has `--http-header-fields=<field1,field2>`, so a stream's `behaviorHints.proxyHeaders` (`Addons.swift:396`, `StreamsView.swift:182-183`) can be sent [option checked from a doc summary, not verbatim]. libVLC has no general custom-header option (`Improvements.md:49` makes the same point) [unverified].
- **Options the macOS player relies on:**
  - start position: `--start=<seconds>` (verbatim in options.rst)
  - track lists, through the `track-list` property [unverified until M3]
  - a network cache size, through `--cache`/`--demuxer-max-bytes`, standing in for VLC's `:network-caching` (`TorrentPlayerView.swift:420-426`)
- **Stable release:** the shinchiro builds are dated, regular releases, while the macOS app is pinned to VLCKit `4.0.0-a26`, an alpha (`Package.resolved:10`).

**Rejected alternatives.**
- libVLC 3 + Qt: VLC's Qt integration is HWND-based (airspace problem), and it has no arbitrary HTTP headers [unverified].
- libVLC 4: still pre-release. That is the same alpha risk the macOS app carries (`Improvements.md:74`).
- mpv `wid` (child HWND): the simplest embed, but no QML can be drawn over the video.
- mpv `MPV_RENDER_API_TYPE_D3D11`: it exists in `render.h` and would avoid OpenGL on Windows. It is held in reserve as the fallback if OpenGL hwdec interop is slow (risk below). It isn't the first choice because the OpenGL path is the one with Qt examples and it also runs on the Mac.

**Cost/risk.**
- **Licence:** shinchiro's FFmpeg is built `--enable-gpl --enable-version3`, so the shipped `libmpv-2.dll` is GPLv3 and the distributed app must be GPLv3-compatible. See open question 1. An `mpv-dev-lgpl` variant exists [unverified that shinchiro ships one for x86_64].
- **OpenGL on Windows:** d3d11va zero-copy interop into OpenGL depends on WGL_NV_DX_interop driver support. Without it mpv falls back to copy-back decoding, which may stutter on 4K HEVC [unverified]. If M3 shows that, switch to the D3D11 render API.
- **Size:** about 100 MB unpacked [unverified, measured in M1]. The 7z archive is 30.7 MB.

## 3. Torrent engine: libtorrent-rasterbar v2.1.2 + the macOS patch, built through a vcpkg overlay port, called directly from C++

**Decision.**
- Build libtorrent **v2.1.2**, the tag the macOS app pins (`TorrentKit/build.sh:7`), with `TorrentKit/libtorrent-first-piece.patch` applied.
- Use a vcpkg overlay port: a copy of the official `libtorrent` port, with the ref set to v2.1.2 and the patch added. The official port is now 2.1.3.
- Link it statically into the app, with Boost from vcpkg.
- Port the session settings in `TorrentKit.mm:141-193` one for one, including the `dht_bootstrap_nodes` list and `max_out_request_queue=16`.

**Rationale.**
- **Integration (2):** this is the easiest possible case, because it is a native C++ call with no wrapper. The macOS app's measured tuning carries over as is: the settings, the patch, the 180 s linger and the deadline staggering (`streaming-startup-notes.md:76-85`).
- **Build:** vcpkg is preinstalled on the windows-2025 runner (`VCPKG_INSTALLATION_ROOT=C:\vcpkg`), and an overlay port is vcpkg's own mechanism for carrying a patch.
- **Why v2.1.2 and not 2.1.3:** the patch is known to apply to 2.1.2. Moving to 2.1.3 is a separate, measured change.

**Rejected alternatives.**
- Official vcpkg port 2.1.3 without the patch: this loses the two measured start-up fixes (`streaming-startup-notes.md:80-82`).
- Building libtorrent with a hand-written CMake/Boost script, as `build.sh` does: this duplicates what vcpkg already does on the runner.
- A C ABI wrapper over libtorrent: not needed, because the app is C++.
- librqbit (Rust): already rejected for losing deadline support (`Improvements.md:126-127`).

**Cost/risk.**
- The first CI build compiles Boost and libtorrent, which takes long [unverified, estimated 20–40 min]. Use the vcpkg binary cache (`actions/cache` on the vcpkg archives) after that.
- **Windows Firewall:** libtorrent listens on `0.0.0.0:0,[::]:0` (`TorrentKit.mm:151`). A non-admin user can't allow it through the firewall prompt, so inbound peers are blocked and only outbound connections work. That likely means fewer peers [unverified on a real machine; measured in M4].
- `TorrentKit.mm` catches no C++ exceptions on removed handles (`Improvements.md:6`). The Windows port wraps every handle call in `try/catch`, plus the `alive()` guard the macOS app already has (`TorrentEngine.swift:221-223`).

## 4. Local stream server: QTcpServer on 127.0.0.1, port 0

**Decision.** Port `LocalStreamServer.swift` to a `QTcpServer` bound to `QHostAddress::LocalHost`. It keeps the same behaviour:
- path `/<infoHash>/<fileIdx>.<ext>`
- Range parsing, with 200, 206, 404, 405 and 416 replies
- 256 KB chunks that wait for pieces
- hang-up detection that ends a request on seek

`ByteRange::parse` and `ByteRange::pieces` move over unchanged (`Torrent.swift:57-79`).

**Rationale.** mpv reads HTTP natively, so the macOS architecture is kept (`Improvements.md:113`: "blocking on missing pieces is the right design"). Binding to loopback avoids a firewall prompt for the server itself [unverified]. Qt already provides the socket, so no new dependency is needed.

**Rejected alternatives.**
- mpv `stream_cb` custom protocol (read callbacks straight from libtorrent): no HTTP hop, but blocking reads on mpv's thread and seek semantics would need reworking. The macOS review rated the VLC equivalent "only if the HTTP hop keeps producing bugs" (`Improvements.md:129-130`).
- An HTTP library (cpp-httplib etc.): an extra dependency for about 150 lines that Qt already covers.

**Cost/risk.**
- The unflushed-piece question from macOS (`Improvements.md:36-39`) carries over: is a piece readable from disk as soon as `have_piece` is true? M4's server test hashes the served bytes against the piece hash.
- Windows file sharing: reading the file while libtorrent writes it needs compatible share modes. `QFile` opens with read sharing [unverified against libtorrent's write handle; tested in M4].

## 5. Persistence: one JSON file per store under `%LOCALAPPDATA%\FreeHub`, written with `QSaveFile`

**Decision.**
- Keep the macOS UserDefaults keys and JSON shapes, one file each, under `QStandardPaths::AppLocalDataLocation`:
  - `installedAddons`
  - `disabledAddons`
  - `myList`
  - `watching`
  - `torrentStreaming`
  - `volume`
  - `networkCachingMs`
- Write each file atomically with `QSaveFile`.
- Keep the torrent cache in `%LOCALAPPDATA%\FreeHub\Torrents`, deleted at launch and at quit, as macOS does (`FreeHubStreamApp.swift:13,52`).

**Rationale.**
- The stores are tiny lists that are read once and rewritten whole (`MyList.swift:45-47`, `Watching.swift:72-74`, `AddonStore.swift:77-81`), so a file per key is the direct equivalent.
- `QSaveFile` never leaves a half-written file. UserDefaults gives the same guarantee on macOS.
- Uninstall can delete one folder, matching the macOS uninstall that deletes the container (`README.md:31`).

**Rejected alternatives.**
- QSettings (the registry, by default): it stores JSON blobs badly and is harder for uninstall to clean.
- SQLite: no queries are needed.
- Roaming AppData: the macOS data is per-machine too.

**Cost/risk.** None significant. Windows has no sandbox container, so the app can see the whole user profile; nothing here needs more.

## 6. Packaging/installer: Inno Setup 6.7.1, per-user (`PrivilegesRequired=lowest`), no MSIX

**Decision.**
- Build one `FreeHub-Setup.exe` with Inno Setup. It installs to `{localappdata}\Programs\FreeHub` with no UAC prompt.
- It adds a Start Menu shortcut and registers `stremio://` under `HKCU\Software\Classes\stremio`, matching the URL scheme in `Info.plist:7-17`.
- It appears in Settings → Apps for uninstall. Uninstall deletes `%LOCALAPPDATA%\FreeHub`.
- README gets a one-line PowerShell install command, mirroring the macOS `curl` command (`README.md:12-23`).

**Rationale.**
- **Non-admin (5):** `PrivilegesRequired=lowest` is Inno's per-user mode, and HKCU protocol registration needs no admin.
- **CI:** InnoSetup 6.7.1 is preinstalled on the windows-2025 runner.
- **Size (4):** one compressed exe [unverified, estimated 60–90 MB].

**Rejected alternatives.**
- MSIX: an unsigned or self-signed MSIX can't be installed without trusting a certificate (admin) or Developer Mode.
- WiX/MSI: more authoring for the same per-user result.
- Portable zip only: no `stremio://` registration, no uninstall entry, no Start Menu entry.

**Cost/risk.** If unsigned, SmartScreen shows "Windows protected your PC" on first run (see §8). Inno Setup 7 exists [unverified when it reaches the runner image]; pin to what the runner has.

## 7. Auto-update: none

**Decision.** There is no updater. Updating means running the install command again, which is exactly what macOS does (`README.md:12-23`, no update code anywhere in the repo).

**Rationale.** Nothing in the macOS app needs it (YAGNI).

**Rejected alternatives.**
- WinSparkle or Velopack: a new dependency plus a feed to host, for a feature the sibling app doesn't have.

**Cost/risk.** Users stay on old builds until they reinstall.

## 8. Code signing: ship unsigned first; Azure Artifact Signing is the upgrade

**Decision.** M7 releases are unsigned, and the README says what SmartScreen shows and how to proceed. Signing is open question 2.

**Rationale.** The cheapest trusted option is Azure Artifact Signing, formerly Trusted Signing. It has a Basic tier with 5,000 signatures/month and bills from account creation. The pricing page showed no figures, so the price is [unverified]. Eligibility for an individual (non-company) developer is also [unverified].

**Rejected alternatives.**
- OV/EV certificate from a CA: it costs more per year and needs a hardware token or cloud HSM.
- Self-signed: it does nothing for SmartScreen.

**Cost/risk.** Unsigned binaries trigger SmartScreen and some antivirus heuristics. Torrent clients are flagged more often than other apps [unverified].

## 9. Build and test from the Mac: GitHub Actions `windows-latest` (Windows Server 2025 image) for every Windows build; the Mac runs the same CMake project for logic/UI work; manual playback checks on a real Windows machine or a VM

**Decision.**
- **CI:** one workflow, `.github/workflows/windows.yml`, on `windows-latest`. It runs these steps:
  1. install Qt 6.12 with `jurplel/install-qt-action@v4`
  2. download the pinned shinchiro `mpv-dev-x86_64` archive and check its SHA-256
  3. build libtorrent and Boost through vcpkg with the overlay port
  4. `cmake --build`
  5. `ctest`
  6. `windeployqt`
  7. upload the zip (M1–M6), or `iscc` → `FreeHub-Setup.exe` attached to a GitHub Release on tags (M7)
- **Mac:** `cmake` + `ctest` locally for the logic tests and for running the UI.
- **Playback/installer checks:** these need a Windows desktop session, a real x64 PC or a VM (open question 3).

**Rationale.**
- **Mac (6):** CI runs real MSVC on real Windows. The runner image has VS 2022 17.14, CMake 3.31.6, vcpkg and InnoSetup 6.7.1. I start it with `git push` and read it with `gh run watch` / `gh run download`, all from the Mac.
- With Qt, most edit-build-run cycles happen on the Mac in seconds. CI is then only the Windows proof.

**Rejected alternatives.**
- Cross-compiling from the Mac (mingw-w64/clang-cl + xwin): Qt, vcpkg-libtorrent and the MSVC-built libmpv would all need a second toolchain. It is fragile, and it still can't run Windows binaries.
- A Windows VM as the only build machine: it works, but builds compete with the Mac for memory. On Apple Silicon it is Windows 11 ARM running x64 under emulation, which says little about real playback performance.

**Cost/risk.**
- Windows runner minutes are free on public repos. On private repos they cost more than Linux [unverified multiplier] (open question 5).
- A clean libtorrent build makes the first CI run slow until the vcpkg cache is warm.
- The Mac build of the same project needs Qt, mpv, cmake and ninja installed on the Mac, which needs approval (see "first command" in plan.md).

## 10. macOS-specific behaviour and its Windows mapping

| macOS | Source | Windows |
|---|---|---|
| App Sandbox, network client/server entitlements | `FreeHubStream.entitlements:5-12` | Not needed. Firewall caveat in §3. |
| `files.user-selected.read-only` (no code uses it) | `FreeHubStream.entitlements:13-15`, `Improvements.md:69` | Dropped (nothing uses it). |
| ATS `NSAllowsArbitraryLoadsForMedia` | `Info.plist:18-23` | Not needed. Windows has no ATS, so plain-http add-ons also work. |
| `stremio://` URL scheme, `onOpenURL` | `Info.plist:7-17`, `FreeHubStreamApp.swift:173-178` | HKCU protocol key (installer). A second launch forwards the URL to the running instance over `QLocalServer`, a single-instance mechanism Windows requires. |
| AVKit `AVPlayerView` for direct streams, incl. Picture in Picture | `StreamsView.swift:163-270` | mpv player with the torrent player's controls. PiP: open question 6. |
| VLCKit player, `VLCVideoView` | `TorrentPlayerView.swift:371, 527-538` | mpv render item (§2) |
| `ProcessInfo.beginActivity(.idleDisplaySleepDisabled)` | `TorrentPlayerView.swift:124-128` | `SetThreadExecutionState(ES_CONTINUOUS \| ES_DISPLAY_REQUIRED \| ES_SYSTEM_REQUIRED)` while playing. Reset with `ES_CONTINUOUS` on close. |
| Native full screen + title-bar hiding | `TorrentPlayerView.swift:542-607` | `Window.FullScreen` visibility. Esc leaves full screen first, then the player. |
| `NSCursor.setHiddenUntilMouseMoves` | `TorrentPlayerView.swift:113` | Blank cursor on the video item while the controls are hidden |
| Trackpad page swipes | `SwipeNavigation.swift:21-82` | Mouse Back/Forward buttons (XButton1/2) and Alt+←/→, the Windows conventions. Two-finger sideways scroll is not used as a back gesture on Windows. |
| Menu-bar commands ⌘F, ⌘[ ⌘], ⌘R, ⌘, | `FreeHubStreamApp.swift:29-40`, `StreamsView.swift:63` | Ctrl+F, Alt+←/→, Ctrl+R/F5, Ctrl+, |
| `.glassEffect` panels, SF Symbols | `TorrentPlayerView.swift:182, 354` | Translucent dark panel with a `MultiEffect` blur. Icons from the Segoe MDL2 Assets font, present on Windows 10 and 11 [unverified on every SKU]. |
| SwiftUI animations, Reduce Motion | `PosterFlight.swift`, `MetaDetailView.swift:16` | QML `Behavior`/`SpringAnimation`. Reduce motion follows Windows "Animation effects" (`SPI_GETCLIENTAREAANIMATION`). |
| Settings window | `FreeHubStreamApp.swift:42-44, 330-348` | A Settings page or dialog in the same window |
| `os.Logger` category "play" | `TorrentEngine.swift:30-61` | `QLoggingCategory("play")`, written to `%LOCALAPPDATA%\FreeHub\play.log` |

---

## Open questions

1. **Licence.** Shipping shinchiro's GPLv3 `libmpv-2.dll` makes the distributed app GPLv3-bound. Is FreeHub-windows going to be a public GPL-compatible repo? If not, we need an LGPL libmpv build (unverified availability).
2. **Signing.** Ship unsigned with a SmartScreen note (default), or set up Azure Artifact Signing (monthly fee, eligibility unverified)?
3. **Test machine.** Do you have a real x64 Windows 10/11 PC for the M3–M7 manual checks? Otherwise the fallback is a Windows 11 ARM VM (UTM/Parallels) on this Mac, where x64 runs under emulation and playback timings won't be representative.
4. **Test media.** M3's automated player test needs a small MKV (HEVC + AC3 + SRT) committed under `tests/media/`. That needs ffmpeg once, on the Mac (install) or on the Windows machine. Which do you prefer?
5. **Repo.** Public or private GitHub repo? Windows runner minutes are free only for public repos.
6. **Picture in Picture.** The macOS app has it only for direct streams, through AVKit (`StreamsView.swift:265`). Windows has no system PiP for a custom player. Drop it (the plan's default), or build a small always-on-top window?
7. **Subtitles badge.** macOS shows a "Subtitles" capability badge but never requests the subtitles resource (`Improvements.md:72`). Copy that as is (the plan's default: parity), or drop the badge?

## Sources checked (2026-12-16)

- Qt 6.12 supported platforms: https://doc.qt.io/qt-6/supported-platforms.html
- FluentWinUI3 style: https://doc.qt.io/qt-6/qtquickcontrols-fluentwinui3.html
- mpv options: https://github.com/mpv-player/mpv/blob/master/DOCS/man/options.rst
- mpv render API: https://github.com/mpv-player/mpv/blob/master/include/mpv/render.h
- shinchiro builds: https://github.com/shinchiro/mpv-winbuild-cmake/releases
- libtorrent tags (v2.1.3 latest, v2.1.2 exists): https://github.com/arvidn/libtorrent/tags
- vcpkg libtorrent port (2.1.3): https://github.com/microsoft/vcpkg/blob/master/ports/libtorrent/vcpkg.json
- Runner image: https://github.com/actions/runner-images/blob/main/images/windows/Windows2025-Readme.md
- install-qt-action: https://github.com/jurplel/install-qt-action
- Inno Setup PrivilegesRequired: https://jrsoftware.org/ishelp/topic_setup_privilegesrequired.htm
- SetThreadExecutionState: https://learn.microsoft.com/windows/win32/api/winbase/nf-winbase-setthreadexecutionstate
- Artifact Signing pricing: https://azure.microsoft.com/pricing/details/artifact-signing/

---

## Answers and decisions, 2026-12-16 (after the plan)

- **Repo:** public, github.com/f220b/FreeHub-windows. Windows CI minutes are free (open question 5 closed).
- **Test machine:** a real x64 Windows PC for manual checks (open question 3 closed).
- **Test media:** CI makes the M3 sample MKV with ffmpeg; nothing is installed on the Mac (open question 4 closed).
- **Licence:** still open (question 1). No LICENSE file until you decide.
- **Signing, PiP, Subtitles badge:** plan defaults stand until you say otherwise: unsigned, no PiP, badge kept.
- **libtorrent port:** the overlay in `ports/libtorrent/` is vcpkg's own port at the commit that shipped 2.1.2 (microsoft/vcpkg `da3634cc`), unchanged except that `libtorrent-first-piece.patch` is added to `PATCHES`. WebTorrent is off (`default-features: false`), as in the macOS build (`TorrentKit/build.sh:26`). Unlike macOS, the vcpkg port always builds with OpenSSL, so https trackers will work. That costs a larger binary.
- **libmpv import library:** shinchiro's `mpv-dev` archive contains only MinGW's `libmpv.dll.a`, with no `.def` or `.lib` (checked in `packages/mpv.cmake`). CI makes `mpv.lib` from `dumpbin /exports libmpv-2.dll` plus `lib /def`. Rejected: linking the MinGW `.dll.a` with MSVC (not reliable), and loading libmpv at runtime with `LoadLibrary` (adds code).
- **vcpkg triplet:** `x64-windows-static-md`, which links libtorrent, Boost and OpenSSL statically, with the dynamic CRT that Qt uses.
- **Generator:** Visual Studio 17 2022 (multi-config, so `--config Release` / `ctest -C Release`). `ilammy/msvc-dev-cmd@v1` is used only so that `dumpbin` and `lib` are on PATH.
- **Generator, revised:** Ninja with `CMAKE_BUILD_TYPE=Release`, replacing "Visual Studio 17 2022". CI run 49865461586 found that windows-latest now ships Visual Studio 2026 (18.0, MSVC 14.52) and no VS 2022, so the hard-coded generator failed. Ninja uses whatever MSVC `msvc-dev-cmd` sets up. Qt's `msvc2022_64` binaries link with MSVC 14.52 because the MSVC 14.x ABI is stable [unverified until the next run links].
