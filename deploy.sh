#!/bin/sh
# Script tests, then copies plugin (build it first: plugin\build.cmd) and script into VODKA (hot-reloads in a running game).
cd "$(dirname "$0")" && sh tests/run.sh || exit 1
D="$HOME/AppData/Local/VODKA"; mkdir -p "$D/scripts/phone_discord"
put() { cmp -s "$1" "$2" || cp "$1" "$2"; cmp "$1" "$2"; }
put scripts/phone_discord/icon.png "$D/scripts/phone_discord/icon.png" && put scripts/phone_discord/leave.png "$D/scripts/phone_discord/leave.png" \
  && put plugin/phone_discord.asi "$D/plugins/phone_discord.asi" && put scripts/phone_discord.luau "$D/scripts/phone_discord.luau" && echo DEPLOYED
