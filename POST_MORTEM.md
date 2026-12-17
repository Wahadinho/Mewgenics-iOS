# Technical Post-Mortem: Porting Mewgenics to iOS & iPadOS

Bringing *Mewgenics* (a Win64 desktop game) to iOS and iPadOS on top of a custom ARM64 runtime, SDL3, and ANGLE (OpenGL ES 3.0 over Metal) required solving several deep platform differences between Android/Linux and Darwin/iOS. This post-mortem documents what broke, why it broke, and how each issue was resolved and verified on real hardware (iPad A16 6 GB & iPhone 17 Pro Max).

---

## 1. Surviving iOS Jetsam on 6 GB Devices
Unlike Android's `memfd_create`, iOS does not expose anonymous swappable shared memory that escapes foreground memory accounting, and Jetsam aggressively terminates foreground apps around ~4.0–4.3 GB on 6 GB devices.

- **What failed first:** Standard `MADV_DONTNEED` on Darwin does not immediately evict dirty pages from the Jetsam footprint, causing memory to climb until `SIGKILL`.
- **What worked:** Backing large `HeapAlloc` blocks (`>= BIG_MIN`) with a 4 GB file-backed `mmap` arena and using **`MAP_FIXED` remapping** on free to immediately return physical pages to the kernel.
- **Tuning & Auto-Detection:** Testing `BIG_MIN = 64 KB` brought active RAM down to ~3.13 GB (> 1.1 GB free headroom). Raising `BIG_MIN` to `128 KB` reduced multi-threaded startup mutex contention while preserving safe headroom. Finally, adding `os_proc_available_memory()` detection ensured 8 GB+ devices bypass the file arena completely for faster loading and higher texture quality.

---

## 2. Tracking Down the "Black Ground" *Magic Missile* Bug
Casting *Magic Missile* turned the entire battle grid black while UI elements remained visible. Logs showed:
- `[gl-err] glTexImage2D -> 0x502`
- `[gl-err] glClear -> 0x506`

Even after adding detailed logging inside `es_glTexImage2D` (`runtime/src/gl_es.c`), **nothing printed** when the error occurred. That single clue exposed the real bug: `Mewgenics.exe` resolved `glTexImage2D` through `wglGetProcAddress`, which bound it to `t_glTexImage2D` in the auto-generated `runtime/src/gl_thunks.c` — completely bypassing `es_glTexImage2D` and `es_tex_fix`.

When the spell created a `GL_RGBA16F` (`0x881a`) post-processing FBO texture with `GL_UNSIGNED_BYTE` + `NULL`, OpenGL ES 3.0 rejected it, leaving the FBO incomplete (`0x506`). Forwarding `t_glTexImage2D` directly to `es_glTexImage2D` routed it through `es_tex_fix` (`0x881a` -> `GL_HALF_FLOAT` `0x140B`) and immediately fixed the bug.

---

## 3. Audio Loss After *Continue Game* & Linker Flag Pitfall
During testing, audio dropped out after clicking *Continue Game* and briefly triggering `sceneWillResignActive` -> `sceneDidBecomeActive`, even though the audio callback log confirmed `peak 0.499` PCM output.

- **Fix:** Explicitly configured `AVAudioSession` (`AVAudioSessionCategoryPlayback`) at startup and on every `sceneDidBecomeActive`.
- **Build Pitfall:** Passing `OTHER_LDFLAGS="-framework AVFoundation"` directly to `xcodebuild` overwrote Xcode's existing linker flags and caused `Ld` to fail. Using `'OTHER_LDFLAGS=$(inherited) -framework AVFoundation'` in `scripts/build_ios.sh` preserved all project linker flags and fixed the build.

---

## 4. Final Verified State
- **Frame Rate:** Locked 60 FPS on iPad A16 (GPU ~10–12 ms).
- **Memory:** ~3.1–3.2 GB active RAM with > 1 GB free Jetsam headroom on 6 GB devices; direct RAM mode on 8 GB+ devices.
- **Graphics & Audio:** Zero OpenGL errors during gameplay, spells render cleanly, and audio survives backgrounding and Control Center interruptions.
