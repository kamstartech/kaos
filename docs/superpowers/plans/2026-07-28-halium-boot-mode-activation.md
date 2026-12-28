# Halium Boot Mode: Activation & Install Pipeline Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Activate the already-implemented `type=halium` boot personality in trampoline/multirom for the `ubuntu-touch` distro, fix the install pipeline so a real Ubuntu Touch rootfs downloads and extracts correctly, and update `phosh-app` so its UI can trigger and reflect this new boot mode — without regressing the already-working SailfishOS boot path.

**Architecture:** `system/extras/multirom/{multirom.c,trampoline/trampoline.c}` already contain a complete, working `type=halium` code path (verified by reading the source, not assumed) that skips SailfishOS-style hybris partition bind-mounts and defers to `lxc-android-config` instead. The only missing piece at that layer is a one-line `distros.conf` data change. Everything else in this plan is: (1) fixing the install pipeline (`kaos-chroot-install`, `distros.json`, a new dynamic URL resolver) so a real, correctly-formatted Ubuntu Touch rootfs actually lands on disk where trampoline expects it, and (2) teaching `phosh-app` to trigger a reboot instead of a live namespace start for Halium-tagged distros. Android-as-LXC-container work (mounting partitions inside the new root, the init disable list, the shared `/var/lib/android-data` mount) is explicitly **out of scope** for this plan — the design spec defers it to empirical on-device work, and this plan's own Milestone 0 (Task 10) validates the trampoline/install pipeline independently of it.

**Tech Stack:** C (trampoline/multirom, AOSP init), POSIX shell (`kaos-chroot-install`, Android's `/system/bin/sh` — not bash), Java 17 (phosh-app, Gradle 8.9.3, no existing test infra — this plan adds JUnit 4 for the one genuinely unit-testable piece), JSON (`distros.json`), INI-style config (`distros.conf`).

## Global Constraints

- **Never build, flash, or reboot the device.** Per this project's own convention, only the user builds the ROM and only the user reboots the physical device. Every task that needs an on-device result ends with instructions *for the user* to build/flash/reboot/report back — the agent does not run these commands itself.
- **The SailfishOS boot path must not regress.** It shares the exact `trampoline.c`/`multirom.c` code this plan's Task 2 activates a new branch in. `distros.conf`'s `[sailfish]` section is never touched by this plan.
- **Scope is `ubuntu-touch` only.** Do not generalize to `droidian`/`mobian` in this plan — they're already tagged Halium-based in `distros.conf` but are explicitly future work per the design spec.
- **`kaos-chroot-install` runs on-device under Android's `/system/bin/sh`, not bash.** Do not use bash-only syntax when editing it.
- Design reference: `docs/superpowers/specs/2026-07-28-halium-boot-mode-design.md` — every task below cites the exact Component/Finding it implements.

---

## File Structure

- **Modify** `device/xiaomi/perseus/kaos/scripts/distros.conf` — flips `[ubuntu-touch]` to `type=halium`, corrects `archive_format`.
- **Modify** `device/xiaomi/perseus/kaos/scripts/kaos-chroot-install` — F5 fix: recognize the `system/`-wrapped archive layout.
- **Modify** `kaos/apps/phosh-app/res/raw/distros.json` — F4 part 1: correct static fields for the Ubuntu Touch variant.
- **Create** `kaos/apps/phosh-app/src/com/kaos/phosh/UbportsRootfsResolver.java` — F4 part 2: resolves the real, current rootfs download URL at deploy time.
- **Create** `kaos/apps/phosh-app/test/com/kaos/phosh/UbportsRootfsResolverTest.java` — unit tests for the resolver's JSON-parsing logic.
- **Modify** `kaos/apps/phosh-app/build.gradle` — adds JUnit 4 test dependency and a `test` source set.
- **Modify** `kaos/apps/phosh-app/src/com/kaos/phosh/SetupManager.java` — wires the resolver into `deploy()`.
- **Modify** `kaos/apps/phosh-app/src/com/kaos/phosh/DistroManager.java` — F1: adds an `isHalium()` helper to `DistroConfig`.
- **Modify** `kaos/apps/phosh-app/src/com/kaos/phosh/StatusManager.java` — F3: skips live-namespace polling for Halium-tagged distros.
- **Modify** `kaos/apps/phosh-app/src/com/kaos/phosh/RomDetailsActivity.java` — F2: branches the "start" button.
- **Modify** `kaos/apps/phosh-app/src/com/kaos/phosh/MainActivity.java` — F2: same branch, dashboard quick-start button.
- **Modify** `device/xiaomi/perseus/kaos/nethunter/UBUNTU_TOUCH_DUAL_BOOT.md` — Component G: mark superseded.

---

### Task 1: Establish the SailfishOS regression baseline (pre-change)

**Files:** none (manual verification task — produces a recorded baseline, no code changes)

**Interfaces:**
- Produces: a written baseline record (timestamp + observed behavior) that Task 11's final regression check compares against.

This is Milestone -1 from the design spec, run for the first time *before* any other task in this plan touches shared trampoline/multirom code.

- [ ] **Step 1: Ask the user to confirm the device's current build already includes today's `type=halium` groundwork in `multirom.c`/`trampoline.c`.**

This plan builds on top of `system/extras/multirom/multirom.c` and `system/extras/multirom/trampoline/trampoline.c` as they exist right now (containing the `type=halium` branch already read and confirmed during design). Ask the user: has this exact trampoline/multirom source already been built and flashed to the device, or is the device still running an older build? This determines whether "current behavior" below reflects today's source or an older one.

- [ ] **Step 2: Ask the user to reboot into SailfishOS on the real device and confirm it boots normally.**

```
adb shell "reboot hybridos,sailfish"
```

Wait for the device to finish booting. Confirm: lipstick starts, the lock screen / home screen renders, no boot loop.

- [ ] **Step 3: Record the baseline.**

Write down (in the task-tracking notes for this plan, not a new file): the date/time this was confirmed, and "SailfishOS boots normally on the pre-Task-2 build" or a description of any pre-existing issue observed. If SailfishOS is *already* broken before any of this plan's changes, stop here and fix that first — this plan must not be blamed for a pre-existing regression, and Task 11 needs a known-good baseline to compare against.

- [ ] **Step 4: Confirm with the user before proceeding to Task 2.**

Do not proceed to Task 2 until the user has confirmed Step 2's result.

---

### Task 2: Activate `type=halium` for `ubuntu-touch` in `distros.conf`

**Files:**
- Modify: `device/xiaomi/perseus/kaos/scripts/distros.conf`

**Interfaces:**
- Consumes: nothing new — activates the already-implemented `multirom.c`/`trampoline.c` `type=halium` branch (design spec Components A & B, Prior Art).
- Produces: `DistroConfig.type == "halium"` for `ubuntu-touch` when parsed by `DistroManager.java` (`case "type": d.type = value;`, `DistroManager.java:230`) — this is what Task 8's `isHalium()` helper reads. No new distros.conf key is needed for the app-side discriminator; the existing `type=` field already serves both the trampoline and the app.

This is a pure data change — no new code. It's its own task because it's the single line that turns on everything Components A/B already implemented, and because getting it wrong (typo, wrong section) has an outsized blast radius given Task 1's regression concern.

- [ ] **Step 1: Locate the current `[ubuntu-touch]` section.**

Current content (`device/xiaomi/perseus/kaos/scripts/distros.conf`):

```ini
[ubuntu-touch]
type=directory
path=ubuntu-touch
arch=arm64
shell=/bin/bash
init=/sbin/init
hostname=ubuntu-touch
status=installed
url=local
archive_format=tar.bz2
mode=hybridos
official_path=/data/.stowaway/ubuntu-touch
```

- [ ] **Step 2: Change `type=directory` to `type=halium` and correct `archive_format`.**

```ini
[ubuntu-touch]
type=halium
path=ubuntu-touch
arch=arm64
shell=/bin/bash
init=/sbin/init
hostname=ubuntu-touch
status=installed
url=local
archive_format=tar.xz
mode=hybridos
official_path=/data/.stowaway/ubuntu-touch
```

`archive_format=tar.bz2` was stale leftover metadata from before this design's research established the real rootfs format (`tar.xz`, confirmed against the actual downloaded file — design spec Prior Art / F4). Correcting it here since this task is already touching this exact section; it matters for `kaos-chroot-install`'s boot-time `do_auto_install` fallback (`DEFAULT_ARCHIVE=".../${DISTRO_NAME}-rootfs.${DISTRO_ARCHIVE_FMT:-tar.xz}"`), even though the app-driven install path (Task 3–6) passes an explicit archive path and doesn't consult this field directly.

- [ ] **Step 3: Confirm no other section was accidentally touched.**

```bash
grep -n -B1 -A11 '^\[ubuntu-touch\]$' device/xiaomi/perseus/kaos/scripts/distros.conf
```

Expected: exactly the block from Step 2, and `grep -c '^\[sailfish\]$'` on the same file still returns `1` with its own section unmodified.

- [ ] **Step 4: Commit.**

```bash
git add device/xiaomi/perseus/kaos/scripts/distros.conf
git commit -m "hybridos: activate type=halium for ubuntu-touch"
```

(If this project isn't using a git repo at this path, skip the commit and note the change for the user instead — check with `git -C device/xiaomi/perseus/kaos/scripts rev-parse --show-toplevel` first.)

---

### Task 3: Fix `kaos-chroot-install`'s extraction-target discovery (F5)

**Files:**
- Modify: `device/xiaomi/perseus/kaos/scripts/kaos-chroot-install`

**Interfaces:**
- Consumes: nothing from other tasks.
- Produces: `do_restore()` now successfully finds and installs archives that extract to a top-level `system/` directory (the real Ubuntu Touch OTA rootfs layout — design spec F5, confirmed against the actual downloaded tarball: `system/etc/os-release` contains `NAME="Ubuntu" ... VARIANT=Touch`).

**Current code** (`device/xiaomi/perseus/kaos/scripts/kaos-chroot-install`, inside `do_restore()`):

```sh
        for candidate in "$EXTRACT_DIR"/${DISTRO_BASE}-arm64 "$EXTRACT_DIR"/${DISTRO_BASE}-armhf "$EXTRACT_DIR"/${DISTRO_BASE}-aarch64 \
                         "$EXTRACT_DIR"/*-arm64 "$EXTRACT_DIR"/*-armhf "$EXTRACT_DIR"/*-aarch64 \
                         "$EXTRACT_DIR"/chroot "$EXTRACT_DIR"/rootfs; do
            if [ -d "$candidate" ] && { [ -f "$candidate/etc/os-release" ] || [ -f "$candidate/etc/debian_version" ]; }; then
                FOUND_DIR="$candidate"
                break
            fi
        done
```

- [ ] **Step 1: Write a local, hardware-free reproduction of the bug.**

Create a temp fixture matching the real archive's layout, and prove the *current* (unfixed) candidate loop misses it. Run this in any shell with `bash` and `tar` (no device or `busybox_nh` needed — this exercises the loop logic itself, not the full script, since the full script depends on Android-only paths):

```bash
mkdir -p /tmp/nh-f5-test/extract/system/etc /tmp/nh-f5-test/extract/system/bin
echo 'NAME="Ubuntu"' > /tmp/nh-f5-test/extract/system/etc/os-release
echo 'VARIANT=Touch' >> /tmp/nh-f5-test/extract/system/etc/os-release
touch /tmp/nh-f5-test/extract/system/bin/sh

EXTRACT_DIR=/tmp/nh-f5-test/extract
DISTRO_BASE=ubuntu-touch
FOUND_DIR=""
for candidate in "$EXTRACT_DIR"/${DISTRO_BASE}-arm64 "$EXTRACT_DIR"/${DISTRO_BASE}-armhf "$EXTRACT_DIR"/${DISTRO_BASE}-aarch64 \
                 "$EXTRACT_DIR"/*-arm64 "$EXTRACT_DIR"/*-armhf "$EXTRACT_DIR"/*-aarch64 \
                 "$EXTRACT_DIR"/chroot "$EXTRACT_DIR"/rootfs; do
    if [ -d "$candidate" ] && { [ -f "$candidate/etc/os-release" ] || [ -f "$candidate/etc/debian_version" ]; }; then
        FOUND_DIR="$candidate"
        break
    fi
done
echo "FOUND_DIR='$FOUND_DIR'"
```

- [ ] **Step 2: Run it and confirm it reproduces the bug.**

Run: the script above.
Expected: `FOUND_DIR=''` — empty, confirming the current candidate list misses the `system/` directory, matching what F5 in the design spec predicted.

- [ ] **Step 3: Apply the fix to the real script.**

```sh
        for candidate in "$EXTRACT_DIR"/${DISTRO_BASE}-arm64 "$EXTRACT_DIR"/${DISTRO_BASE}-armhf "$EXTRACT_DIR"/${DISTRO_BASE}-aarch64 \
                         "$EXTRACT_DIR"/*-arm64 "$EXTRACT_DIR"/*-armhf "$EXTRACT_DIR"/*-aarch64 \
                         "$EXTRACT_DIR"/chroot "$EXTRACT_DIR"/rootfs "$EXTRACT_DIR"/system; do
            if [ -d "$candidate" ] && { [ -f "$candidate/etc/os-release" ] || [ -f "$candidate/etc/debian_version" ]; }; then
                FOUND_DIR="$candidate"
                break
            fi
        done
```

(Only change: `"$EXTRACT_DIR"/rootfs` gained a trailing `"$EXTRACT_DIR"/system` in the same continuation line.)

- [ ] **Step 4: Re-run the local reproduction with the fixed candidate list and confirm it passes.**

```bash
EXTRACT_DIR=/tmp/nh-f5-test/extract
DISTRO_BASE=ubuntu-touch
FOUND_DIR=""
for candidate in "$EXTRACT_DIR"/${DISTRO_BASE}-arm64 "$EXTRACT_DIR"/${DISTRO_BASE}-armhf "$EXTRACT_DIR"/${DISTRO_BASE}-aarch64 \
                 "$EXTRACT_DIR"/*-arm64 "$EXTRACT_DIR"/*-armhf "$EXTRACT_DIR"/*-aarch64 \
                 "$EXTRACT_DIR"/chroot "$EXTRACT_DIR"/rootfs "$EXTRACT_DIR"/system; do
    if [ -d "$candidate" ] && { [ -f "$candidate/etc/os-release" ] || [ -f "$candidate/etc/debian_version" ]; }; then
        FOUND_DIR="$candidate"
        break
    fi
done
echo "FOUND_DIR='$FOUND_DIR'"
rm -rf /tmp/nh-f5-test
```

Expected: `FOUND_DIR='/tmp/nh-f5-test/extract/system'`.

- [ ] **Step 5: Confirm the fix doesn't change behavior for existing distros.**

Every other installed distro (Kali, Debian, Arch, etc.) extracts to a named subdirectory (`kali-arm64`, etc.) or flat — none of them have a bare top-level `system/` directory containing `etc/os-release`, so adding this one candidate is additive and can't shadow an existing match earlier in the loop (the loop takes the *first* match, and `system` is appended last).

- [ ] **Step 6: Commit.**

```bash
git add device/xiaomi/perseus/kaos/scripts/kaos-chroot-install
git commit -m "kaos-chroot-install: recognize system/-wrapped archives (Ubuntu Touch OTA layout)"
```

---

### Task 4: Fix `distros.json`'s Ubuntu Touch variant static fields (F4 part 1)

**Files:**
- Modify: `kaos/apps/phosh-app/res/raw/distros.json`

**Interfaces:**
- Consumes: nothing.
- Produces: a `url` value (`"urlresolver:ubports-system-image"`) that Task 6's `SetupManager.deploy()` change recognizes and intercepts; a corrected `format`/`size_mb` that matches the real archive.

**Current content** (the `ubuntu-touch` object inside the `ubuntu` entry's `variants` array):

```json
      {
        "name": "Ubuntu Touch (Halium)",
        "id": "ubuntu-touch",
        "url": "https://cdimage.ubuntu.com/ubuntu-touch/focal/daily/current/focal-preinstalled-touch-arm64.tar.gz",
        "format": "tar.gz",
        "size_mb": 650,
        "sha256": "VERIFIED_BY_BUILD"
      }
```

- [ ] **Step 1: Replace the dead URL, wrong format, and wrong size.**

```json
      {
        "name": "Ubuntu Touch (Halium)",
        "id": "ubuntu-touch",
        "url": "urlresolver:ubports-system-image",
        "format": "tar.xz",
        "size_mb": 490,
        "sha256": "VERIFIED_BY_BUILD"
      }
```

The `urlresolver:` prefix is a sentinel `SetupManager.deploy()` will check for (Task 6) — it's not a real URL, so `format`/`size_mb` are updated here to match reality regardless of what the resolver later returns (`size_mb` is the live pull's actual size, ~487MB, rounded; `format` matches the real pool filename's `.tar.xz` extension — design spec F4).

- [ ] **Step 2: Validate the JSON is still well-formed.**

```bash
python3 -c "import json; json.load(open('kaos/apps/phosh-app/res/raw/distros.json'))" && echo "valid JSON"
```

Expected: `valid JSON`.

- [ ] **Step 3: Confirm the sibling "Ubuntu Desktop (ARM64)" variant is untouched.**

```bash
python3 -c "
import json
d = json.load(open('kaos/apps/phosh-app/res/raw/distros.json'))
ubuntu = next(e for e in d if e['id'] == 'ubuntu')
desktop = next(v for v in ubuntu['variants'] if v['id'] == 'ubuntu-desktop')
assert desktop['url'] == 'https://cdimage.ubuntu.com/ubuntu-base/noble/daily/current/noble-base-arm64.tar.gz'
print('ubuntu-desktop unchanged: OK')
"
```

Expected: `ubuntu-desktop unchanged: OK` (that URL is still live per this design's own research — no reason to touch it).

- [ ] **Step 4: Commit.**

```bash
git add kaos/apps/phosh-app/res/raw/distros.json
git commit -m "phosh-app: fix dead Ubuntu Touch URL and wrong archive format in distros.json"
```

---

### Task 5: Add `UbportsRootfsResolver` with unit tests (F4 part 2)

**Files:**
- Create: `kaos/apps/phosh-app/src/com/kaos/phosh/UbportsRootfsResolver.java`
- Create: `kaos/apps/phosh-app/test/com/kaos/phosh/UbportsRootfsResolverTest.java`
- Modify: `kaos/apps/phosh-app/build.gradle`

**Interfaces:**
- Consumes: nothing.
- Produces: `UbportsRootfsResolver.parseLatestRootfsPath(String indexJson)` — a pure function `String -> String`, returning the `/pool/rootfs-<hash>.tar.xz` path from the last `type:full` entry in a `system-image.ubports.com` channel `index.json`. Also `UbportsRootfsResolver.resolveLatestRootfsUrl()` — the network-calling wrapper `SetupManager` (Task 6) will call, using a fixed reference-device channel URL (`enchilada`, per design spec Prior Art — its `rootfs` pool file is confirmed byte-identical to every other `android9plus`/arm64 device's latest build, so the specific device chosen doesn't matter for content, only for having *a* working channel URL).

This is the one piece of this plan genuinely worth real unit tests: the JSON-parsing logic (`parseLatestRootfsPath`) has no Android/network dependency, so it's testable as a pure function — unlike the rest of `phosh-app`, which has zero existing test infrastructure because it's tightly coupled to `Context`/bridge commands/`HttpURLConnection`.

- [ ] **Step 1: Add JUnit 4 to `build.gradle`.**

Current `dependencies` block:

```groovy
dependencies {
    implementation 'androidx.annotation:annotation:1.7.1'
    implementation 'com.google.android.material:material:1.11.0'
    implementation 'androidx.constraintlayout:constraintlayout:2.1.4'
    implementation 'androidx.coordinatorlayout:coordinatorlayout:1.2.0'
    implementation "org.jetbrains.kotlin:kotlin-stdlib:$kotlin_version"
}
```

New:

```groovy
dependencies {
    implementation 'androidx.annotation:annotation:1.7.1'
    implementation 'com.google.android.material:material:1.11.0'
    implementation 'androidx.constraintlayout:constraintlayout:2.1.4'
    implementation 'androidx.coordinatorlayout:coordinatorlayout:1.2.0'
    implementation "org.jetbrains.kotlin:kotlin-stdlib:$kotlin_version"
    testImplementation 'junit:junit:4.13.2'
}
```

And add a `test` source set alongside the existing custom `main` one (this project doesn't use Gradle's default `src/main/java` layout, so `test` needs the same treatment):

Current `sourceSets` block:

```groovy
    sourceSets {
        main {
            manifest.srcFile 'AndroidManifest.xml'
            java.srcDirs = ['src']
            res.srcDirs = ['res']
        }
    }
```

New:

```groovy
    sourceSets {
        main {
            manifest.srcFile 'AndroidManifest.xml'
            java.srcDirs = ['src']
            res.srcDirs = ['res']
        }
        test {
            java.srcDirs = ['test']
        }
    }
```

- [ ] **Step 2: Write the failing test.**

Create `kaos/apps/phosh-app/test/com/kaos/phosh/UbportsRootfsResolverTest.java`:

```java
package com.kaos.phosh;

import org.junit.Test;
import static org.junit.Assert.assertEquals;

public class UbportsRootfsResolverTest {

    // Trimmed real shape of system-image.ubports.com's index.json (fields
    // this parser doesn't use are omitted; the two "full" entries mirror
    // the real versions 11 and 12 observed for the "enchilada" channel).
    private static final String SAMPLE_INDEX_JSON = "{"
        + "\"images\": ["
        + "  {\"type\": \"delta\", \"version\": 11, \"files\": ["
        + "    {\"order\": 0, \"path\": \"/pool/rootfs-DELTA-SHOULD-BE-IGNORED.tar.xz\"}"
        + "  ]},"
        + "  {\"type\": \"full\", \"version\": 11, \"files\": ["
        + "    {\"order\": 0, \"path\": \"/pool/rootfs-4c6dcb2ac9b71e3e6790f3a586a66736e127b0c817d7a45feb5049e4f255484a.tar.xz\"},"
        + "    {\"order\": 1, \"path\": \"/pool/device-OLDER-VERSION.tar.xz\"}"
        + "  ]},"
        + "  {\"type\": \"full\", \"version\": 12, \"files\": ["
        + "    {\"order\": 0, \"path\": \"/pool/rootfs-5df07ff97f843f279147b2347c8ac151df3cf2a4554df4b6779d588e01a2a87b.tar.xz\"},"
        + "    {\"order\": 1, \"path\": \"/pool/device-9b1144dd1f75628f32d20bb302ce3dc5c0e0126e07a78f21d8660b5c4c574969.tar.xz\"},"
        + "    {\"order\": 2, \"path\": \"/pool/boot-b0bac629b4463accb2c4fda1b1de7413e91662a1b9cdb3c718d1b4c9b109308b.tar.xz\"}"
        + "  ]}"
        + "]}";

    @Test
    public void picksOrderZeroPathFromLastFullEntry_notDelta_notOlderFull() throws Exception {
        String path = UbportsRootfsResolver.parseLatestRootfsPath(SAMPLE_INDEX_JSON);
        assertEquals(
            "/pool/rootfs-5df07ff97f843f279147b2347c8ac151df3cf2a4554df4b6779d588e01a2a87b.tar.xz",
            path
        );
    }

    @Test(expected = IllegalStateException.class)
    public void throwsWhenNoFullImagePresent() throws Exception {
        String noFullImages = "{\"images\": [{\"type\": \"delta\", \"version\": 1, \"files\": []}]}";
        UbportsRootfsResolver.parseLatestRootfsPath(noFullImages);
    }
}
```

- [ ] **Step 3: Run the test to verify it fails (class doesn't exist yet).**

Run: `cd kaos/apps/phosh-app && ./gradlew testDebugUnitTest --tests "com.kaos.phosh.UbportsRootfsResolverTest"`
Expected: FAIL — compilation error, `UbportsRootfsResolver` cannot be resolved.

- [ ] **Step 4: Write the implementation.**

Create `kaos/apps/phosh-app/src/com/kaos/phosh/UbportsRootfsResolver.java`:

```java
package com.kaos.phosh;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;

/**
 * Resolves the current Ubuntu Touch rootfs download URL against UBports'
 * system-image OTA server. cdimage.ubuntu.com's old "daily/current/" alias
 * is dead — system-image.ubports.com has no equivalent stable alias, so the
 * real URL has to be looked up from a channel's index.json each time
 * (design spec: docs/superpowers/specs/2026-07-28-halium-boot-mode-design.md,
 * Component F4).
 *
 * Only the generic "rootfs" OTA part (order 0) is needed — this design
 * reuses perseus's own already-installed system.img instead of the
 * device-specific "device"/"boot" parts a real Halium port would also need.
 */
public class UbportsRootfsResolver {

    // Any android9plus/arm64 device channel works — the "rootfs" pool file
    // is confirmed byte-identical across devices building the same day
    // (design spec Prior Art: "enchilada" and "dumpling" both resolved to
    // the same content hash at version 12). "enchilada" (OnePlus 6) is used
    // here only because it's the reference device this design's research
    // was verified against.
    private static final String REFERENCE_CHANNEL_INDEX_URL =
        "https://system-image.ubports.com/20.04/arm64/android9plus/stable/enchilada/index.json";

    private static final String POOL_BASE_URL = "https://system-image.ubports.com";

    /**
     * Fetches the reference channel's index.json and returns the full
     * download URL for the latest rootfs tarball. Performs network I/O —
     * call off the main thread (SetupManager.deploy() already runs on a
     * background thread).
     */
    public static String resolveLatestRootfsUrl() throws Exception {
        String indexJson = fetchIndexJson(REFERENCE_CHANNEL_INDEX_URL);
        String path = parseLatestRootfsPath(indexJson);
        return POOL_BASE_URL + path;
    }

    private static String fetchIndexJson(String indexUrl) throws Exception {
        HttpURLConnection connection = (HttpURLConnection) new URL(indexUrl).openConnection();
        connection.setConnectTimeout(30000);
        connection.setReadTimeout(30000);
        connection.connect();
        StringBuilder sb = new StringBuilder();
        try (InputStream in = connection.getInputStream();
             BufferedReader reader = new BufferedReader(new InputStreamReader(in, StandardCharsets.UTF_8))) {
            String line;
            while ((line = reader.readLine()) != null) sb.append(line);
        }
        return sb.toString();
    }

    /**
     * Pure parsing logic, no network I/O — unit-testable on its own.
     * Finds the LAST entry with type=="full" (images are listed oldest
     * first) and returns its order==0 file's "path" (the generic,
     * architecture-wide rootfs — not the "device" or "boot" parts).
     */
    static String parseLatestRootfsPath(String indexJson) throws Exception {
        JSONObject index = new JSONObject(indexJson);
        JSONArray images = index.getJSONArray("images");

        JSONObject lastFullImage = null;
        for (int i = 0; i < images.length(); i++) {
            JSONObject image = images.getJSONObject(i);
            if ("full".equals(image.optString("type"))) {
                lastFullImage = image;
            }
        }
        if (lastFullImage == null) {
            throw new IllegalStateException("No type=full image found in index.json");
        }

        JSONArray files = lastFullImage.getJSONArray("files");
        for (int i = 0; i < files.length(); i++) {
            JSONObject file = files.getJSONObject(i);
            if (file.optInt("order", -1) == 0) {
                return file.getString("path");
            }
        }
        throw new IllegalStateException("No order=0 file found in latest full image");
    }
}
```

- [ ] **Step 5: Run the test to verify it passes.**

Run: `cd kaos/apps/phosh-app && ./gradlew testDebugUnitTest --tests "com.kaos.phosh.UbportsRootfsResolverTest"`
Expected: PASS, both tests green.

- [ ] **Step 6: Commit.**

```bash
git add kaos/apps/phosh-app/build.gradle \
        kaos/apps/phosh-app/src/com/kaos/phosh/UbportsRootfsResolver.java \
        kaos/apps/phosh-app/test/com/kaos/phosh/UbportsRootfsResolverTest.java
git commit -m "phosh-app: add UbportsRootfsResolver with unit tests for dynamic rootfs URL lookup"
```

---

### Task 6: Wire `SetupManager` to use `UbportsRootfsResolver`

**Files:**
- Modify: `kaos/apps/phosh-app/src/com/kaos/phosh/SetupManager.java`

**Interfaces:**
- Consumes: `UbportsRootfsResolver.resolveLatestRootfsUrl()` (Task 5).
- Produces: `SetupManager.deploy()` now transparently resolves the `"urlresolver:ubports-system-image"` sentinel (Task 4) to a real URL before downloading. No change to `deploy()`'s public signature — callers (`DeploymentService.startDeployment`, unchanged) don't need to know resolution happened.

No JUnit test here: `deploy()` is tightly coupled to `Context`, threads, and real HTTP I/O with no existing seam to mock, matching this app's existing (zero) test coverage for this class. Verified manually in Task 10 instead.

- [ ] **Step 1: Locate the top of `deploy()`'s background thread.**

Current code (`SetupManager.java`):

```java
    public void deploy(String downloadUrl, String format, String expectedHash, ProgressCallback callback) {
        new Thread(() -> {
            try {
                String tempDir = getAppInternalTempDir();
                String archiveDest = tempDir + "/" + currentDistro + "-rootfs." + format;
                String extractPath = tempDir + "/extracted_" + currentDistro;

                runCommand("rm -rf " + archiveDest);
                runCommand("rm -rf " + extractPath);

                // 1. Download
                handler.post(() -> {
                    callback.onProgress("Connecting to server...", 0);
                    callback.onExtendedProgress("0.0 MB/s", "ETA: --:--", "Starting stream...");
                });

                URL url = new URL(downloadUrl);
```

- [ ] **Step 2: Insert URL resolution right before the `URL url = new URL(downloadUrl);` line.**

```java
    public void deploy(String downloadUrl, String format, String expectedHash, ProgressCallback callback) {
        new Thread(() -> {
            try {
                String tempDir = getAppInternalTempDir();
                String archiveDest = tempDir + "/" + currentDistro + "-rootfs." + format;
                String extractPath = tempDir + "/extracted_" + currentDistro;

                runCommand("rm -rf " + archiveDest);
                runCommand("rm -rf " + extractPath);

                // 1. Download
                handler.post(() -> {
                    callback.onProgress("Connecting to server...", 0);
                    callback.onExtendedProgress("0.0 MB/s", "ETA: --:--", "Starting stream...");
                });

                String resolvedUrl = downloadUrl;
                if ("urlresolver:ubports-system-image".equals(downloadUrl)) {
                    handler.post(() -> callback.onProgress("Resolving current Ubuntu Touch rootfs URL...", 0));
                    resolvedUrl = UbportsRootfsResolver.resolveLatestRootfsUrl();
                }

                URL url = new URL(resolvedUrl);
```

(`resolveLatestRootfsUrl()` throws `Exception` — this is already inside `deploy()`'s existing `try` block, whose `catch` already reports failure via `callback` per the existing pattern, so no new error handling is needed.)

- [ ] **Step 3: Confirm this doesn't affect any other distro's deploy call.**

```bash
grep -n '"url"' kaos/apps/phosh-app/res/raw/distros.json | grep -v 'urlresolver'
```

Expected: every other entry's `url` is a real `https://` literal, none equal `"urlresolver:ubports-system-image"` — the sentinel check in Step 2 only ever matches the one entry Task 4 changed.

- [ ] **Step 4: Commit.**

```bash
git add kaos/apps/phosh-app/src/com/kaos/phosh/SetupManager.java
git commit -m "phosh-app: resolve Ubuntu Touch rootfs URL dynamically in deploy()"
```

---

### Task 7: Add `isHalium()` helper to `DistroConfig` (F1)

**Files:**
- Modify: `kaos/apps/phosh-app/src/com/kaos/phosh/DistroManager.java`

**Interfaces:**
- Consumes: `DistroConfig.type`, already parsed from `distros.conf`'s `type=` key (`DistroManager.java:230`) — Task 2 sets this to `"halium"` for `ubuntu-touch`.
- Produces: `DistroConfig.isHalium()` — `boolean`, used by Task 8 (`StatusManager`) and Task 9 (button branch).

This is deliberately small: the discriminator data already exists (Task 2's `type=halium` is parsed automatically), so this task only adds a readable accessor rather than a new field or parser case.

- [ ] **Step 1: Add the helper method to `DistroConfig`.**

Current (`DistroManager.java`, inside `public static class DistroConfig`):

```java
        public boolean isOfficialMode() {
            return "official".equals(mode);
        }
```

New (added directly below it):

```java
        public boolean isOfficialMode() {
            return "official".equals(mode);
        }

        /** True for distros booted via trampoline's type=halium switch_root
         *  path (Ubuntu Touch today) rather than run as a live Android-hosted
         *  namespace. See docs/superpowers/specs/2026-07-28-halium-boot-mode-design.md. */
        public boolean isHalium() {
            return "halium".equals(type);
        }
```

- [ ] **Step 2: Confirm it compiles and reflects Task 2's data correctly.**

There's no test harness for `DistroManager`'s file-backed parsing (it reads `/data/.stowaway/distros.conf` via `syncFromSystem()`, which needs a real device), so this is verified as part of Task 10's on-device check rather than in isolation here. Confirm only that the method compiles:

```bash
cd kaos/apps/phosh-app && ./gradlew compileDebugJavaWithJavac
```

Expected: BUILD SUCCESSFUL.

- [ ] **Step 3: Commit.**

```bash
git add kaos/apps/phosh-app/src/com/kaos/phosh/DistroManager.java
git commit -m "phosh-app: add DistroConfig.isHalium() helper"
```

---

### Task 8: Skip live-namespace status polling for Halium-tagged distros (F3)

**Files:**
- Modify: `kaos/apps/phosh-app/src/com/kaos/phosh/StatusManager.java`

**Interfaces:**
- Consumes: `DistroManager.DistroConfig.isHalium()` (Task 7).
- Produces: `StatusManager.Status` gains a new field `isHaliumTarget` (`boolean`) that Task 9's button-branch logic and any future UI can read, instead of relying on `namespaceRunning` (which is meaningless for a distro that's never run as a live namespace).

**Current code** (`StatusManager.java`, `Status` class and the relevant part of `refresh()`):

```java
    public static class Status {
        public boolean chrootInstalled;
        public boolean chrootMounted;
        public boolean namespaceRunning;
        public String bootMode;
        public String chrootVersion;
        public String diskSpace;
        public String distroName;
        public boolean hybridOSMode;
        public String uptime;
    }
```

```java
            String verifiedRunning = null;
            if (isRootfsMounted && activeTarget != null) {
                setCurrentDistro(verifiedRunning);
                s.namespaceRunning = true;
            } else {
                s.namespaceRunning = false;
            }
```

- [ ] **Step 1: Add the new field to `Status`.**

```java
    public static class Status {
        public boolean chrootInstalled;
        public boolean chrootMounted;
        public boolean namespaceRunning;
        public boolean isHaliumTarget;
        public String bootMode;
        public String chrootVersion;
        public String diskSpace;
        public String distroName;
        public boolean hybridOSMode;
        public String uptime;
    }
```

- [ ] **Step 2: Skip the namespace-liveness bridge round-trips for Halium-tagged distros.**

`refresh()` currently always calls `getActiveSymlinkTargetSync()` and `isRootfsMounted()` — both bridge round-trips (`nc 127.0.0.1 30000`) checking for a live chroot/namespace, which a Halium-tagged distro never has (it boots as the actual root, not a namespace under a running Android — design spec F3). `refresh()` is called with the currently-viewed `DistroConfig` available via `currentDistro` (already set by `setCurrentDistro`, used a few lines above where `verifiedRunning` is set). Guard the liveness checks:

```java
            String verifiedRunning = null;
            boolean isHaliumTarget = currentDistro != null && currentDistro.isHalium();
            if (!isHaliumTarget && isRootfsMounted && activeTarget != null) {
                setCurrentDistro(verifiedRunning);
                s.namespaceRunning = true;
            } else {
                s.namespaceRunning = false;
            }
            s.isHaliumTarget = isHaliumTarget;
```

(This is a minimal, additive guard — it does not change behavior for any non-Halium distro, since `isHaliumTarget` is `false` for all of them and the existing `if` branch's condition is unchanged other than the added `!isHaliumTarget &&` prefix.)

- [ ] **Step 3: Confirm it compiles.**

```bash
cd kaos/apps/phosh-app && ./gradlew compileDebugJavaWithJavac
```

Expected: BUILD SUCCESSFUL.

- [ ] **Step 4: Commit.**

```bash
git add kaos/apps/phosh-app/src/com/kaos/phosh/StatusManager.java
git commit -m "phosh-app: skip live-namespace status checks for Halium-tagged distros"
```

---

### Task 9: Branch the "start" button for Halium distros (F2)

**Files:**
- Modify: `kaos/apps/phosh-app/src/com/kaos/phosh/RomDetailsActivity.java`
- Modify: `kaos/apps/phosh-app/src/com/kaos/phosh/MainActivity.java`

**Interfaces:**
- Consumes: `DistroManager.DistroConfig.isHalium()` (Task 7), `DialogHelper.showConfirmDialog(...)` (existing, `DialogHelper.java`).
- Produces: for Halium-tagged distros, the "start" action now writes no live-namespace bridge command at all and instead issues `reboot hybridos,<name>` over the same bridge every other privileged command already uses — after a confirmation dialog, since this reboots the device rather than starting a background service.

**Current code** (`RomDetailsActivity.java`, inside the `!finalInstalled`/`else` "not running" branch that sets up the `mainBtn` click listener):

```java
                    } else {
                        mainBtn.setText("START");
                        mainBtn.setOnClickListener(v -> {
                            new Thread(() -> {
                                String runningName = statusManager.getRunningDistroSync();
                                handler.post(() -> {
                                    if (runningName != null && !runningName.equalsIgnoreCase(config.name)) {
                                        DialogHelper.showConfirmDialog(this, "Switch Distribution?", "The system '" + runningName + "' is currently active. Starting '" + config.name + "' will automatically stop the current one. Continue?", "STOP & SWITCH", R.drawable.ic_stop, R.color.red, () -> startDistro(config));
                                    } else startDistro(config);
                                });
                            }).start();
                        });
```

And `startDistro()`:

```java
    private void startDistro(DistroManager.DistroConfig distro) {
        Toast.makeText(this, "Starting " + distro.name + "...", Toast.LENGTH_SHORT).show();
        new Thread(() -> {
            distroManager.setActiveDistro(distro.name);
            runCommand("echo 'kaos-service --distro " + distro.name + " start' | nc 127.0.0.1 30000");
            runCommand("setprop ctl.start kaos-initializer");
            try { Thread.sleep(2000); } catch (Exception ignored) {}
            handler.post(this::setupDetails);
        }).start();
    }
```

- [ ] **Step 1: Add a `bootIntoHalium()` method next to `startDistro()` in `RomDetailsActivity.java`.**

```java
    private void bootIntoHalium(DistroManager.DistroConfig distro) {
        DialogHelper.showConfirmDialog(
            this,
            "Boot into " + distro.getFriendlyName() + "?",
            "The device will restart directly into " + distro.getFriendlyName() + ". Android will not be running until you reboot back.",
            "REBOOT NOW",
            R.drawable.ic_play_arrow,
            R.color.red,
            () -> {
                Toast.makeText(this, "Rebooting into " + distro.getFriendlyName() + "...", Toast.LENGTH_SHORT).show();
                new Thread(() -> runCommand("echo 'reboot hybridos," + distro.name + "' | nc 127.0.0.1 30000")).start();
            }
        );
    }
```

(`reboot hybridos,<name>` matches the exact, already-working test command documented in `system/extras/multirom/AGENTS.md` — `adb shell "reboot hybridos,kali"  # direct boot to kali (no UI)`. Routed through the bridge (`nc 127.0.0.1 30000`) for the same reason every other privileged command in this file already is: the app itself isn't root.)

- [ ] **Step 2: Branch the button click listener.**

```java
                    } else {
                        mainBtn.setText(config.isHalium() ? "BOOT" : "START");
                        mainBtn.setOnClickListener(v -> {
                            if (config.isHalium()) {
                                bootIntoHalium(config);
                                return;
                            }
                            new Thread(() -> {
                                String runningName = statusManager.getRunningDistroSync();
                                handler.post(() -> {
                                    if (runningName != null && !runningName.equalsIgnoreCase(config.name)) {
                                        DialogHelper.showConfirmDialog(this, "Switch Distribution?", "The system '" + runningName + "' is currently active. Starting '" + config.name + "' will automatically stop the current one. Continue?", "STOP & SWITCH", R.drawable.ic_stop, R.color.red, () -> startDistro(config));
                                    } else startDistro(config);
                                });
                            }).start();
                        });
```

(Only two changes from the current code: `mainBtn.setText("START")` becomes a ternary on `config.isHalium()`, and the click listener's first two lines add the Halium branch before falling through to the existing logic unchanged.)

- [ ] **Step 3: Apply the same branch in `MainActivity.java`.**

`MainActivity.java` has its own, structurally identical "start" flow (`btnConnect.setOnClickListener(v -> launchDisplay())` for the running case, and a `kaos-service --distro X start` call at line 409 for the not-running case, per this codebase's existing duplication pattern between the dashboard quick-actions and the details page). Locate that click listener and apply the same two changes as Step 2: check `config.isHalium()` first and call a `MainActivity`-local `bootIntoHalium(config)` (same body as Step 1's, since `DialogHelper`/`runCommand` are available identically in both activities) before falling through to the existing `kaos-service ... start` logic.

- [ ] **Step 4: Confirm it compiles.**

```bash
cd kaos/apps/phosh-app && ./gradlew compileDebugJavaWithJavac
```

Expected: BUILD SUCCESSFUL.

- [ ] **Step 5: Commit.**

```bash
git add kaos/apps/phosh-app/src/com/kaos/phosh/RomDetailsActivity.java \
        kaos/apps/phosh-app/src/com/kaos/phosh/MainActivity.java
git commit -m "phosh-app: branch start button to reboot-into-halium for Ubuntu Touch"
```

---

### Task 10: Mark `UBUNTU_TOUCH_DUAL_BOOT.md` as superseded (Component G)

**Files:**
- Modify: `device/xiaomi/perseus/kaos/UBUNTU_TOUCH_DUAL_BOOT.md`

**Interfaces:** none — documentation only.

- [ ] **Step 1: Add a superseded banner to the top of the file, immediately after the title line.**

Current top of file:

```markdown
# Ubuntu Touch Dual Boot with Kexec

**Date**: 2024-01-05  
**Device**: Perseus (Xiaomi Mi MIX 3)  
**Base ROM**: LineageOS 21 (Android 14) + Kali NetHunter  
**Dual Boot**: Android + Ubuntu Touch via kexec
```

New:

```markdown
# Ubuntu Touch Dual Boot with Kexec

> **SUPERSEDED (2026-07-28):** This kexec + dedicated `halium.cpio.gz` ramdisk
> approach has been replaced by the `type=halium` switch_root mechanism in
> `system/extras/multirom/{multirom.c,trampoline/trampoline.c}`, which reuses
> perseus's own already-installed system.img instead of a separate boot
> image. See `docs/superpowers/specs/2026-07-28-halium-boot-mode-design.md`
> for the current design. This document is kept as a historical record of
> the kexec approach and why it was abandoned — do not follow it for new work.

**Date**: 2024-01-05  
**Device**: Perseus (Xiaomi Mi MIX 3)  
**Base ROM**: LineageOS 21 (Android 14) + Kali NetHunter  
**Dual Boot**: Android + Ubuntu Touch via kexec
```

- [ ] **Step 2: Commit.**

```bash
git add device/xiaomi/perseus/kaos/UBUNTU_TOUCH_DUAL_BOOT.md
git commit -m "docs: mark kexec-based Ubuntu Touch dual boot as superseded"
```

---

### Task 11: On-device Milestone 0 verification + final SailfishOS regression gate

**Files:** none (manual verification task, hands off to the user for every step that touches the physical device)

**Interfaces:**
- Consumes: Task 1's recorded baseline.
- Produces: pass/fail confirmation for both this plan's own Milestone 0 (design spec Testing) and the mandatory SailfishOS regression check (design spec Testing, Milestone -1).

This task does not run any commands itself — every step is a request for the user to build, flash, and report back, per this project's own convention that only the user builds/flashes/reboots the device.

- [ ] **Step 1: Ask the user to build and flash a ROM including every change from Tasks 2–10.**

The `phosh-app` changes (Tasks 4–9) need `mka bacon` (or the app's own `./gradlew assembleRelease` if deploying the APK standalone, per its README) to actually reach the device; Tasks 2 and 3 (`distros.conf`, `kaos-chroot-install`) are plain files copied by the existing NetHunter build rules — no new build wiring needed for either.

- [ ] **Step 2: Ask the user to install a real Ubuntu Touch rootfs via the app.**

From the app: navigate to the Ubuntu Touch entry, select the "Ubuntu Touch (Halium)" variant, and trigger install. This exercises Tasks 4–6 (URL resolution) and Task 3 (extraction fix) together for the first time against the real device and the real `system-image.ubports.com` server.

Ask the user to confirm:
- The download completes (proves Task 4/6's resolved URL is reachable and Task 6's `format`/decompressor choice is correct).
- `adb shell "ls -la /data/.stowaway/ubuntu-touch/etc/os-release"` exists and (`adb shell "cat /data/.stowaway/ubuntu-touch/etc/os-release"`) shows `NAME="Ubuntu"` — proves Task 3's fix actually worked against the real archive, not just the local reproduction from Task 3 Step 1.

- [ ] **Step 3: Ask the user to trigger the boot from the app UI (Task 9's button) and confirm the reboot happens.**

Confirm the confirmation dialog appears with the expected text, and that confirming it causes the device to reboot (proving the `reboot hybridos,ubuntu-touch` bridge command from Task 9 actually fires).

- [ ] **Step 4: Ask the user to pull `switch_root_debug.log` and confirm the halium branch was taken.**

```bash
adb root
adb pull /data/.stowaway/switch_root_debug.log
```

Ask the user to check the log for `rootfs_path=/data/.stowaway/ubuntu-touch` and confirm (by comparing against what Task 2 changed) that the boot took the `type=halium` branch — i.e., the log or `adb logcat`/serial output around this boot should show `HybridOS: Halium distro — skipping partition bind-mounts (handled by lxc-android-config)` (the exact log line already in `trampoline.c`, confirmed during design) rather than the `/system_root`/`/vendor` bind-mount lines Sailfish's boot produces.

This is Milestone 0 from the design spec: confirms Components A and B activate correctly end-to-end. It's expected that the boot does *not* yet reach a fully working Ubuntu Touch UI — the Android-as-LXC-container side (Components C/D/E) isn't implemented by this plan. Getting `systemd` running as PID 1 with the halium branch confirmed in the log is this plan's actual deliverable.

Reaching that log line also closes two of the three open unknowns the design spec flagged (Risks): `kInitCandidates` finding `systemd` happens *before* the halium branch runs in `trampoline_boot_hybridos()`, so seeing this log line proves that lookup already succeeded against the real, F5-fixed installed path — not just in isolation. The third — whether `/proc`/`/sys`/`/dev` are left in a state `systemd` can use, given the halium branch skips the block that stages other mounts — is checked separately in Step 4b below, since a boot that *reaches* the halium branch could still fail immediately afterward.

- [ ] **Step 4b: Ask the user to confirm `systemd` doesn't immediately crash-loop after the halium branch runs.**

```bash
adb shell "cat /proc/1/comm"
```

Run this within the first minute after the device stops showing boot animation. Expected: `systemd` (not a reboot back to Android, not a kernel panic, not a repeating series of new PIDs indicating a crash-restart loop). If it fails here, the most likely cause is `/proc`/`/sys`/`/dev` not being present/usable in the new root for `systemd` to mount its own copies over — check `switch_root_debug.log`'s `/proc/mounts` snapshot (already dumped pre-switch_root, per the debug log's existing format) for whether `/proc`, `/sys`, `/dev` were mounted in the *old* root before the switch, since `trampoline_boot_hybridos()`'s halium branch doesn't stage them into the new root itself — it relies on whatever the pre-switch_root environment already had mounted being carried over by `hybridos_switch_root()`'s generic mount-enumeration-and-move logic (the same mechanism Sailfish's boot already depends on, per the code read during design), not anything halium-specific.

- [ ] **Step 5: Ask the user to reboot back to Android, then reboot into SailfishOS, and confirm it still works — this is the mandatory gate.**

```
adb shell "reboot hybridos,sailfish"
```

Compare against Task 1's recorded baseline. If SailfishOS no longer boots correctly, **this is a blocking regression** — do not consider this plan complete. Bisect by reverting Task 2's `distros.conf` change first (fastest to test, since it's a one-line data change) to confirm whether the regression is in the *activation* (unlikely, since Sailfish's own `type=directory` section is untouched) or was somehow already present in the `type=halium` code path itself affecting the shared branch logic (re-read `trampoline_boot_hybridos()`'s `if (strcmp(distro_type, "halium") != 0)` branch carefully — Sailfish must still take the non-halium branch).

- [ ] **Step 6: Record the final result.**

Write down: did Milestone 0 pass (Step 4), and did the SailfishOS regression gate pass (Step 5)? This plan is complete only when both are confirmed yes.

---

## What's Explicitly Not in This Plan

Components C (Android-container LXC definition), D (Android-container disable list), and E (shared `/var/lib/android-data` bind mount) from the design spec are not implemented here. The design spec itself defers their exact shape to empirical, on-device work (`docs/superpowers/specs/2026-07-28-halium-boot-mode-design.md`, Non-Goals) — writing a no-placeholder TDD plan for "tune the disable list until it works" isn't possible without that on-device experimentation happening first. Once Task 11 confirms Milestone 0 (Ubuntu Touch's systemd reaches PID 1 with the halium branch active), the natural next step is a follow-up plan for Components C/D/E, informed by whatever `lxc-android-config`'s own failure modes look like against a real Android container attempt on this device — which can't be known until this plan's Milestone 0 is actually reached.
