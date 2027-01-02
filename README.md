# 3dscontext

An app for the Nintendo 3DS on Luma3DS that lists everything HOME shows, folders included, so you can go through it and act on a title:

- **Uninstall**: removes the title the right way for what it is (game or app CIA, NDS forwarder, DSiWare). A forwarder can take the ROM it starts with it.
- **Move to folder**: lists the folders you made in HOME and moves the title into one (or back to the top level).

Repository: `orenatobr/3ds-contextmenu`. The app keeps the name 3dscontext.

## Why it is an app and not a menu on HOME

The first idea was a context menu on the HOME screen, on Y. Two ways were tried and neither stays:

- **A Luma plugin (`.3gx`) cannot do it.** Luma's plugin loader only loads into a process when `(titleId >> 32) & 0xFFFFFFED == 0x00040000` ([`sysmodules/loader/source/loader.c`](https://github.com/LumaTeam/Luma3DS/blob/master/sysmodules/loader/source/loader.c)). HOME is an applet, `0x00040030`, which masks to `0x00040020`, so no plugin is ever loaded into it.
- **A background service drawing over HOME worked up to the drawing, and then glitched and froze a console.** It read the pad, freezed HOME and drew on its framebuffer (releases 0.3 to 0.5). It was removed in 0.6.0: a program that freezes HOME and paints on the screen behind the system's back is too easy to get wrong, and a wrong step leaves the console stuck.

So this is a normal app. It does not run in the background and changes nothing until you open it.

## Status: 0.6.0

| Part | Status |
| --- | --- |
| Layout reading, validation and moves | Tested on the host against a real console layout (168 games, 6 folders): every top level title into every folder and back, each result checked by a separate Python parser. |
| Title kinds, ROM path cleaning, uninstall plans, safe writes | Unit tested, with fault injection for the writes. |
| Forwarder layout (`path.txt`) | Read from 42 real NDS forwarder CIAs: all hold `sd:/roms/nds/<name>.nds`. |
| Build (`3dsx`, six region CIAs) | Builds with devkitARM and makerom. The CI builds the 3DSX on every pull request. |
| The app on a console | **Confirmed by the owner on a console with 0.6.0: it works as wanted.** Which kinds of title were uninstalled and moved was not recorded, so an untried kind (DSiWare, for one) may still surprise. |

## Install

You need Luma3DS. Install the CIA for your console's region with FBI (`3dscontext-EUR.cia`, `-USA`, `-JPN`, `-CHN`, `-KOR` or `-TWN`; EUR also covers AUS). The exheader can name only one HOME save, which is why there is one CIA per region. A wrong region shows an error that says which one to install.

If you ran 0.3 to 0.5: delete `sd:/luma/sysmodules/0004013000F7E502.cxi` (the old background service, it is not used any more) and the folder `sd:/3ds/3dscontext/shot`. Make sure Luma's `autoboot_mode` is `off` in `sd:/luma/config.ini` unless you set it for something else.

## Using it

| Key | Where | Does |
| --- | --- | --- |
| D-pad, **L**/**R**, touch | list | Move the cursor (**L**/**R** jump a page). |
| **A** | on a folder | Open it. |
| **B** | inside a folder | Back to the top level. At the top level it exits. |
| **Y** | on a title | Open the context menu: Move to folder, Uninstall. |
| **X** / **Y** | uninstall screen | Toggle *also delete the ticket* / *also delete the ROM file*. |
| **START** | list | Exit. |

### Uninstall

| What the icon is | How it is told apart | What is removed |
| --- | --- | --- |
| Game or app CIA (eShop, virtual console, homebrew, ROM inside) | Application title id, installed on the SD card or the NAND | The title, its update (`0x0004000E`, same id) and add-on content (`0x0004008C`, same unique id). |
| NDS forwarder | Product code `CTR-H-…` and a `romfs:/path.txt` (the ntr-forwarder layout) | As above, and its ticket. The ROM named in `path.txt` is deleted only if you switch that on. |
| DSiWare | `0x00048004` | The title on the NAND. Its save lives inside the title, so it goes too (the screen says so). |
| System title, the DS cartridge icon, 3dscontext itself | Everything else | Refused. |

Save data is never deleted. An eShop title's ticket is kept by default, because the ticket is what lets you download it again. A forwarder's ticket is homebrew, so it is removed by default.

The path a forwarder carries comes from inside a CIA, so it is never trusted. It must be a ROM file by extension inside a folder under `/roms`, `/_nds` or `/_gba`, with no component that is `.` or `..`, ends in a dot or a space, or holds a `~` (FAT short names such as `NINTEN~1` would otherwise reach any folder). The app checks that the file exists and shows the path before you choose.

### Move to folder

Folders are the ones you made in HOME. The title goes last in the folder. Moving the last title out of a folder removes the folder, as HOME does. Before writing, the app saves `Launcher.dat` and `SaveData.dat` to `sd:/3ds/3dscontext/backup/<date>/`, writes only the bytes that changed, reads them back, and puts the originals back if anything differs. HOME writes its own copy of the layout when it resumes, so after a move the app offers to restart the console, and leaving the app afterwards restarts it too (START, or B at the top level), so the change cannot be undone by leaving "for later".

To undo a move by hand, copy the two files of a backup folder over the live ones with a save manager.

## Build

You need [devkitPro](https://devkitpro.org) with `devkitARM`, `libctru` and `citro2d`, or just Docker:

```sh
docker run --rm -v "$PWD":/work -w /work devkitpro/devkitarm make
```

That produces `3dscontext.3dsx` and `3dscontext.elf`. For the CIAs, put `makerom` ([3DSGuy/Project_CTR](https://github.com/3DSGuy/Project_CTR), tag `makerom-v0.18.4`) and `bannertool` ([carstene1ns/3ds-bannertool](https://github.com/carstene1ns/3ds-bannertool)) on your `PATH` and run:

```sh
./scripts/build-cia.sh        # out/3dscontext-<region>.cia for every region (or name some: EUR USA)
```

`bannertool` has no macOS binary. Build it from source, and replace `u8 pad[padLength] = {0};` in `source/3ds/lz11.cpp` with a `memset` (a variable length array cannot take an initializer).

### Tests

The portable core runs on the host with a normal C compiler and Python 3:

```sh
make -C tests test
```

That builds the tests with AddressSanitizer and UndefinedBehaviorSanitizer, runs them, then runs a sweep: a generator script writes a console-sized layout, the C editor moves every title around it, and `tests/check_layout.py`, which shares no code with the editor, checks each result. To also run against your own files, set `CTX_FIXTURE_DIR` to a folder holding a real `Launcher.dat` and `SaveData.dat`. The sanitizers of the macOS compiler do not check leaks; run it in a Linux container (`docker run ... devkitpro/devkitarm make -C tests test`) to check those too.

### Releasing

The version lives in one place, the `VERSION` file (`MAJOR.MINOR.MICRO`). It is shown in the app header and written into the CIA's title version, which is what FBI lists. The ELF carries it as a compiler flag, and `build-cia.sh` refuses a stale build.

1. Bump `VERSION` in its own pull request.
2. Clean build with the Docker command above, check `strings 3dscontext.elf | grep -m1 '^v0\.'`.
3. `./scripts/build-cia.sh`, then `shasum -a 256 out/*.cia 3dscontext.3dsx > out/SHA256SUMS.txt`.
4. `gh release create vX.Y.Z --target main --latest` with the CIAs, `3dscontext.3dsx` and the sums.

## Files it reads and writes

See [docs/FORMAT.md](docs/FORMAT.md). It reads `Launcher.dat`, `SaveData.dat`, `Cache.dat` and `CacheD.dat` of HOME, and writes only position and folder bytes of the first two. The design notes are in [docs/DESIGN.md](docs/DESIGN.md) and the checklist for a console in [docs/HARDWARE-TEST.md](docs/HARDWARE-TEST.md).

## Credits

The HOME file offsets follow [HomeMenuEditor3DS](https://github.com/mrissaoussama/HomeMenuEditor3DS). The app shares its build and safe write code with [hometidy-3ds](https://github.com/orenatobr/hometidy-3ds).

Released under the [MIT license](LICENSE).
