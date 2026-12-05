<img src="./img/win98-trinket-disk.png" alt="win98-trinket-disk logo" style="width:300px" />

# win98 trinket disk
Hand-picked set of new utilities and drivers for old systems, each tested on real hardware.

## Drivers

### NUSB 3.6 Universal – USB mass storage

USB flash drives, card readers and cameras plus a generic USB 2.0 stack for
Windows 98 SE in any language. A rebuild of Maximus Decim's NUSB 3.6 that keeps
your Windows in its own language instead of overwriting system files with
English ones – and is simpler and safer to install: no manual Device Manager
clean-up, file checks, backup and full uninstall.

* Download: [NUSB36UNIV.EXE](https://github.com/xx0x/win98-trinket-disk/raw/main/drivers/usb-mass-storage/NUSB36UNIV.EXE)
* More info: [drivers/usb-mass-storage](drivers/usb-mass-storage/README.md)

### XGP98 – Xbox controllers

A driver that lets Xbox 360, Xbox One and Xbox Series X|S controllers and
compatible third-party controllers work on Windows 98 SE over a USB connection.
An adaptation of the Linux `xpad` driver. Works with or without NUSB.

* Download: [XGP98.INF](https://github.com/xx0x/win98-trinket-disk/raw/main/drivers/xbox-gamepad/XGP98.INF) and [XGP98.SYS](https://github.com/xx0x/win98-trinket-disk/raw/main/drivers/xbox-gamepad/XGP98.SYS) (keep both in one folder)
* More info: [drivers/xbox-gamepad](drivers/xbox-gamepad/README.md)

## Games & Patches

### D3W98SE – Doom 3 on Windows 98 SE

Lets Doom 3 and Resurrection of Evil (1.2 and later) start on Windows 98 SE
without KernelEx: it supplies the one missing Windows 2000 function
(`GlobalMemoryStatusEx`), keeps `.bak` copies and can revert. Tested with
Doom 3 and RoE 1.3.1 on a Czech Windows 98 SE PC (Athlon XP, Radeon 9600).

* Download: [D3W98SE.EXE](https://github.com/xx0x/win98-trinket-disk/raw/main/games-patches/doom3-win98se/D3W98SE.EXE) (copy it into the Doom 3 folder and run it)
* More info: [games-patches/doom3-win98se](games-patches/doom3-win98se/README.md)

## AI and Transparency

The contents of this repository were developed primarily using AI models
(specifically Claude Opus 5.5). Even though the author tried to verify most of
the things, there is absolutely no responsibility of any kind – use everything
here at your own risk.
