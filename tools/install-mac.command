#!/bin/bash
# Installs a downloaded Lumen build: the VST3 and AU into your plug-in folders, the standalone
# app into Applications. Right-click this file and choose Open (macOS asks once, because it
# came from the internet).
set -e
cd "$(dirname "$0")"

VST3="$HOME/Library/Audio/Plug-Ins/VST3"
AU="$HOME/Library/Audio/Plug-Ins/Components"
APPS="$HOME/Applications"
mkdir -p "$VST3" "$AU" "$APPS"

# Downloads are marked "quarantined"; plug-ins carrying that mark won't load in a host.
xattr -dr com.apple.quarantine Lumen.vst3 Lumen.component Lumen.app 2>/dev/null || true

rm -rf "$VST3/Lumen.vst3" "$AU/Lumen.component" "$APPS/Lumen.app"
ditto Lumen.vst3 "$VST3/Lumen.vst3"
ditto Lumen.component "$AU/Lumen.component"
ditto Lumen.app "$APPS/Lumen.app"

# Make macOS notice the new Audio Unit straight away.
killall -9 AudioComponentRegistrar 2>/dev/null || true

echo
echo "Installed:"
echo "  VST3  $VST3/Lumen.vst3"
echo "  AU    $AU/Lumen.component"
echo "  App   $APPS/Lumen.app"
echo
echo "In Ableton Live: Settings > Plug-ins, turn on 'Use Audio Units v2' and/or 'Use VST3"
echo "Plug-in System Folders', then click Rescan. Lumen is under Plug-ins > Lumen Audio."
