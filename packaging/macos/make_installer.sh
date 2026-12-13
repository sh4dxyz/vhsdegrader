#!/bin/bash
# Builds "NATCOM Data Degrader.pkg" and a .dmg around it. Unsigned installer, ad-hoc signed plugins.
set -euo pipefail
ART="${1:-build/NATCOM_artefacts/Release}"
OUT="${2:-dist-mac}"
NAME="NATCOM Data Degrader"
VER="1.0.0"
ROOT="$OUT/root"; rm -rf "$OUT"; mkdir -p "$ROOT/Library/Audio/Plug-Ins/VST3" "$ROOT/Library/Audio/Plug-Ins/Components" "$ROOT/Applications"
cp -R "$ART/VST3/$NAME.vst3" "$ROOT/Library/Audio/Plug-Ins/VST3/"
cp -R "$ART/AU/$NAME.component" "$ROOT/Library/Audio/Plug-Ins/Components/"
cp -R "$ART/Standalone/$NAME.app" "$ROOT/Applications/"
# make sure nothing carries quarantine / resource forks
xattr -cr "$ROOT" || true
pkgbuild --root "$ROOT" --identifier com.natcom.datadegrader.pkg --version "$VER" \
  --install-location / "$OUT/component.pkg"
cat > "$OUT/dist.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
  <title>$NAME</title>
  <welcome file="welcome.html"/>
  <options customize="never" require-scripts="false" hostArchitectures="arm64,x86_64"/>
  <domains enable_anywhere="false" enable_localSystem="true"/>
  <choices-outline><line choice="default"/></choices-outline>
  <choice id="default" title="$NAME"><pkg-ref id="com.natcom.datadegrader.pkg"/></choice>
  <pkg-ref id="com.natcom.datadegrader.pkg">component.pkg</pkg-ref>
</installer-gui-script>
XML
mkdir -p "$OUT/res"
cat > "$OUT/res/welcome.html" <<'HTML'
<html><body style="font-family:-apple-system"><h2>NATCOM Data Degrader</h2>
<p>Installe les plugins VST3 et AU ainsi que l'application autonome.<br>
Installs the VST3 and AU plugins and the standalone app.</p>
<p>Après l'installation, relancez votre DAW et rescannez les plugins.</p></body></html>
HTML
productbuild --distribution "$OUT/dist.xml" --resources "$OUT/res" --package-path "$OUT" "$OUT/$NAME.pkg"
# DMG
D="$OUT/dmg"; mkdir -p "$D"
cp "$OUT/$NAME.pkg" "$D/"
cp packaging/macos/LISEZMOI-READ-ME.txt "$D/"
hdiutil create -volname "$NAME" -srcfolder "$D" -ov -format UDZO "$OUT/NATCOM-Data-Degrader-macOS.dmg"
echo "done: $OUT/NATCOM-Data-Degrader-macOS.dmg"
