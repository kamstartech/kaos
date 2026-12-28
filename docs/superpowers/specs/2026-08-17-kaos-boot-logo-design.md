# Kaos Boot Logo / Boot Animation Design

## Overview

Create a boot animation for the Kaos ROM that communicates the core value proposition: **one device running many operating systems, with Kaos as the unifying layer**. The animation is inspired by the polished, premium reveal style of Resurrection Remix, but centers Kaos while showing supported distros orbiting around it.

## Concept: Orbital Emblem

A central Kaos emblem draws itself at the center of the screen. Supported OS logos fly in one by one, fade up, light up with their brand colors, and settle into a slow orbit around the Kaos glyph. A subtle "Kaos" wordmark fades in below.

### Composition

- **Centerpiece:** Kaos glyph — a stylized uppercase "K" formed from two diagonal strokes that cross and extend slightly past each other, creating a subtle chaos-star / compass shape. The glyph is encircled by a thin, broken orbit ring.
- **Orbit lane:** A single circular path around the emblem carries the supported OS logos:
  - Android
  - Kali
  - Sailfish OS
  - Ubuntu
  - Droidian (or Linux penguin if no official Droidian mark is available)
- **Wordmark:** "Kaos" in a clean, geometric sans-serif below the emblem.
- **Optional tagline:** "One Device. Every OS." in smaller text beneath the wordmark.
- **Frame:** 1080×2400 portrait by default, a common modern tall-screen resolution. The emblem is centered vertically around 40% from the top. Device maintainers can re-render the animation for other resolutions if needed.

## Color Palette

| Element | Color | Notes |
|---------|-------|-------|
| Background | `#000000` | AMOLED-friendly black |
| Kaos glyph | `#E8EAED` | Cold white |
| Kaos glow / ring accents | `#00F0FF` (cyan), `#FF2A6D` (magenta) | Subtle chaos accent |
| Android logo | `#3DDC84` | Brand color |
| Kali logo | `#367BF0` / `#1ABC9C` | Brand color |
| Sailfish OS logo | `#00A3E0` | Brand color |
| Ubuntu logo | `#E95420` | Brand color |
| Droidian / penguin | `#A855F7` / `#FCC624` | Brand or fallback color |
| Wordmark | `#E8EAED` at 70% opacity | Does not compete with emblem |
| Tagline | `#9AA0A6` at 50% opacity | Very subtle |

Each OS logo lights up with a soft outer glow in its own brand color when it locks into orbit, then settles to a steady 60% glow so the Kaos center remains dominant.

## Animation Storyboard

Total duration: **~4 seconds**, 30 fps.

| Time | Action |
|------|--------|
| 0.0s | Black screen |
| 0.3s | Kaos glyph begins drawing itself (0.8s ease-out) |
| 1.1s | Orbit ring fades in as a thin cyan circle |
| 1.3s | Android logo flies in from the right, fades 0→100%, brand-color glow pulses on as it locks into orbit |
| 1.6s | Kali logo flies in from lower-right |
| 1.9s | Sailfish OS logo flies in from bottom |
| 2.2s | Ubuntu logo flies in from lower-left |
| 2.5s | Droidian / penguin logo flies in from left |
| 2.8s | All logos settle into a slow clockwise orbit (~6°/sec); glow reduces to steady 60% |
| 3.0s | "Kaos" wordmark fades in below the emblem |
| 3.4s | Optional tagline fades in |
| 4.0s | Sequence completes; final frame holds until boot finishes |

### Motion Details

- Fly-in paths are curved toward each orbital slot, with a slight overshoot and settle.
- Glow pulse is a 100ms fast brighten followed by a settle to steady state.
- The 4-second sequence plays once, then holds.

## Asset Requirements

### Vector Sources (placeholder / final)

- `kaos-emblem.svg` — Kaos glyph + broken orbit ring
- `kaos-wordmark.svg` — "Kaos" text
- `kaos-tagline.svg` — optional tagline
- `os-logo-android.svg`
- `os-logo-kali.svg`
- `os-logo-sailfish.svg`
- `os-logo-ubuntu.svg`
- `os-logo-droidian.svg` (or `os-logo-penguin.svg` as fallback)

Currently the render pipeline uses placeholder colored circles with single-letter labels for the OS logos. Replace these with the real trademarked logos once assets are available.

### Boot Animation Output

- Resolution: 1080×2400 (default; scalable to other device resolutions)
- Frame rate: 30 fps
- `part0/` — frames 0–36: emblem draw + ring fade-in
- `part1/` — frames 37–120: logos fly in and orbit
- `part2/` — frames 121–end: hold frame

### Deliverables

- `art/kaos-boot-logo/bootanimation.zip` — final boot animation
- `art/kaos-boot-logo/preview/kaos-bootanimation-preview.gif` — preview GIF
- `art/kaos-boot-logo/scripts/render.py` — frame render pipeline
- `art/kaos-logo-sources.zip` — SVGs and source files

## Integration

### Tree Location

The canonical, device-agnostic animation asset lives under `art/kaos-boot-logo/`. Device trees reference it directly so the same asset can be used by every Kaos device without copying files.

In `device/xiaomi/perseus/BoardConfig.mk`:

```make
TARGET_BOOTANIMATION := art/kaos-boot-logo/bootanimation.zip
```

Other devices can use the same path, or re-render the animation for their own resolution with `art/kaos-boot-logo/scripts/render.py` and point `TARGET_BOOTANIMATION` at their generated zip.

### Testing on Device

```bash
adb shell su -c "mount -o remount,rw /product"
adb push art/kaos-boot-logo/bootanimation.zip /product/media/bootanimation.zip
adb reboot
```

## Open Questions / Next Steps

1. Replace the placeholder OS logos (colored circles with single-letter labels) with real trademarked assets for Android, Kali, Sailfish OS, Ubuntu, and Droidian.
2. Replace the placeholder Kaos emblem and wordmark with the final vector artwork and typeface.
3. Decide whether to include the optional tagline and finalize its wording.
4. Confirm `desc.txt` frame counts when the final asset set is re-rendered.
5. Add per-resolution presets to `render.py` for other supported devices.
