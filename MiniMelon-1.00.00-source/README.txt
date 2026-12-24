MINI MELON  1.00.00   (64-bit PC)
Plays Game Boy, Game Boy Color, Game Boy Advance, DS and (experimental) DSi games.
Built on mGBA 0.10.5 and melonDS 1.1 (commit 068ef39083b4983819ee4ee25c748ff4be59f049). GPL-3.0, see "licenses".
An unofficial project, not endorsed by the emulator authors or any console maker.

== START ==
Unzip to a folder you can write to and run MiniMelon.exe. Put games (.gba .gb .gbc .sgb .nds .dsi) in "games",
browse to another folder, or drag a game onto the window. Keep font.ttf beside the program.

== CONTROLLERS ==
Common pads work directly. Unknown pads get a generic layout; if buttons are wrong, remap them in
Settings > Controls, or add a "gamecontrollerdb.txt" (SDL mapping format) beside the program.
Button names below are by position: A = bottom face button, B = right. "Guide" is the centre button;
View+Menu (Back+Start) does the same if your pad or system has none.

== HOME ==
Top: clock, then the highlighted game's name and console. Left/right move, A opens, B goes up a folder.
Start or Guide jumps to the buttons: All list/Tiles, Favorites, Search, Settings, Exit.
Recently played games in the folder you are viewing come first (kept in recent.txt).
Favorites: highlight a game and press Y (top face button, or Y on the keyboard); press again to remove it.
The Favorites button lists them from any folder; B goes back. They are kept in favorites.txt.

== IN A GAME ==
Guide, View+Menu or Esc: pause.   Left trigger: fast forward on/off (Tab: hold).   F11: full screen.
DS: R3 (press the right stick) hides or shows the cursor dot.
DS: right stick moves the cursor, right trigger touches and drags (mouse works too).
Keyboard: arrows, X=A, Z=B, S=R, A=L, Enter=Start, Backspace=Select, C=DS X, V=DS Y.

== PAUSE ==
Continue, Save slot (left/right, five slots), Save state, Load state, Game settings, Reset, Exit to menu.
DS adds: Screen layout (7 choices), Swap screens, Edit layout (drag screens with the mouse, resize from
the blue corner; B, Esc or right-click when done). Pausing closes the DS lid; resuming opens it.
Also shown: battery, time, date and this session's play time (not stored).

== SETTINGS ==
Full screen, window size, scaling, smooth filter, scanlines (GB/GBA), volume, fast-forward speed, FPS,
game pictures (last screen or your art), Personalize, Controls (includes DS cursor speed), reset games folder.
Personalize: 16 tile colors or a hex code; background (Watermelon by default, 5 colors, dark lines, or a GIF); music track or
random; music volume (starts at 40%); menu sounds; clock and battery; run DS games as DS or DSi; menu buttons and tile shape (mix as you like).
Menu buttons: Modern sleek, Block simple, Capsules, Soft squares, Dock.
Tile shape: Squares, Bubbles, Rounded, Hexagons, Posters (shaped tiles crop picture edges).
Tile opacity: 1 to 10, fades only the block behind a tile, never your picture or screenshot.

== YOUR FILES ==
art/<game>.png|jpg      picture for the home tile (choose Game pictures > Game art)
gamebg/<game>.png|jpg   picture behind that game
backgrounds/*.gif       menu backgrounds; 1920x1080 or smaller advised, cropped to fill. No video files.
music/*.wav             menu music
saves/                  battery saves and save states. Back this up.
settings.bin            your settings; delete it to reset everything.

== DSI (experimental, not tested) ==
Put files dumped from your own console in "dsi": bios9.bin (4 KB), bios7.bin (16 KB), dsi_bios9.bin,
dsi_bios7.bin (64 KB each), dsi_firmware.bin, dsi_nand.bin (with footer). The NAND is required.
It is copied to saves/dsi_nand_copy.bin and only the copy changes. DSi save states may not load.
Normal DS games need none of these files.

== FOR DEVELOPERS ==
Files
  main.c        everything you see: menus, input, drawing, sound, settings, and the mGBA side
  nds.cpp       small C interface around melonDS (load, frame, lid, save states, DSi setup, files)
  stubs.inc     empty versions of the melonDS platform functions that are not needed
  stb_image.h   picture and GIF decoding
  app.rc, icon.ico   program icon and version
  build.sh, make.sh, win.cmake, winp.cmake   build scripts

How main.c works
  "screen" says which menu is shown. count() gives its number of items, activate() handles A,
  goBack() handles B, move() handles the d-pad and draw() paints it. To add a menu item, change
  count(), activate() and draw() together.
  The main loop reads events (event()), runs emulate() or emulateDS() while playing, then draws.
  Speed is paced by the amount of queued audio.
  "held" blocks buttons still down when a game resumes until they are released.
  Settings are the "cfg" struct, saved byte for byte. Only ADD new fields at the end, so old files load.
  Save states: saves/<game>.ssN plus a .bmp picture.
  A -DSELFTEST build runs a short scripted tour: ./test game.gba

Building (Linux with mingw-w64, cmake and a POSIX shell)
  Folder layout: mgba-0.10.5/  melonDS-master/  SDL2-2.30.10/  SDL2_ttf-2.22.0/ (mingw devel packages)
  and this folder named minimelon/. Then run:  sh minimelon/build.sh
  Never compile nds.cpp without melonDS's own CXX_DEFINES (make.sh reads them); a mismatch crashes DS loading.

If you share builds, publish the matching source of everything built in, and keep the license files.
