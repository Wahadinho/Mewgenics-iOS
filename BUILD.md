# Building & Deploying Mewgenics for iOS / iPadOS

This document covers everything required to compile the iOS/iPadOS port from source on macOS, package an unsigned Lite `.ipa`, transfer your PC game files to your device, and publish releases to GitHub.

---

## 1. Prerequisites

- **macOS** (Apple Silicon recommended)
- **Xcode** with the **iOS SDK (`iphoneos`)** installed
- **Homebrew** packages:
  ```bash
  brew install cmake ninja gh
  ```
- **Python 3** (bundled with macOS / Xcode Command Line Tools; used to verify/update `Info.plist`)

---

## 2. One-Command Build & `.ipa` Packaging

The repository includes an automated build script at `scripts/build_ios.sh` that:
1. Compiles the `Mewgenics` scheme in `Release` mode for `iphoneos` (unsigned) with `OTHER_LDFLAGS=$(inherited) -framework AVFoundation` so `AVAudioSession` links cleanly without overriding Xcode's existing SDL3/ANGLE linker flags.
2. Sets `CFBundleIdentifier` in `Mewgenics.app/Info.plist`.
3. Stages `Payload/Mewgenics.app` and zips it into `out/Mewgenics-iOS-Lite-unsigned.ipa`.

Run from the repository root:

```bash
chmod +x scripts/build_ios.sh
./scripts/build_ios.sh
```

To specify your own bundle identifier:

```bash
BUNDLE_ID="com.yourname.mewgenics" ./scripts/build_ios.sh
```

**Expected output:**
- `** BUILD SUCCEEDED **`
- `out/Mewgenics-iOS-Lite-unsigned.ipa` (~1.9 MB Lite binary, without game assets)

---

## 3. Where to Place Game Files on iOS / iPadOS

Because this is a **Lite** package, it does not contain any copyrighted game files. After sideloading `Mewgenics-iOS-Lite-unsigned.ipa` (via **Feather**, **FlairStore**, **TrollStore**, or **LiveContainer**):

1. Locate the app's `Documents` directory:
   - **On-device:** Open the Apple **Files** app -> **On My iPad** (or **On My iPhone**) -> **Mewgenics**.
   - **Via Mac Finder:** Connect your device via USB -> select it in Finder -> **Files** tab -> expand **Mewgenics**.
2. Create a subfolder named **`game`** inside `Documents`.
3. Copy your entire PC *Mewgenics* installation into **`Documents/game/`** so the layout looks like:
   ```text
   Documents/
   ├── game/
   │   ├── Mewgenics.exe
   │   ├── resources.gpak   (and all other PC game data/folders)
   │   └── ...
   └── save_data/           (created automatically by the app)
   ```
4. **Alternative auto-detected paths:** At startup, `ios/ios_main.m` checks for `Mewgenics.exe` in this order:
   1. `Documents/game_files/Mewgenics.exe`
   2. `Documents/game/Mewgenics.exe`
   3. `Documents/Mewgenics.exe`

---

## 4. Publishing to GitHub with `gh` CLI

### Initialize and Push the Clean iOS Repository

```bash
cd ~/Desktop/Mewgenics-iOS
git init
git add .
git commit -m "Initial release: Mewgenics iOS/iPadOS port (v1.0.0)"
git branch -M main

# Log in to GitHub CLI if not already authenticated
gh auth status || gh auth login

# Create a public repository and push
gh repo create Mewgenics-iOS --public --source=. --remote=origin --push
```

### Create a GitHub Release & Upload the Unsigned `.ipa`

```bash
gh release create v1.0.0 \
  /Users/wahad/mewgenics-ios-port/mewgenics-android/out/Mewgenics-iOS-Lite-unsigned.ipa \
  --title "Mewgenics iOS/iPadOS v1.0.0 (Lite Unsigned)" \
  --notes-file CHANGELOG.md
```

> **Important:** Never commit `Mewgenics.exe`, `.gpak` files, `.ipa` files, or `build/` directories to Git.
