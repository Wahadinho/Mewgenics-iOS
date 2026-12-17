# Mewgenics — iOS & iPadOS Port

An open-source native **iOS & iPadOS** port of **Mewgenics**, running on Apple Silicon via a custom Win64-to-ARM64 runtime layer backed by **SDL3** and **ANGLE (OpenGL ES 3.0 over Metal)**.

> **Legal Notice:** This repository contains **only** the iOS/iPadOS runtime, compatibility layer, and build scripts. **No copyrighted game files, executables, or assets are included.** You must legally own a PC copy of *Mewgenics* and supply your own game files.

---

## Credits & Acknowledgments

A huge thank you to the creator of the original **`mewgenics-android`** port! Their foundational work on the Win64-to-ARM64 compatibility runtime, OpenGL ES translation layer, shader translation, and low-memory architecture made this iOS/iPadOS port possible. This repository builds upon that core runtime and adapts it specifically for Darwin/iOS, Apple Silicon Metal (via ANGLE), iOS Jetsam memory constraints, UIKit/SceneDelegate lifecycle, and native iOS audio/touch handling.

---

## Key Features & Performance

- **Locked 60 FPS Gameplay:** Runs smoothly at 60 FPS on Apple Silicon iOS/iPadOS hardware (extensively tested on entry-level **iPad A16 (6 GB RAM)** and **iPhone 17 Pro Max**).
- **Automatic Jetsam-Aware Memory Scaling:** Queries `os_proc_available_memory()` at launch to dynamically adapt to your device's RAM:
  - **Low-RAM Devices (< 5 GB Jetsam budget, e.g., 4–6 GB iPads/iPhones):** Automatically enables the 4 GB file-backed swap arena (`W64_LOWMEM=1`, `BIG_MIN = 128 KB`) with `MAP_FIXED` physical page reclamation and `texture_scale_big 0.25`. Keeps active RAM around **~3.1 GB** with **> 1.0 GB of free headroom**.
  - **Mid-RAM Devices (5–7 GB Jetsam budget, e.g., 8 GB devices):** Disables the flash-file arena (`W64_LOWMEM=0`) for significantly faster direct-from-RAM loading and raises `texture_scale_big` to `0.5`.
  - **High-RAM Devices (7 GB+ Jetsam budget, e.g., 12–16 GB iPads):** Disables the flash-file arena and enables full-resolution textures (`texture_scale_big 1.0`).
- **Complete OpenGL ES 3.0 / Metal Pipeline:**
  - Full `GL_RGBA16F` (`0x881a`) -> `GL_HALF_FLOAT` (`0x140B`) FBO translation (fixing spell/post-processing black-ground bugs).
  - Emulated `glDrawElementsBaseVertex` for OpenGL ES 3.0.
  - On-the-fly S3TC/DXT texture decoding to RGBA8 for Apple GPUs under ANGLE Metal.
- **Native Multi-Touch Controls:**
  - **1-Finger Tap:** Left Click
  - **2-Finger Tap:** Right Click (inspect cats, items, stats)
  - **3-Finger Tap:** Middle Click (Tactical View toggle)
- **Resilient iOS Audio:** Explicit `AVAudioSession` (`AVAudioSessionCategoryPlayback`) activation at startup and on every `sceneDidBecomeActive` resume prevents audio dropouts after loading screens, Control Center overlays, or app switching.
- **Clean 16:9 Presentation:** Dynamic `1x` logical landscape sizing with accurate 16:9 viewport framing and letterboxing on 4:3 iPads.

---

## Installation Guide (Lite Unsigned IPA)

1. **Get the IPA:** Download `Mewgenics-iOS-Lite-unsigned.ipa` from the **Releases** tab, or compile it yourself using [`BUILD.md`](BUILD.md).
2. **Sideload:** Install the `.ipa` on your iPhone or iPad using **Feather**, **FlairStore**, **TrollStore**, or **LiveContainer**.
3. **Copy Your PC Game Files:**
   - Open the iOS **Files** app (or connect your device to a Mac/PC via Finder/iTunes File Sharing).
   - Navigate to **On My iPad / iPhone -> Mewgenics**.
   - Create a folder named **`game`** (so the path is `Documents/game/`).
   - Copy your legally owned PC *Mewgenics* files into `Documents/game/`, including `Mewgenics.exe` and all `.gpak` / asset subdirectories.
   - *(Alternative supported paths: `Documents/game_files/` or directly inside `Documents/`.)*
4. **Launch & Play:**
   - Open the app. On 6 GB devices, the initial unpack/load to the main menu takes ~60–90 seconds while SWF assets and textures are decompressed.
   - Save data and `settings.txt` are automatically stored in `Documents/save_data/`.

---

## Documentation Index

- [`BUILD.md`](BUILD.md) — Full macOS build instructions, `scripts/build_ios.sh` usage, game file placement guide, and GitHub CLI release workflow.
- [`IOS_FIXES.md`](IOS_FIXES.md) — Detailed technical breakdown of every iOS-specific bug we encountered and the exact code fix applied.
- [`POST_MORTEM.md`](POST_MORTEM.md) — Deep-dive engineering post-mortem on Jetsam, virtual memory, ANGLE/Metal, and audio.
- [`CHANGELOG.md`](CHANGELOG.md) — Complete version history and technical release notes.

---

## Support the Project

If you enjoy this port and want to support ongoing retro and PC-to-iOS/macOS preservation work, consider buying me a coffee on Ko-fi:

[![Ko-fi](https://img.shields.io/badge/Support%20on-Ko--fi-FF5E5B?style=for-the-badge&logo=ko-fi&logoColor=white)](https://www.ko-fi.com/wahadinho)

**https://www.ko-fi.com/wahadinho**
