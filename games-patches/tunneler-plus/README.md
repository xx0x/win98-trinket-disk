# Tunneler Plus

**TUNNELER 2.0** (Geoffrey Silverton, 1991), the two-player split-screen tank
game for DOS, with two fixes:

* **WASD controls.** The blue player moves with W A S D instead of W A X D.
* **Graphics on non-English systems.** Under code page 852 (Czech, Slovak,
  Polish, Hungarian, … Windows 98 and DOS) the original game's screen is
  striped and its text unreadable. The patched game displays correctly under
  any code page.

The original is public domain ("feel free to copy it for friends, BBS's,
etc.", from its information screen), so both the original and the patched
game are included.

| Files | Description |
|---|---|
| [`TUNNELER.EXE`](TUNNELER.EXE) | the patched game, ready to run |
| [`TUNNELER.ICO`](TUNNELER.ICO) | bonus: an icon for a desktop shortcut (the game's blue tank) |
| [`source/TUNNELER.EXE`](source/TUNNELER.EXE) | the original 2.0 release (21,345 bytes, PKLITE-compressed) |
| [`source/tunplus.py`](source/tunplus.py) | the patch tool: makes the patched game from the original (Python 3, no extra modules) |
| [`source/mkicon.py`](source/mkicon.py) | makes `TUNNELER.ICO` |

## Controls

| | Blue (left screen) | Green (right screen) |
|---|---|---|
| up | W | ↑ |
| down | **S** (originally X) | ↓ |
| left / right | A / D | ← / → |
| fire | Ctrl | Enter |

Hold two direction keys at once to move diagonally. F1 / F2 turn the sound on / off
during a game.

## Use

Copy `TUNNELER.EXE` anywhere and run it, from DOS or from Windows 9x. It runs
in a window or full screen (Alt+Enter).

For a desktop shortcut with an icon, copy `TUNNELER.ICO` next to the game,
create a shortcut to `TUNNELER.EXE`, open its Properties → Program → Change
Icon and browse to `TUNNELER.ICO`. The icon is the game's blue tank pointing
up, in 16×16, 32×32 and 48×48, with 16 colours and a transparent background,
so Windows 95/98 can use it.

## What it changes

* **WASD controls.** Blue's "down" key: scancode 2Dh (X) → 1Fh (S), in the
  game's key table. The instructions screen says `<S> down` to match.
* **Graphics under any code page.** The game's 160×100 mode is a
  text mode with 4 scan lines per row, and each pixel pair is character DDh
  (▌, left half block). Under code page 852 (Czech, Slovak, Polish,
  Hungarian, …) DDh is the letter Ţ. Czech Windows 98 uses 852 in DOS boxes,
  so the screen came out striped and text such as PRESS ANY KEY was hard to
  read. The patched game loads its own ▌ glyph for DDh after setting the video
  mode (EGA/VGA). Leaving the game sets the text mode again, which restores the
  code page font, so the console isn't affected afterwards. Under code page
  437 (English) the loaded glyph is the same as the built-in one, so nothing
  changes there.
* The title screen has a new line under the author's name: *Plus mod (WASD,
  graphics fix) by xx0x*.
* The game checks its own text strings for tampering ("This is a bad copy of
  TUNNELER.EXE"). The new text is outside the checked area and the changed
  line gives the same check value, so the check still runs and passes.

The original is compressed with PKLITE. The patch tool expands it, so the
patched `TUNNELER.EXE` is a plain DOS EXE (39,712 bytes). Nothing else in the
game is modified.

To rebuild: `python3 source/tunplus.py` (writes `TUNNELER.EXE` next to this
README). The tool refuses any input other than the original release (SHA-1
`ccfaf02fccbbc0b6221f30414aec58d0b36241dd`).

## Testing

Tested on real hardware: Czech Windows 98 SE, Athlon XP 2600+, Radeon 9600.
The controls and the graphics fix work there. The original showed the striped
screen on this PC.

Also tested in a Czech Windows 98 SE virtual machine (UTM):

* S moves the blue tank down, X does nothing, W / A / D and the arrow keys work.
* Title and instructions screens show the new text. The self-check passes.
* With code page 852 active, the original shows the striped graphics full screen.
  The patched game displays correctly, and after it quits the DOS prompt still
  shows the 852 characters (Ţ, Ů).
