# Brief: upstream + sister-device comparison (gmp-generate-info hang, minisf/camera boot integration)

RESEARCH ONLY — do not edit source, do not change anything on the device. Produce a
full comparative report for Claude to decide on. This runs in parallel with / instead
of further live hang-debugging: the goal is to find out how everyone else does this so
we're not inventing a fix in a vacuum.

## Why this brief exists
We (perseus) added `minimedia` + `minisf` to the Sailfish boot-start list for camera
support. That is suspected of breaking `gmp-generate-info.sh` (an oneshot first-boot
script), which hangs `oneshot-root.service`, which blocks `start-autologin`, which is
why the device goes black-screen with no user account. Before we hand-patch anything,
compare against (a) upstream hybris-hal / droid-config-common defaults, and (b) other
SDM845 (or same-generation) device ports that have working camera + boot, to see what
they actually do differently.

## Part A — Upstream comparison
1. Find the upstream/generic source of these files as shipped by SailfishOS OBS /
   sailfishos hybris-hal templates (search local `.repo`/manifest, `hybris/hybris-boot`,
   or `hybris/droid-configs-device` submodule history; also check
   `github.com/sailfishos/droid-config-common`, `github.com/mer-hybris/droid-hal-configs`,
   `github.com/sailfishos/droid-hal-version` if network/mirrors are available offline —
   otherwise use whatever cached copies exist under `.repo/` or `out/`):
   - `droid-hal-startup.sh` — generic/template version. Does it include `minimedia`/
     `minisf` in ANY stock boot-start loop, or is that perseus-specific?
   - `gmp-generate-info.sh` — is this a stock Sailfish/Mozilla-embed-lite package file
     (rpm: probably `gecko-*`, `qtmozembed`, or `sailfish-browser`-related) or something
     we/previous porters added? `rpm -qf` it on-device if present:
     `rpm -qf /usr/lib/oneshot.d/gmp-generate-info.sh` (or wherever it lives —
     confirm exact path first: `find / -iname 'gmp-generate-info*' 2>/dev/null`).
   - Find its rpm's spec/source (search `rpm/*.spec` in source tree, or the packaging
     repo) — what does the script actually do end to end, and what does upstream
     assume is already running when it fires?
2. Report: is `gmp-generate-info.sh` a GENERIC Sailfish component (ships on every
   device) or something perseus-specific/hand-added? If generic, every other SDM845
   port has it too and does NOT hang — meaning the bug is 100% in what perseus does
   differently (our minimedia/minisf boot list), not the script itself.

## Part B — Sister-device comparison (same/similar chipset)
Identify other SailfishOS community ports on Snapdragon 845 (or same hybris-15/16 era)
with a WORKING camera and WORKING boot — e.g. devices like `beryllium`, `dipper`,
`polaris`, `wayne`, `fajita`, `enchilada`, `guacamole`, `cepheus`, `tissot`, or any
others you can find references to (check local jolla/sailfishos-porters mirrors,
`.repo/manifest.xml` remotes, cached hadk-faq/hadk-helpers, or any vendor trees present
under `device/` or `hybris/` for other SDM845 codenames — do not fetch external URLs if
we have no network; use whatever is locally mirrored/cached first and say so if nothing
is available).
For each device you can find real source for, report:
1. Does its `droid-hal-startup.sh` (or device-specific override) start `minimedia`/
   `minisf` (or equivalents) at boot the same way perseus does now, or differently
   (e.g. started on-demand by the camera app via DBus/socket-activation instead of
   unconditionally at boot)?
2. Does it run a second SurfaceFlinger instance at all, or does it use a different
   camera path (e.g. droidmedia without SF, or a headless SF invocation flag)?
3. Any equivalent to `/data/misc/camera` or gmp-generate-info in their tree — same
   hang risk avoided how?

## Part C — Synthesis
Given A and B:
- State plainly whether `gmp-generate-info.sh` is stock (so the bug is entirely
  perseus's minisf/minimedia boot-start addition) or non-stock.
- State whether ANY reference device starts a second SurfaceFlinger unconditionally at
  boot like we do, or whether the pattern everywhere else is on-demand/socket-activated.
- Give your best-evidence PROPOSAL for what perseus should actually do (e.g.
  "socket-activate minisf only when jolla-camera opens it" or "the whole minisf-at-boot
  approach is non-standard, camera should use minimedia only, no minisf at all") —
  but STOP here. Do not implement. Wait for Claude's decision.

## Constraints (same as always)
- No ROM builds. No source edits. No device changes.
- Don't touch `.agents/`.
- If no network access for upstream repos, say so explicitly and report what you found
  from local/cached sources only — don't guess or fabricate upstream behavior.

## Reporting
Terse, factual, evidence-backed, split into Part A / Part B / Part C exactly as above.
Cite exact file paths / rpm names / device codenames for every claim. Flag anything
inconclusive as "UNKNOWN — no local reference found" rather than guessing.
