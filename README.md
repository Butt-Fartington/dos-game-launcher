# DOS Game Launcher

I put this together because I wanted a simple, good-looking way for people to
pick and play games on an old DOS computer without having to type commands or
remember where everything was installed. I originally built it for an Intel
486DX2 that I was setting up for an event, and it worked out great for the kids.

The games show up as big tiles. You move around with the arrow keys, press
Enter, and the selected game starts. When the game quits, it comes right back
to the launcher. There is also a separate setup program, so you do not have to
edit the configuration file by hand unless you want to.

![DOS Game Launcher menu](screenshots/dos-game-launcher-menu.png)

## What it does

- 640×480 VGA interface with a spacious, paged 3×3 tile layout
- Word-wrapped game titles and flicker-free incremental selection updates
- Keyboard navigation with a dedicated `MORE >` tile for larger libraries
- Separate setup utility with a DOS file browser for `.EXE` and `.COM` files
- Menu unloads itself before starting a game, leaving the memory free
- Automatic return to the launcher after a game exits
- Built-in three-voice AdLib/OPL2 music
- Streaming Standard MIDI format 0/1 and IMF playback through AdLib
- Configurable moving-star screen saver for CRT burn-in protection
- Up to 100 games configured through a readable INI file
- Optional kiosk mode that disables Escape

![Moving-star screen saver](screenshots/dos-game-launcher-screensaver.png)

## Getting it running

Grab the [latest release](https://github.com/Butt-Fartington/dos-game-launcher/releases/latest)
and copy these four files into a directory on the DOS computer. I use
`C:\LAUNCHER`, but you can put it somewhere else if you like.

- `LAUNCHER.EXE`
- `SETUP.EXE`
- `MENU.BAT`
- `GAMES.INI`

Run `SETUP.EXE` first and add your games. Once that is done, start the launcher
like this:

```bat
C:
CD \LAUNCHER
MENU
```

One important thing: use `MENU.BAT` to start it. Do not run `LAUNCHER.EXE`
directly. The batch file lets the menu get completely out of memory before the
game starts. That matters on a DOS machine, especially with games that need all
the conventional memory they can get.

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

The setup side is pretty straightforward. You can add, edit, delete, and
rearrange games from the main screen. When you add or edit one, press `B` to
browse the computer. It will show directories along with the `.EXE` and `.COM`
files that a DOS game might use.

| Key | Browser action |
| --- | --- |
| Arrow keys | Move selection |
| Enter | Open a directory or select a program |
| Backspace | Parent directory |
| F2 | Cycle available drives |
| Escape | Cancel |

Once you select a program, Setup fills in the working directory and executable
for you. You can press `M` instead if you would rather type the paths manually.
Use Launcher Settings to change the title, music, screen saver delay, and
whether people are allowed to exit the menu. It also has a **Start launcher
when DOS boots** switch, so Setup can take care of the boot entry for you.

## Configuration

Everything is saved in `GAMES.INI`. It is meant to stay readable, so you can
still open it in a text editor and make changes yourself if that is easier.
Here is an example:

```ini
[Launcher]
Title=DOS GAME LAUNCHER
AllowExit=Yes
Music=Yes
MusicFile=MENU.MID
MusicRate=560
ScreenSaverMinutes=3
StartOnBoot=No

[Game1]
Label=COMMANDER KEEN 4
Path=C:\GAMES\KEEN4
Exe=KEEN4E.EXE
Args=
```

For music, point `MusicFile` to a standard MIDI format 0 or 1 file. The launcher
plays it through an AdLib-compatible card and makes use of all nine OPL2 voices.
It also accepts headerless and length-prefixed IMF files at 560 or 700 Hz. If
the music file is missing or cannot be played, it falls back to the tune built
into the launcher.

The moving stars kick in after the number of minutes set in
`ScreenSaverMinutes`. Press a key and the menu comes right back. Set it to `0`
if you do not want the screen saver. Set `Music=No` if you do not want the menu
to use the AdLib card.

## Build from source

If you just want to use the launcher, the compiled programs are already in the
release and you can skip this part. If you want to change the source, install
Open Watcom 2.0 in `C:\WATCOM`, copy the repository to the DOS machine, and run:

```bat
BUILDOW.BAT
```

That builds genuine 16-bit real-mode copies of `LAUNCHER.EXE` and `SETUP.EXE`.
There is no DOS extender or separate graphics driver to install.

## Boot directly into the launcher

The easy way is to run `SETUP.EXE`, choose **Launcher Settings**, and set
**Start launcher when DOS boots** to `1`. Setup adds a clearly marked section
to `C:\AUTOEXEC.BAT`. Set it back to `0` later and Setup removes only that
section, leaving the rest of your boot configuration alone. When it updates an
existing file, it also keeps the previous copy as `C:\AUTOEXEC.DGL`.

If you would rather set it up by hand, put this near the end of
`C:\AUTOEXEC.BAT`:

```bat
CD \LAUNCHER
CALL MENU.BAT
```

For something kids or guests will be using, set `AllowExit=No`. That keeps the
Escape key from dropping them back to the DOS prompt. You may also want to keep
`SETUP.EXE` somewhere only the person maintaining the computer knows about.

## Hardware

- Intel 286 or later; a 386/486 is recommended
- MS-DOS 5.0 or later
- VGA-compatible graphics
- AdLib/OPL2-compatible sound is optional
- Approximately 120 KB of free conventional memory to start the menu

I built and tested this around a 486DX2, but it should run on a 286 or newer DOS
computer with VGA graphics. An AdLib card is only needed for music; everything
else still works without one.

The launcher needs about 120 KB of conventional memory to start. It exits
before launching a game, so it does not sit in the background taking memory
away from the game itself.

## License

MIT. See [LICENSE](LICENSE).
