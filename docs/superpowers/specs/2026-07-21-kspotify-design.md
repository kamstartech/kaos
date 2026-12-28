# kspotify — Native SailfishOS Spotify Client

**Date:** 2026-07-21
**Author:** Claude Code (brainstorming session)
**Device:** Xiaomi Mi Mix 3 (perseus)
**Status:** Design approved, pending implementation plan

---

## Problem Statement

There is no Spotify client for this device's SailfishOS install. The user wants full playback (not just a remote control for some other already-playing device): search, browse playlists/library, and have the phone itself act as the audio output, with playback control surfaced through SailfishOS's normal system UI (lockscreen, Events view) rather than living only inside a bespoke in-app player screen.

Spotify does not offer a native Linux/aarch64 playback SDK. The two building blocks available are:

- **Spotify Web API** — HTTP/JSON, handles search, playlists, library, and remote playback control (`play`/`pause`/`transfer` on a named device), but does not itself decode or stream audio.
- **librespot** (`librespot-org/librespot`) — an open-source, from-scratch reimplementation of Spotify's Connect protocol in Rust. It registers itself as a real Spotify Connect device and does the actual audio decode/stream. **Correction (post-approval, verified against upstream during implementation):** librespot has no `mpris` feature in any tagged release (checked v0.6.0 through v0.8.0's `Cargo.toml` directly) — it does not expose `org.mpris.MediaPlayer2` itself. It does have a real `--onevent <script>` hook (confirmed in `player_event_handler.rs`) firing on every playback event with env vars (`PLAYER_EVENT`, `TRACK_ID`, `NAME`, `ARTISTS`, `ALBUM`, `DURATION_MS`, `POSITION_MS`), but no inbound control API of its own.

## Goal

Build `kspotify`, a Silica app that:

1. Runs `librespot` as a background Connect playback engine on-device.
2. **Is itself the MPRIS server** (`org.mpris.MediaPlayer2.kspotify`), fed by librespot's `--onevent` hook for Now Playing state, and displays that same state in-app — SailfishOS's own lockscreen renders it natively as long as the kspotify app process is alive in the background (normal Silica app lifecycle; see Verified Findings and Architecture).
3. Uses the Web API (OAuth2 PKCE) for search, playlist/library browsing, telling Spotify to start playback on the local librespot device, and — since librespot has no local control surface — for all transport control (play/pause/next/previous/seek) too.

**v1 scope (this design's bar for "done"):** Now Playing (art, transport, seek), Search (tracks/albums/artists), Playlists (list + open + play). Playlist/library *editing*, offline queue management, and Bluetooth/AVRCP-specific tuning are explicitly out of scope for v1.

## Non-Goals

- Not building or bundling a Rust toolchain into the Sailfish SDK/scratchbox2 target. `librespot` is cross-compiled on the host and vendored into the RPM as a prebuilt static aarch64 binary — the RPM build never compiles Rust.
- Not implementing the Spotify Web Playback SDK (browser/EME-DRM based) — not viable without embedding a DRM-capable web engine, ruled out as disproportionate to this project's existing stack.
- Not embedding librespot in-process via FFI (Approach B, rejected) — a separate service keeps the app and the playback engine independently restartable and avoids a Rust↔Qt FFI bridge for no v1 benefit.
- Not handling free-tier Spotify accounts — this design assumes Premium (confirmed by user), which librespot needs for reliable, unrestricted playback.

---

## Verified Findings (checked against the actual build target, not assumed)

Checked directly against `/srv/sailfishos/targets/xiaomi-perseus-aarch64` (the Sailfish SDK target this device's port builds from), since the whole "will this even show lockscreen controls" question can't be answered from general Sailfish knowledge alone on a community-ported device:

- `usr/share/lipstick-jolla-home-qt5/lockscreen/LockItem.qml` — the device's actual lockscreen QML source — directly references `MprisPlayerControls` / `MprisManagerControls` from the `Sailfish.Media` QML module. This is the real, present-in-this-target consumer of MPRIS state, not a theoretical stock-Sailfish behavior.
- Those `Sailfish.Media` components sit on top of `Amber.Mpris` (`libambermpris.so` + its QML plugin), both present in the target.
- `mpris-proxy` (BlueZ's MPRIS→AVRCP bridge, for car stereo/BT headset controls) is installed and enabled via `usr/lib/systemd/user/post-user-session.target.wants/mpris-proxy.service` — independent confirmation that MPRIS is a live, wired-up mechanism in this device's user session, not dead code.
- No Rust toolchain exists anywhere in the Sailfish target, MerSDK tooling (`/srv/sailfishos/toolings`), or scratchbox2 (`SailfishOS-latest-aarch64`) — only the host machine has `rustc`/`cargo`. This confirms the "cross-compile on host, vendor the binary" approach is necessary, not optional.
- **Caveat, not yet verified live:** the above confirms the *plumbing* exists in the SDK target. No project memory records anyone having actually observed the lockscreen media widget render for a real player on the flashed device. Given this project's history of audio-stack surprises (Q6ASM session leaks, PCM format mismatches, HAL crash-loops), treat this as high-confidence, not proven, until the Phase 0 smoke test below runs.

---

## Architecture

```
┌───────────────────────────────────────────────────────────────┐
│ SailfishOS (device)                                            │
│                                                                  │
│  lipstick / LockItem.qml ── renders MprisPlayerControls          │
│         ▲ (D-Bus session bus: org.mpris.MediaPlayer2.*)         │
│         │                                                        │
│  librespot (systemd --user service, prebuilt aarch64 binary)    │
│    - registers as a real Spotify Connect device                 │
│    - actually decodes/streams audio → PulseAudio/droid-audio    │
│    - fires --onevent hook on every playback event                │
│         │ dbus-send (onevent-hook.sh)                            │
│         ▼                                                        │
│  kspotify app (Silica QML + C++)                                │
│    ├─ MprisServer (QtDBus) — IS the MPRIS server                 │
│    │    (org.mpris.MediaPlayer2.kspotify); fed by onevent hook;   │
│    │    forwards Play/Pause/Next/Previous/Seek to WebApiClient  │
│    ├─ WebApiClient (QNetworkAccessManager) — search/playlists/  │
│    │    library, OAuth PKCE, token refresh, transport control    │
│    └─ Pages: Onboarding, NowPlaying, Search, Playlists          │
│                                                                  │
│  Spotify's servers (Web API + Connect protocol) ── bridge       │
│    between WebApiClient's "play this" calls and librespot's     │
│    own Connect session; kspotify never talks Connect directly.  │
└───────────────────────────────────────────────────────────────┘
```

### Why this split (Approach A, chosen over two rejected alternatives)

- **Rejected: embed librespot via FFI in-process.** More control over playback-state sync, but adds a Rust↔Qt FFI bridge and makes a librespot crash take the whole UI down with it. No v1 requirement needs that tightness.
- **Rejected: Spotify Web Playback SDK.** Browser/EME-DRM based, not available as a native Linux/Qt library — would require embedding a full DRM-capable web engine, disproportionate to every other native-binary pattern this project uses.
- **Chosen:** librespot as an independently-restartable background service; `kspotify` itself is the MPRIS server (not a client of librespot, which has no MPRIS support — verified against upstream), fed by librespot's `--onevent` hook, with all "what to play" and transport-control decisions routed through the Web API rather than a bespoke protocol.

---

## Components

1. **`kspotify` Silica QML app** — Onboarding, Now Playing, Search, Playlists pages on a `PageStack`; pulley-menu navigation (no tab bar); `CoverActionList` with play/pause/skip for the app switcher cover; `Theme.*`-driven styling (brand green reserved for small accents only).
2. **OAuth PKCE flow** — **Correction (post-approval):** the original design used an embedded WebView with a custom redirect scheme (`kspotify://callback`). That's broken by construction: Google (and other providers Spotify federates login through) actively blocks OAuth logins from generic embedded WebViews. The real flow launches Spotify's `/authorize` page in the device's system browser (`Qt.openUrlExternally`) and uses a loopback HTTP redirect (`http://127.0.0.1:43812/callback`, RFC 8252's recommended native-app pattern — also what librespot's own `--enable-oauth` uses internally) instead of a custom URI scheme, avoiding any need to register kspotify as an OS-level scheme handler or get an already-running Silica app reactivated with new launch arguments.
3. **Token storage** — Sailfish Secrets API by default; falls back to an encrypted local config file if Secrets API integration proves disproportionately heavy for v1 (an implementation-time call, not a scope change).
4. **`librespot`** — prebuilt static aarch64 binary, cross-compiled on the host (not scratchbox2), vendored into the RPM; runs as a `systemd --user` service (`Restart=on-failure`), device name `kspotify (<device>)`; fires `--onevent <script>` on every playback event (no MPRIS support of its own — verified against upstream, no tagged release has ever had an `mpris` feature).
5. **`MprisServer` (C++, QtDBus)** — *is* `org.mpris.MediaPlayer2.kspotify`; ingests librespot's `--onevent` hook data via a private `org.kspotify.NowPlayingUpdate` interface; exposes standard `org.mpris.MediaPlayer2`/`org.mpris.MediaPlayer2.Player` for the lockscreen; forwards `Play`/`Pause`/`Next`/`Previous`/`Seek` to `WebApiClient` since librespot has no local control surface.
6. **`WebApiClient` (C++, QNetworkAccessManager)** — search, playlists, saved tracks, `GET /v1/me/player/devices`, `PUT /v1/me/player/play`, transport control (pause/resume/next/previous/seek), token refresh.

## Data Flow

1. First run → Onboarding page → PKCE auth in the system browser (loopback HTTP redirect, not an embedded WebView) → exchange code for access + refresh token → store via Secrets API.
2. App launch starts the librespot user service if not already running; it registers itself as a Connect device.
3. librespot's `--onevent` hook fires on every playback event, forwarding state to kspotify's own `org.kspotify.NowPlayingUpdate`/`Update` over D-Bus; kspotify translates that into MPRIS `PropertiesChanged` on its own `org.mpris.MediaPlayer2.kspotify` object, which both the lockscreen and the in-app Now Playing page consume — no separate code path needed for either. Transport taps (lockscreen or in-app) call `MprisServer`'s `Play`/`Pause`/`Next`/`Previous`/`Seek`, which forward to `WebApiClient`.
4. Search/Playlists call the Web API directly. Tapping a result resolves librespot's `device_id` (cached after the first `GET /v1/me/player/devices` call) and calls `PUT /v1/me/player/play` targeting it. Spotify's servers hand the stream to librespot over Connect; the onevent hook then reflects the change back into the UI automatically — `kspotify` never has to reconcile "what's playing" itself.
5. On a `401`, refresh the access token once via the refresh-token grant and retry; if the refresh itself fails, drop back to Onboarding for re-auth.

## Error Handling

- librespot crash → systemd `Restart=on-failure` with backoff; `kspotify` polls `systemctl --user is-active kspotify-librespot.service` (since kspotify itself now owns the MPRIS name permanently, a bus-name watch can no longer signal librespot's liveness) and shows a "Reconnecting to playback engine…" banner rather than a silent-looking dead UI.
- Stale/missing `device_id` (phone rebooted, librespot restarted with a new Connect session) → re-resolve once via `GET /v1/me/player/devices` before surfacing an error toast.
- Network offline → Search/Playlists show a `ViewPlaceholder` "No network connection"; a single offline banner covers the fact that playback, search, and browsing all require network (librespot streams, it doesn't cache).
- `403 Premium required` (shouldn't occur given confirmed Premium, but the API can return it if account state changes) → plain error message, no silent retry loop.
- OAuth cancel/failure → return to Onboarding, no crash.

## Testing

- **Phase 0 smoke test (do this before writing any app code):** run any minimal MPRIS-exposing test player on-device and confirm the lockscreen widget actually renders. This is the one assumption in this whole design that hasn't been observed live, so it gets verified first, cheaply, in isolation.
- Manual: OAuth PKCE round-trip against a real Spotify account and the dev-registered app (Client ID + redirect URI — registered by the user at developer.spotify.com, not something done on their behalf).
- Manual: confirm librespot shows up as a device in the official Spotify app's device picker, and that starting playback from `kspotify` is visible there too.
- Manual: Web API search/playlists → play-transfer flow end-to-end.
- Automated (unit-level only — the librespot/MPRIS integration itself is inherently manual/on-device): Web API response parsing (search/playlist JSON → QML models) and the token-refresh state machine, since that's the logic most likely to have subtle bugs.

## Repo Layout

New, independent git repo (matching this project's pattern where each `hybris/mw/*` component is its own checkout, e.g. `harbour-containers`):

```
hybris/mw/kspotify/
├── kspotify.pro
├── kspotify.desktop
├── icons/
├── qml/
│   ├── kspotify.qml
│   └── pages/
│       ├── Onboarding.qml
│       ├── NowPlaying.qml
│       ├── Search.qml
│       └── Playlists.qml
├── src/                        # MprisServer, WebApiClient, TokenStore
├── 3rdparty/librespot/         # vendored prebuilt aarch64 binary + systemd unit template + onevent hook
├── rpm/
│   ├── kspotify.yaml
│   ├── kspotify.spec
│   └── kspotify.changes*
├── translations/
└── docs/superpowers/specs/     # this design doc, once the repo exists
```

## Prerequisites (user-side, before implementation starts)

- Register a Spotify Developer app at developer.spotify.com to get a Client ID and set the redirect URI to `http://127.0.0.1:43812/callback` (loopback HTTP, not the original `kspotify://callback` custom scheme) and required scopes (`user-read-playback-state`, `user-modify-playback-state`, `playlist-read-private`, `user-library-read`, at minimum).
- Confirm the account used has Spotify Premium (already confirmed).
