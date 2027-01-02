# 3dscontext

> Repository: `orenatobr/3ds-contextmenu`. The app, the service and the files keep the name 3dscontext.

A context menu for the Nintendo 3DS HOME Menu on Luma3DS. A small service starts at boot and watches for **Y** on HOME. Y freezes HOME and draws a menu over its own screen: a list of what HOME shows, and on a title:

- **Uninstall**: removes the title the right way for what it is (game or app CIA, NDS forwarder, DSiWare). A forwarder can take the ROM it starts with it.
- **Move to folder**: lists the folders you made in HOME and moves the title into one (or back to the top level).

## Known gaps

Read this before expecting a finished HOME feature.

- **The menu is drawn on HOME, but it starts from a list, not from the icon under the cursor.** Y on HOME freezes it and draws the menu over the bottom screen (see [docs/OVERLAY.md](docs/OVERLAY.md)): a list of what HOME shows, a folder at a time, then Move to folder and Uninstall. Finding the icon under the cursor is not done ([issue 3](https://github.com/orenatobr/3ds-contextmenu/issues/3)); the screenshots the service saves are for that. `launch = reboot` in `config.ini` gives the old app instead, `launch = panel` only a test panel. No public API says which icon HOME's cursor is on. A diagnostic build to find it is in [docs/PROBE.md](docs/PROBE.md) ([issue 3](https://github.com/orenatobr/3ds-contextmenu/issues/3)). Until that is done the menu is "the app's menu", not "HOME's menu".
- **The console side is almost untested.** 0.3.0 crashed at the start of the service on the first run (fixed in 0.3.1 and 0.3.2). Nothing after the service start has been confirmed on a console: the pad read, the "no game loaded" rule, opening the app, uninstall per kind, the move and the restart. The host tests cover the editing logic only ([issue 5](https://github.com/orenatobr/3ds-contextmenu/issues/5)).
- **The "no game loaded" rule is a guess.** It assumes HOME does not use the application memory region and that 4 MiB is a safe limit. The service logs the number it sees, and `app_mem_limit` in `config.ini` changes the limit.

Status: **0.4.1.** The editing logic is tested on the host against a real console layout. The parts that talk to the system (the service, AM, the launch) are written from the libctru headers and the Luma3DS source and are untested on hardware. See [What is and is not verified](#what-is-and-is-not-verified) and the [hardware test](docs/HARDWARE-TEST.md).

## Why it is not a `.3gx` plugin

The first idea was a Luma3DS plugin. Luma's plugin loader only loads into a process when `(titleId >> 32) & 0xFFFFFFED == 0x00040000` ([`sysmodules/loader/source/loader.c`](https://github.com/LumaTeam/Luma3DS/blob/master/sysmodules/loader/source/loader.c)). That matches applications (`0x00040000`), demos (`0x00040002`) and system applications (`0x00040010`). HOME is an applet, `0x00040030`, which masks to `0x00040020`, so no plugin is ever loaded into it. Hooking HOME itself would mean patching its code per region and firmware, with no way to test without the console.

So the menu is split in two:

| Piece | What it is | Job |
| --- | --- | --- |
| `3dscontextd` | Luma system module (`.cxi`) | Starts at boot, reads the pad, and on **Y alone** with no game or app loaded opens the app. |
| `3dscontext` | CIA app | Shows the HOME layout with its icons, and the context menu for the selected title. |
| `3dscontext-boot.3dsx` | Luma autoboot launcher | Starts the service on every boot. |

**The one thing that differs from a real HOME menu:** no public API tells a background process which icon HOME's cursor is on. The service opens the app on Y, and you pick the title again inside it. That is one extra move of the D-pad, and it keeps the feature independent of the firmware version. Making Y act on the icon under the cursor needs the address of that value in HOME's memory on your firmware; [docs/PROBE.md](docs/PROBE.md) is a diagnostic build that finds it ([issue 3](https://github.com/orenatobr/3ds-contextmenu/issues/3)).

## Install

You need Luma3DS 12 or later with **Enable loading external FIRMs and modules** and **Enable game patching** on (Luma's boot menu, or `enable_external_firm_and_modules = 1` and `enable_game_patching = 1` in `sd:/luma/config.ini`), and the release files.

1. Install the CIA for your console's region with FBI (`3dscontext-EUR.cia`, `-USA`, `-JPN`, `-CHN`, `-KOR` or `-TWN`). The exheader can name only one HOME save, which is why there is one CIA per region. A wrong region shows an error that says which one to install.
2. Copy the service for your region, `0004013000F7E502-<REGION>.cxi` (EUR, USA, JPN, CHN, KOR or TWN), to `sd:/luma/sysmodules/` **renamed to `0004013000F7E502.cxi`**, the name Luma loads. The exheader names the HOME Menu's own saves, which differ per region.
3. Open 3dscontext once. It starts the service, and the top screen says **Background service: started** (or **running**).
4. Press **HOME** to leave, then **Y** on the HOME screen with no game suspended. The app opens.

### Starting the service at every boot

No Luma3DS setting starts a custom system module by itself. Luma can autoboot a homebrew title though, and that is the hook. `3dscontext-boot.3dsx` is a tiny launcher: with `autoboot_mode = 3ds` Luma opens HOME, HOME runs `sd:/boot.3dsx`, the launcher starts the service and returns to HOME.

```sh
./scripts/autoboot.sh on 3dscontext-boot.3dsx   # the console's FTP server must be open; CTX_FTP=ip:port if it is not 192.168.1.75:5000
./scripts/autoboot.sh off                       # undo
```

`on` copies your current `/boot.3dsx` (the homebrew menu, or another launcher) to `/3ds/3dscontext/prev-boot.3dsx`, puts the launcher in its place, and sets `autoboot_mode = 3ds` (the old config is kept as `config.ini.3dscontext.bak`). Running `boot.3dsx` later by hand, or with **L** held, opens the saved program, so the homebrew menu keeps working. If the HomeTidy clock service is installed the launcher starts it too, since both want the single `boot.3dsx`.

Know the limits: this is Luma's autoboot feature and it has its own known problems (for example [a forced shutdown with the power button can leave NS in a bad state on the next boot](https://github.com/LumaTeam/Luma3DS/issues/1882)). If the console misbehaves at boot, hold **Select** while powering on to open Luma's boot menu and turn autoboot off, or take the SD card out and set `autoboot_mode = off`.

## Using it

| Key | Where | Does |
| --- | --- | --- |
| D-pad, **L**/**R**, touch | list | Move the cursor (**L**/**R** jump a page). |
| **A** | on a folder | Open it. |
| **B** | inside a folder | Back to the top level. At the top level it exits. |
| **Y** | on a title | Open the context menu. |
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

Folders are the ones you made in HOME. The title goes last in the folder. Moving the last title out of a folder removes the folder, as HOME does. Before writing, the app saves `Launcher.dat` and `SaveData.dat` to `sd:/3ds/3dscontext/backup/<date>/`, writes only the bytes that changed, reads them back, and puts the originals back if anything differs. HOME writes its own copy of the layout when it resumes, so the app then offers to restart the console, and leaving the app afterwards restarts it too (START, or B at the top level), so the change cannot be undone by leaving "for later".

To undo a move by hand, copy the two files of a backup folder over the live ones with a save manager.

## Configuration

`sd:/3ds/3dscontext/config.ini` (read by the service every 30 seconds, optional):

```ini
; overlay = the menu drawn on HOME itself. panel = only a test panel over HOME. reboot = the app opens after a restart of the console (slow, certain). ns = over HOME (instant; falls back to reboot if refused).
launch = overlay
; Save both screens to sd:/3ds/3dscontext/shot/ each time the menu opens (for finding the cursor).
shots = 1
; Bytes of application memory below which "no game is loaded". The service logs the number it sees when you press Y.
app_mem_limit = 4194304
```

The service writes `daemon.log` (newest 64 KB) and `daemon.status` (a heartbeat every minute) in the same folder.

## What is and is not verified

| Part | Status |
| --- | --- |
| Layout reading, validation and moves | Tested on the host, including a real console layout (168 games, 6 folders): every top level title into every folder and back, each result checked by a separate Python parser. |
| Title kinds, ROM path cleaning, uninstall plans, trigger, config, safe writes | Unit tested, with fault injection for the writes. |
| Forwarder layout (`path.txt`) | Read from 42 real NDS forwarder CIAs: all hold `sd:/roms/nds/<name>.nds`. |
| Build (`3dsx`, service `.cxi`, six region CIAs) | Builds with devkitARM and makerom. The CI builds the 3DSX files on every pull request. |
| Service start, pad reading, "no application loaded" check, launching the app | **Not run on a console.** |
| `AM_DeleteTitle` for each kind, and whether DSiWare is listed | **Not run on a console.** |
| Move, write to HOME's saves, restart | **Not run on a console** (the same write path is what HomeTidy uses). |

If a step fails, the screen or `daemon.log` says where. [docs/HARDWARE-TEST.md](docs/HARDWARE-TEST.md) is the short checklist.

## Build

You need [devkitPro](https://devkitpro.org) with `devkitARM`, `libctru` and `citro2d`, or just Docker:

```sh
docker run --rm -v "$PWD":/work -w /work devkitpro/devkitarm sh -c 'make && make -f Makefile.daemon && make -f Makefile.boot'
```

That produces `3dscontext.3dsx`, `3dscontext.elf`, `3dscontextd.elf` and `3dscontext-boot.3dsx`. For the CIAs and the `.cxi`, put `makerom` ([3DSGuy/Project_CTR](https://github.com/3DSGuy/Project_CTR), tag `makerom-v0.18.4`) and `bannertool` ([carstene1ns/3ds-bannertool](https://github.com/carstene1ns/3ds-bannertool)) on your `PATH` and run:

```sh
./scripts/build-cia.sh        # out/3dscontext-<region>.cia for every region (or name some: EUR USA)
./scripts/build-daemon.sh     # out/0004013000F7E502-<REGION>.cxi, one per region (and the diagnostic -probe.cxi when `make -f Makefile.daemon probe` was run)
```

`bannertool` has no macOS binary. Build it from source, and replace `u8 pad[padLength] = {0};` in `source/3ds/lz11.cpp` with a `memset` (a variable length array cannot take an initializer).

### Tests

The portable core runs on the host with a normal C compiler and Python 3:

```sh
make -C tests test
```

That builds the tests with AddressSanitizer and UndefinedBehaviorSanitizer, runs them, then runs a sweep: a generator script writes a console-sized layout, the C editor moves every title around it, and `tests/check_layout.py`, which shares no code with the editor, checks each result. To also run against your own files, set `CTX_FIXTURE_DIR` to a folder holding a real `Launcher.dat` and `SaveData.dat`.

### Releasing

The version lives in one place, the `VERSION` file (`MAJOR.MINOR.MICRO`). It is shown in the app header and written into the CIA's title version, which is what FBI lists. The ELF carries it as a compiler flag, and `build-cia.sh` refuses a stale build.

1. Bump `VERSION` in its own pull request.
2. `rm -rf build`, build the ELFs with the Docker command above, check `strings 3dscontext.elf | grep -m1 '^v0\.'`.
3. `./scripts/build-cia.sh`, `./scripts/build-daemon.sh`, then `shasum -a 256 out/*.cia out/*.cxi 3dscontext-boot.3dsx > out/SHA256SUMS.txt`.
4. `gh release create vX.Y.Z --target main --latest` with the CIAs, the `.cxi`, `3dscontext-boot.3dsx`, `3dscontext.3dsx` and the sums.

## Files it reads and writes

See [docs/FORMAT.md](docs/FORMAT.md). It reads `Launcher.dat`, `SaveData.dat`, `Cache.dat` and `CacheD.dat` of HOME, and writes only position and folder bytes of the first two. The design notes are in [docs/DESIGN.md](docs/DESIGN.md).

## Credits

The HOME file offsets follow [HomeMenuEditor3DS](https://github.com/mrissaoussama/HomeMenuEditor3DS). The system module layout and the way it is launched follow [Plug-n-play](https://github.com/zaksabeast/3ds-Plug-n-play). The app shares its build and safe write code with [hometidy-3ds](https://github.com/orenatobr/hometidy-3ds).

Released under the [MIT license](LICENSE).
