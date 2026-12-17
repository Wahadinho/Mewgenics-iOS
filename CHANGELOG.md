# Changelog

## v1.0.0 — Initial iOS & iPadOS Release (2026-12-17)

### Added
- **Native iOS & iPadOS Port:** Full 60 FPS gameplay via SDL3 and ANGLE (OpenGL ES 3.0 over Metal).
- **Automatic Jetsam Memory Detector (`ios/ios_main.m`):** Uses `os_proc_available_memory()` at startup to automatically toggle `W64_LOWMEM` (flash-file arena) and scale `texture_scale_big` (`0.25` for < 5 GB Jetsam, `0.5` for 5–7 GB, `1.0` for 7 GB+).
- **Native Multi-Touch Controls:** 1-finger tap (Left Click), 2-finger tap (Right Click), 3-finger tap (Middle Click / Tactical View).
- **Resilient iOS Audio (`AVAudioSession`):** Activates `AVAudioSessionCategoryPlayback` at startup and on `sceneDidBecomeActive`.
- **Automated Build Script (`scripts/build_ios.sh`):** One-command unsigned Release build, `Info.plist` bundle ID verification, and Lite `.ipa` packaging.

### Fixed
- **Jetsam 4 GB OOM Crashes (`runtime/src/k32_sync.c`):** Added a 4 GB file-backed swap arena (`BIG_MIN = 128 KB`) with `MAP_FIXED` physical page reclamation (replacing ineffective Darwin `MADV_DONTNEED`) and reduced worker stack sizes.
- **Virtual Address Space Exhaustion:** Capped `VirtualAlloc(..., MEM_RESERVE)` reservations to 128 MB chunks.
- **Apple Clang Constructor Ordering:** Added explicit constructor priorities to `gl_es_init`.
- **Black Ground Spell Bug (*Magic Missile* `0x502`/`0x506`):** Routed `t_glTexImage2D` in `runtime/src/gl_thunks.c` through `es_glTexImage2D` in `runtime/src/gl_es.c` so `GL_RGBA16F` (`0x881a`) FBO textures are properly translated to `GL_HALF_FLOAT` (`0x140B`).
- **White Screen & ES 3.0 Compatibility:** Emulated `glDrawElementsBaseVertex`, enabled DXT-to-RGBA8 decoding on Apple GPUs, and removed the `GL_TEXTURE_MAX_LEVEL` hack.
- **Audio Dropouts:** Fixed silent audio after *Continue Game* / app backgrounding via explicit `AVAudioSession` management.
- **Xcode Linker Override:** Fixed `Ld` failure by using `OTHER_LDFLAGS=$(inherited) -framework AVFoundation`.
