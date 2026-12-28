#!/bin/sh
# Offline tests of phone_discord.luau with a fake phone. Exit 0 = all good.
cd "$(dirname "$0")/.." || exit 1
V="$(cygpath -m "$HOME")/AppData/Local/VODKA"
SDK=${VISE_SDK:-D:/Coding/GTA6Mods/_extracted/tools/VISE-Developer-SDK-0.9.10-windows-x64/VISE-Offline-Luau-0.1.0-windows-x64}  # VISE Developer SDK, offline Luau tester
T=$(mktemp -d) && mkdir "$T/s" "$T/t" "$T/app" && cp tests/*.test.luau "$T/t" || exit 1
python tests/fake_phone.py scripts/phone_discord.luau "$(cygpath -m "$T/s/phone_discord.luau")" &&
LOCALAPPDATA="$(cygpath -w "$T/app")" "$SDK/bin/vise-mod-test.exe" "$(cygpath -m "$T/s")" --tests "$(cygpath -m "$T/t")" --lib "$V/scripts/lib" --natives "$V/profiles/natives.1.0.2.1.json" --seconds 3600
rc=$?; rm -rf "$T"; exit $rc
