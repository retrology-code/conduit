#!/bin/sh
# Build Conduit.app from the SwiftPM product.
set -e
cd "$(dirname "$0")"
swift build -c release
APP=Conduit.app
rm -rf "$APP" && mkdir -p "$APP/Contents/MacOS"
cp .build/release/Conduit "$APP/Contents/MacOS/"
cat > "$APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleName</key><string>Conduit</string>
<key>CFBundleIdentifier</key><string>org.retrology.conduit</string>
<key>CFBundleExecutable</key><string>Conduit</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>0.1</string>
<key>LSMinimumSystemVersion</key><string>14.0</string>
<key>NSHighResolutionCapable</key><true/>
</dict></plist>
PLIST
echo "built $PWD/$APP"

# Conduit.saver: the ScreenSaver bundle (ScreenSaverView subclass ConduitSaverView).
SAVER=Conduit.saver
rm -rf "$SAVER" && mkdir -p "$SAVER/Contents/MacOS"
cp .build/release/libConduitSaver.dylib "$SAVER/Contents/MacOS/Conduit"
cat > "$SAVER/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleName</key><string>Conduit</string>
<key>CFBundleIdentifier</key><string>org.retrology.conduit.saver</string>
<key>CFBundleExecutable</key><string>Conduit</string>
<key>CFBundlePackageType</key><string>BNDL</string>
<key>CFBundleShortVersionString</key><string>0.1</string>
<key>CFBundleVersion</key><string>1</string>
<key>NSPrincipalClass</key><string>ConduitSaverView</string>
<key>LSMinimumSystemVersion</key><string>14.0</string>
</dict></plist>
PLIST
codesign --force --sign - "$SAVER" >/dev/null 2>&1 || true   # ad-hoc; release builds need a Developer ID + notarization
echo "built $PWD/$SAVER"
