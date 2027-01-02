# The menu on HOME itself

The request was a menu drawn on the HOME screen, over the icon. An app cannot do that. The background service can, the way Luma3DS's own Rosalina menu does. This page says how it works, what has been built and what is left.

## How it draws (read from the Luma3DS source)

| Need | What Luma gives a system module | Where |
| --- | --- | --- |
| See the screens | Every process sees all physical memory at `address \| 1 << 31`, uncached. The GPU registers (`0x10400568` and friends) and the framebuffers are plain addresses. | `k11_extension/source/main.c` (bit31 mapping), `rosalina/include/utils.h` (`PA_PTR`) |
| Stop HOME reacting | `svcKernelSetState(0x10000, 2 \| 1)` freezes the threads of every process that is not a system module (`title id high != 0x00040130`), and the GPU service. The service is a system module, so it keeps running. Calling it again thaws. | `k11_extension/source/synchronization.c` (`rosalinaThreadLockPredicate`) |
| Call those SVCs | Luma replaces the SVC handler and skips the exheader's SVC mask for every process. | `k11_extension/source/svcHandler.s` |
| Read the keys | The pad register `0x1EC46000`, independent of HOME. | proven on the console (first log) |

The framebuffer is column by column and turned 90 degrees: pixel (x, y) of a screen h pixels high is at `x * stride + (h - 1 - y) * bytes per pixel`. `source/core/fb.c` draws with that layout in RGBA8, RGB8, RGB565, RGB5A1 and RGBA4. It saves the rectangle it is about to cover and puts it back byte for byte, which the tests check for every format, also for a rectangle hanging off the edge.

The overlay draws straight into the buffer HOME has on screen, with HOME frozen, so HOME's own picture stays visible around the menu. Rosalina redirects the GPU to its own buffer instead and covers the whole bottom screen; drawing in place is what lets the menu sit on the icon.

## What exists now (0.5.0)

`launch = overlay` is the default. Y alone on HOME (nothing loaded), or **L + R + Y** anywhere, does this:

1. freeze, wait for the GPU to be idle, read the framebuffer registers and check them (`fb_range_ok`);
2. write both screens as they are to `sd:/3ds/3dscontext/shot/<seconds>-bottom.bin` and `-top.bin`, with the registers in `<seconds>.txt` (`shots = 0` turns this off);
3. save the bottom screen to `restore.bin`, so it can be put back without memory of its own;
4. read HOME's layout (`Launcher.dat`, `SaveData.dat`) and the names of the titles from its saves, and draw the menu (`source/core/ovmenu.c`):
   - **list**: what HOME shows, a folder at a time. D-pad and L/R move, A opens a folder or a title's menu, B goes back, START closes;
   - **title menu**: Move to folder, Uninstall, Cancel;
   - **Move to folder**: the folders you made in HOME, and the top level when you are inside one. The layout is saved to `backup/<date>/`, written, read back and undone on any failure, then the service asks for a restart **while HOME is still frozen**, so HOME never gets to write its old copy of the layout back. There is no "later";
   - **Uninstall**: the same kinds and rules as the app (`source/core/title.c`): CIA, forwarder with its optional ROM, DSiWare, system titles refused, save data kept, ticket kept unless asked;
5. after 90 seconds without a key the menu closes by itself, because HOME is frozen while it is up;
6. wait for every key to be released, put the screen back and thaw.

`launch = panel` keeps the earlier test panel (0.4.x), which only proves the drawing.

Every step goes to `daemon.log`. To read the screenshots on a computer: `python3 tools/fb_to_png.py shot/<seconds>` writes `-bottom.png` and `-top.png`.

## If the screen stays frozen

The service thaws on every path it controls, and gives up after 30 seconds. If it crashes while HOME is frozen, nothing thaws: hold the power button until the console turns off, then start it again. Tell me: the crash dump in `sd:/luma/dumps/arm11/` says where (`tools/decode_crash.py`).

Do not open Rosalina's own menu (L + Down + Select) while the overlay is up: both toggle the same freeze.

## What is left

1. **Which icon is under the cursor.** The menu starts from a list because nothing public says where HOME's cursor is. The screenshots show how HOME draws its grid and cursor, so the cell can be found from the pixels, and the title from the layout, or from HOME's memory (`docs/PROBE.md`). Both are checked offline, against real screenshots, before they are trusted. The cursor then preselects the title, and the menu can be anchored at the icon as a popup instead of a full list.
2. **Run it on a console.** None of the above has. The first things to check are in `docs/HARDWARE-TEST.md`.
3. **Fail closed.** The drawing depends on HOME's framebuffer and the menu on its save layout; a HOME that does not match should fall back to the app (`launch = reboot`).
