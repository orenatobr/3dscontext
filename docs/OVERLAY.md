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

## What exists now (0.4.0)

`launch = overlay` is the default. Y alone on HOME (nothing loaded), or **L + R + Y** anywhere, does this:

1. freeze, wait for the GPU to be idle, read the framebuffer registers;
2. write both screens as they are to `sd:/3ds/3dscontext/shot/<seconds>-bottom.bin` and `-top.bin`, with the registers in `<seconds>.txt`;
3. draw a test panel over the bottom screen (it prints the format and stride it found);
4. wait for **B** or **Y** (at most 30 seconds), then for every key to be released, so HOME does not see the press that closed the panel;
5. put the pixels back and thaw.

Every step goes to `daemon.log`. It is a test panel, not the menu: it does not know which icon the cursor is on yet.

To read the screenshots on a computer: `python3 tools/fb_to_png.py shot/<seconds>` writes `-bottom.png` and `-top.png`.

## If the screen stays frozen

The service thaws on every path it controls, and gives up after 30 seconds. If it crashes while HOME is frozen, nothing thaws: hold the power button until the console turns off, then start it again. Tell me: the crash dump in `sd:/luma/dumps/arm11/` says where (`tools/decode_crash.py`).

Do not open Rosalina's own menu (L + Down + Select) while the overlay is up: both toggle the same freeze.

## What is left

1. **Which icon is under the cursor.** The screenshots show how HOME draws its grid and cursor. With them the cell can be found from the pixels, and the title from the layout, or from HOME's memory (`docs/PROBE.md`). Both are checked offline, against real screenshots, before they are trusted.
2. **Draw the real menu.** The screens and their keys are done and tested: `source/core/ovmenu.c` (list of what HOME shows, the menu of a title, the folder to move to, the uninstall confirmation, messages), drawn with `fb`. What is left is the glue in the service: read the HOME layout and the names, feed the keys, run the actions it asks for, and draw the result. The menu starts as a list of HOME's titles, so it works before the cursor is found; the cursor only preselects the title and later anchors the popup at the icon.
3. **Do the actions from the service**: the same code the app uses for AM and for the HOME layout. The service's exheader needs `am:net` and the HOME extdata and system save, which differ per region.
4. **Fail closed.** Everything above depends on HOME's version. If it does not match, the service falls back to the app (`launch = reboot`).
