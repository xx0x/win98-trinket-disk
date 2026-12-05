# D3W98SE – Doom 3 on Windows 98 SE

A patch that lets **Doom 3** and **Doom 3: Resurrection of Evil** (version 1.2
and later) start on Windows 98 SE natively, without KernelEx.

Without it, Windows 98 refuses to start the game:

> The DOOM3.EXE file is linked to missing export
> KERNEL32.DLL:GlobalMemoryStatusEx.

| Files | Description |
|---|---|
| [`D3W98SE.EXE`](D3W98SE.EXE) | the patcher (runs on Windows 98 and newer) |
| [`source/`](source/) | source and `build.sh` (mingw-w64) |

## Use

1. Copy `D3W98SE.EXE` into the Doom 3 folder (next to `Doom3.exe`).
2. Run it. It lists the game files and what they need. Press **P** and
   Enter to patch.
3. Start the game as usual. Resurrection of Evil uses the same `Doom3.exe`,
   so it is patched too.

To undo it, run `D3W98SE.EXE` again and press **R**. Each patched file has a
`.bak` copy next to it. Revert checks that the `.bak` file is the original
before restoring it.

Command line: `D3W98SE [/status | /patch | /revert] [game folder]`

## Versions

| Game files | Result |
|---|---|
| `Doom3.exe`, `Doom3Ded.exe` 1.3.1 (the final official update) | patched |
| `Doom3.exe`, `Doom3Ded.exe` 1.2 (the 1.2 patch, also installed by RoE) | patched |
| `Doom3.exe` 1.0 / 1.1 from the original CDs (SafeDisc) | not supported: update to 1.3.1 (or 1.2) first |

The patcher reads each file's import table rather than matching a list of
versions, so other unprotected builds that import `GlobalMemoryStatusEx` are
patched the same way. It refuses SafeDisc-protected files and leaves them
unchanged: SafeDisc resolves their real imports itself, so this method can't
work there.

## What it changes

Windows 98 has no `GlobalMemoryStatusEx` (Windows 2000+). Doom 3 uses it to
read the amount of RAM. In each affected file the patcher:

* renames the import to `GlobalMemoryStatus`, which Windows 95/98 have;
* adds a small section `.w98p` with a `GlobalMemoryStatusEx` replacement
  that calls `GlobalMemoryStatus` and converts the result;
* points the entry point at a few instructions that place the replacement
  in the import slot and then jump to the original entry point.

Nothing else in the game is modified. The other functions Doom 3 imports exist
on Windows 98 SE. Some of them, such as `TryEnterCriticalSection` and
`SetProcessAffinityMask`, are only stubs there that return failure; the game
falls back to other calls when they fail.

The status screen also lists any other import that the current Windows lacks
(for example in `gamex86.dll` or in a mod's DLL).

## Testing

Tested on real hardware: Doom 3 and Resurrection of Evil, version 1.3.1, on
Windows 98 SE (Czech), Athlon XP 2600+, 512 MB RAM, Radeon 9600 128 MB. Both
run without problems.

Also tested in an English Windows 98 SE virtual machine (no 3D acceleration):

* The patched 1.2 and 1.3.1 `Doom3.exe` and `Doom3Ded.exe` start. Unpatched,
  they fail with the error above.
* Patch → revert restores files identical to the originals. The SafeDisc 1.0
  file is left untouched.

The 1.2 version hasn't been played on real hardware yet.