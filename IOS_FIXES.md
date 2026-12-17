# iOS-Specific Fixes & Engineering Solutions

This document details every iOS/iPadOS-specific issue encountered while porting *Mewgenics* and the exact technical fix implemented in the codebase.

---

## 1. iOS Jetsam 4 GB OOM Crash (`runtime/src/k32_sync.c`)
- **Symptom:** On 6 GB devices (e.g., iPad A16), iOS Jetsam immediately terminated the app (`SIGKILL`) during startup or gameplay once memory crossed ~4.0–4.3 GB.
- **Root Cause:** *Mewgenics* unpacks large SWF/texture buffers across 25+ worker threads. On Darwin/iOS, standard `malloc` anonymous pages count directly against the strict Jetsam limit, and `madvise(..., MADV_DONTNEED)` does **not** immediately reclaim dirty anonymous pages from the Jetsam footprint.
- **Solution:**
  - Implemented a **4 GB file-backed `mmap` swap arena** (`MAP_SHARED` over a temporary file) for large `HeapAlloc` allocations (`>= BIG_MIN`).
  - Replaced `MADV_DONTNEED` with **`MAP_FIXED` remapping** when freeing arena runs so iOS immediately reclaims physical pages and drops the Jetsam footprint.
  - Tuned **`BIG_MIN` to `128 KB`** (after validating `64 KB` at ~3.13 GB RAM), balancing low physical RAM usage (~3.1–3.2 GB active, > 1 GB free headroom) with reduced arena mutex contention during multi-threaded startup.
  - Reduced worker thread stack sizes to minimize per-thread memory overhead.

---

## 2. Automatic Jetsam Memory Detector (`ios/ios_main.m`)
- **Symptom:** Hardcoding `W64_LOWMEM=1` forced 8 GB+ and 12–16 GB devices to use the slower flash-file swap arena and `0.25` texture scaling unnecessarily.
- **Solution:**
  - Added `<os/proc.h>` and queried **`os_proc_available_memory()`** at startup in `SDL_main`.
  - **< 5120 MB available:** Sets `W64_LOWMEM=1`, `texture_scale_big 0.25`, `soundeffect_cache_size_mb 32`.
  - **5120–7167 MB available:** Sets `W64_LOWMEM=0` (disables flash-file arena for fast RAM-only loading), `texture_scale_big 0.5`, `soundeffect_cache_size_mb 64`.
  - **>= 7168 MB available:** Sets `W64_LOWMEM=0`, `texture_scale_big 1.0`, `soundeffect_cache_size_mb 64`.

---

## 3. Virtual Address Space Exhaustion (`MEM_RESERVE`)
- **Symptom:** Large `VirtualAlloc(..., MEM_RESERVE)` requests from the Windows guest allocator failed on iOS due to Darwin's tighter user-space virtual address range.
- **Solution:** Capped `MEM_RESERVE` reservations to **128 MB** chunks so the guest allocator and worker pool operate cleanly within iOS virtual memory limits.

---

## 4. Apple Clang Static Constructor Ordering (`runtime/src/gl_es.c`)
- **Symptom:** Uninitialized OpenGL ES translation tables at boot under Apple Clang.
- **Solution:** Assigned explicit constructor priorities to `gl_es_init` so the ES translation layer always initializes before any SDL or guest GL bridge calls execute.

---

## 5. Black Ground / Disappearing Floor on Spells (*Magic Missile*) (`runtime/src/gl_thunks.c`, `runtime/src/gl_es.c`)
- **Symptom:** Casting *Magic Missile* (and similar post-processing spells) caused the entire battlefield floor to turn black, logging `[gl-err] glTexImage2D -> 0x502` (`GL_INVALID_OPERATION`) followed by `[gl-err] glClear -> 0x506` (`GL_INVALID_FRAMEBUFFER_OPERATION`).
- **Root Cause:** Guest calls resolved via `wglGetProcAddress` routed through `t_glTexImage2D` in `runtime/src/gl_thunks.c`, which called host `glTexImage2D` directly and **completely bypassed** `es_glTexImage2D` and `es_tex_fix` in `runtime/src/gl_es.c`. When the game created a `GL_RGBA16F` (`0x881a`) FBO texture with `GL_UNSIGNED_BYTE` + `NULL`, OpenGL ES 3.0 rejected it.
- **Solution:**
  - Exposed `es_glTexImage2D` as non-static in `runtime/src/gl_es.c`.
  - Forwarded `t_glTexImage2D` in `runtime/src/gl_thunks.c` directly to `es_glTexImage2D`, ensuring every 2D texture upload passes through `es_tex_fix` (which converts `0x881a` + `GL_UNSIGNED_BYTE` to `GL_HALF_FLOAT` `0x140B`).

---

## 6. White Screen & Missing Textures on ES 3.0 (`runtime/src/gl_es.c`)
- **Symptom:** White screen or broken textures during rendering and unsupported desktop draw calls.
- **Solution:**
  - Emulated **`glDrawElementsBaseVertex`** using a scratch index buffer for non-zero base vertices (not part of core OpenGL ES 3.0).
  - Decoded S3TC/DXT textures to RGBA8 on Apple GPUs under ANGLE Metal.
  - Removed a problematic `GL_TEXTURE_MAX_LEVEL` override that broke mipmap completeness.

---

## 7. Audio Dropouts on Continue Game / App Backgrounding (`ios/ios_main.m`, `scripts/build_ios.sh`)
- **Symptom:** Audio occasionally went silent after clicking *Continue Game*, pulling down Control Center, or briefly backgrounding the app, even though SDL3's audio callback continued producing non-zero PCM audio.
- **Root Cause:** Without an explicit `AVAudioSession` category and reactivation hook, iOS CoreAudio can mute or fail to resume audio output after interruptions or heavy loading stalls.
- **Solution:**
  - Added `mew_activate_audio_session()` using `AVAudioSessionCategoryPlayback` and `[s setActive:YES error:&err]` in `ios/ios_main.m`, called at `SDL_main` startup and inside `sceneDidBecomeActive`.
  - Linked `AVFoundation` safely in `scripts/build_ios.sh` using `'OTHER_LDFLAGS=$(inherited) -framework AVFoundation'` (preventing `xcodebuild` from overwriting existing linker flags).

---

## 8. Aspect Ratio, Windowing & Multi-Touch (`ios/ios_main.m`)
- **Dynamic 1x Landscape Sizing:** Reads `[UIScreen mainScreen].bounds.size` in landscape orientation (e.g., `1180x820` on iPad A16) and exports `W64_RENDER_SIZE`, preserving a crisp 16:9 game viewport (`1180x664`) with clean letterboxing.
- **UIWindowScene & Metal Binding:** Binds SDL's `UIWindow` to the active `UIWindowScene` and attaches `CAMetalLayer` for ANGLE Metal presentation.
- **Multi-Touch Mouse Emulation:** Maps 1-finger tap to Left Click, 2-finger tap to Right Click, and 3-finger tap to Middle Click (Tactical View).
