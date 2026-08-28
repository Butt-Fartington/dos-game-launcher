# DOS Game Launcher

A colorful, keyboard-driven game launcher for MS-DOS computers. It was built
for a 486DX2 and targets MS-DOS 5.0 or later using Open Watcom's 16-bit
real-mode compiler.

![DOS Game Launcher menu](screenshots/dos-game-launcher-menu.png)

## Features

- 640×480 VGA interface with a spacious, paged 3×3 tile layout
- Word-wrapped game titles and flicker-free incremental selection updates
- Keyboard navigation with a dedicated `MORE >` tile for larger libraries
- Separate setup utility with a DOS file browser for `.EXE` and `.COM` files
- Low-memory batch trampoline that unloads the GUI before starting a game
- Automatic return to the launcher after a game exits
- Built-in three-voice AdLib/OPL2 music
- Streaming Standard MIDI format 0/1 and IMF playback through AdLib
- Configurable moving-star screen saver for CRT burn-in protection
- Up to 100 games configured through a readable INI file
- Optional kiosk mode that disables Escape

![Moving-star screen saver](screenshots/dos-game-launcher-screensaver.png)

## Quick start

Download the latest release and copy these files to a directory such as
`C:\LAUNCHER`:

- `LAUNCHER.EXE`
- `SETUP.EXE`
- `MENU.BAT`
- `GAMES.INI`

Run `SETUP.EXE` to configure the library, then start the menu with:

```bat
C:
CD \LAUNCHER
MENU
```

Always use `MENU.BAT`, rather than starting `LAUNCHER.EXE` directly. The batch
file lets the graphical program unload before a game starts, returning its
conventional memory to memory-sensitive DOS games.

## Controls

| Key | Action |
| --- | --- |
| Arrow keys | Move between tiles |
| Enter | Launch a game or select `MORE >` |
| Page Up / Page Down | Change pages |
| Home / End | Jump to the beginning/end |
| M | Mute or resume menu music |
| F1 | Show help |
| Escape | Exit when `AllowExit=Yes` |

## Setup utility

![DOS Game Launcher setup utility](screenshots/dos-game-launcher-setup.png)

When adding or editing a game, press `B` to browse. The browser displays DOS
directories and launchable `.EXE`/`.COM` files.

| Key | Browser action |
| --- | --- |
| Arrow keys | Move selection |
| Enter | Open a directory or select a program |
| Backspace | Parent directory |
| F2 | Cycle available drives |
| Escape | Cancel |

Selecting a program fills its working directory and executable fields. Press
`M` instead of `B` to enter paths manually.

## Configuration

`GAMES.INI` is intentionally simple:

```ini
[Launcher]
Title=DOS GAME LAUNCHER
AllowExit=Yes
Music=Yes
MusicFile=MENU.MID
MusicRate=560
ScreenSaverMinutes=3

[Game1]
Label=COMMANDER KEEN 4
Path=C:\GAMES\KEEN4
Exe=KEEN4E.EXE
Args=
```

External Standard MIDI format 0 and 1 files are streamed and mapped across all
nine OPL2 voices. Up to eight MIDI tracks are supported; General MIDI
percussion channel 10 is ignored. Headerless and length-prefixed IMF files are
also accepted at 560 or 700 Hz. If an external music file is unavailable, the
built-in tune plays automatically.

Set `ScreenSaverMinutes=0` to disable the moving-star saver. Set `Music=No` to
disable AdLib access and menu music.

## Build from source

Install Open Watcom 2.0 in `C:\WATCOM`, copy the repository to the DOS machine,
and run:

```bat
BUILDOW.BAT
```

This produces genuine 16-bit real-mode `LAUNCHER.EXE` and `SETUP.EXE` files.
No external graphics driver or DOS extender is required.

## Boot directly into the launcher

Add this near the end of `C:\AUTOEXEC.BAT`:

```bat
CD \LAUNCHER
MENU
```

For a kiosk-style installation, set `AllowExit=No` and keep `SETUP.EXE`
somewhere administrators can reach it.

## Hardware

- Intel 286 or later; a 386/486 is recommended
- MS-DOS 5.0 or later
- VGA-compatible graphics
- AdLib/OPL2-compatible sound is optional
- Approximately 120 KB of free conventional memory to start the menu

The launcher exits before running a game, so only the batch trampoline remains
while the game is active.

## License

MIT. See [LICENSE](LICENSE).
