#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT_DIR"

BUNDLE_ID="${BUNDLE_ID:-www.vrkutak.com.mew}"
SCHEME="Mewgenics"
PROJECT="build/ios/MewgenicsIOS.xcodeproj"
APP_PATH="build/ios/Release-iphoneos/Mewgenics.app"
OUT_IPA="out/Mewgenics-iOS-Lite-unsigned.ipa"

echo "[1/3] Building Mewgenics for iOS (Release, unsigned)..."
xcodebuild \
  -project "$PROJECT" \
  -scheme "$SCHEME" \
  -configuration Release \
  -sdk iphoneos \
  CODE_SIGNING_ALLOWED=NO \
  CODE_SIGNING_REQUIRED=NO \
  CODE_SIGNING_IDENTITY="" \
  'OTHER_LDFLAGS=$(inherited) -framework AVFoundation' \
  -jobs "$(sysctl -n hw.ncpu)"

echo "[2/3] Setting CFBundleIdentifier -> $BUNDLE_ID..."
python3 - "$APP_PATH/Info.plist" "$BUNDLE_ID" << 'PY'
import plistlib, sys
p, bid = sys.argv[1], sys.argv[2]
with open(p, "rb") as f:
    pl = plistlib.load(f)
pl["CFBundleIdentifier"] = bid
with open(p, "wb") as f:
    plistlib.dump(pl, f)
print("Verified CFBundleIdentifier:", pl["CFBundleIdentifier"])
PY

echo "[3/3] Packaging $OUT_IPA..."
mkdir -p build/ipa_stage/Payload out
rm -rf build/ipa_stage/Payload/Mewgenics.app "$OUT_IPA"
cp -R "$APP_PATH" build/ipa_stage/Payload/
(cd build/ipa_stage && zip -qry ../../"$OUT_IPA" Payload)
ls -lh "$OUT_IPA"
echo "Done!"
