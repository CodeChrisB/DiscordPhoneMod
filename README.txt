DISCORD PHONE APP 0.9.2 for GTA VI (single player, VISE script + plugin)
========================================================================

Discord as an app on the in-game phone: chat, join calls and share your gameplay
while you walk or drive. It opens only Discord, nothing else.


YOU NEED
--------
- Game build 1.0.2.1 in a runner that VISE supports
- VISE 1.1.0 or newer, installed and working. 1.2.2 or newer is recommended, and
  needed with Darner and Larp More Better (LMB).
- Microsoft Edge WebView2 Runtime. Windows 11 already has it.
- An internet connection and a Discord account


INSTALL
-------
1. Close the game.
2. Open the folder of your runner, where VISE is installed. It has a "scripts"
   and a "plugins" folder in it.
3. Copy "scripts" and "plugins" from this zip into it and let them merge:
      plugins\phone_discord.asi
      scripts\phone_discord.luau
      scripts\phone_discord\  (the whole folder)
4. Start the game, take out the phone, open "Discord" and log in once.
It works next to the Real Web Browser mod. Each has its own login.


CONTROLS
--------
Cursor              Left stick / D-pad / arrow keys / mouse
Click               A / Enter / left mouse button
Select text         Hold A (or the left mouse button) and move
Scroll              Right stick / Page Up, Page Down / mouse wheel
Zoom                LB, RB / Ctrl and + -
Back                B / Backspace (outside text fields) / right mouse button
Menu                Y (tap) / Home (camera and sound, permissions, controls).
                    In a car a tap on Y gets you out instead.
Screen keyboard     X (opens by itself in text fields)
Reload              F5
Close               Hold B / End
Leave, stay in call Hold Y (controller or keyboard): puts the phone away
While you type (or the phone keyboard is open) the game ignores your keys and
the stick: no walking, driving or pause menu by accident. Esc / Start still pause.


CALLS AND SHARING
-----------------
Discord has to ask before it uses your microphone or a camera. You answer in the
bar at the top. A red sign shows while a camera or microphone is on.
Camera: choose "GTA VI Gameplay" in Discord. With the phone's Camera app open,
Discord gets that picture instead.
Share Your Screen: sends the gameplay with the game's sound, or the phone's
screen (see the menu). Never your PC's desktop.
Uploads open the phone's camera roll (made and tested with VODKA; the photos of
LMB, Darner and other runners are looked for in their own data folders).
"Take photo" there opens the phone's camera on the whole screen. Walk and look
around as usual (mouse or right stick), also up and down.
  Photo  A / left click      Video  Y / V (again = stop)
  Turn the phone  X / R      Back   B / right click
  Zoom   LT RT / wheel       Filter d-pad or arrow keys left, right
While filming: X / Shift = run, Y / V or B / right click = stop.
Upright phone = upright picture (9:16), sideways = wide (16:9). Then choose "Use"
or "Retake". Videos: 30 pictures a second with the game's sound, up to 60 seconds,
about 0.4 MB per second (more when much moves). Websites have limits (Discord without Nitro: 10 MB), so the
menu has "Small files" (0.2 MB per second) on the camera and sound page.


GOOD TO KNOW
------------
- Links to other websites do not open.
- Your login stays on your PC, in the "phone_discord_data" folder next to
  "plugins". Anybody with that folder may be signed in as you: never share it.
- Discord is real. Watch what is on screen when you record or stream.
- For single player only.


REMOVE
------
Close the game, delete the files listed above and, for your login too, the
"phone_discord_data" folder.


This is an unofficial fan project. It is not made or supported by Rockstar Games
or Discord. The Discord name and logo are trademarks of Discord Inc.
