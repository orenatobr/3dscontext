# Finding the icon under HOME's cursor

Today Y opens the app and you pick the title again, because nothing public says which icon HOME's cursor is on ([issue 3](https://github.com/orenatobr/3ds-contextmenu/issues/3)). HOME keeps it in its own memory. This is how to find where, on your console, without any reverse engineering tool but the service itself.

The released service does **not** have this feature and does not ask for debug rights. There is a separate diagnostic build of it.

## Steps

1. Build it (or take it from the release): `make -f Makefile.daemon probe`, then `./scripts/build-daemon.sh`. That writes `out/0004013000F7E502-probe.cxi`.
2. On the SD card, keep the normal service out of the way (copy `sd:/luma/sysmodules/0004013000F7E502.cxi` somewhere else) and put the probe there **with the normal name** `0004013000F7E502.cxi`. Restart the console.
3. On HOME, with no game loaded, move the cursor to an icon near the top left. Press **L + R + Y together**. Wait about ten seconds. `daemon.log` gets a line like `probe dump rc=0x00000000 bytes=... file=.../probe/<time>.bin`.
4. Move the cursor to an icon far from the first (another page), and press **L + R + Y** again.
5. Copy both files from `sd:/3ds/3dscontext/probe/` and your `SaveData.dat` (from a backup folder, or with a save manager) to a computer, and run:

```sh
python3 tools/probe_diff.py first.bin second.bin --savedata SaveData.dat
```

It lists the words that hold a small number in both dumps and differ between them (the selected index is one), and where each sits relative to HOME's title table in memory. A single candidate that also changes by a steady amount for each icon you try is the cursor. Send the output; with it the service can be taught to read that word.

6. Put the normal service back and restart.

## What to expect and what can go wrong

- The dump is the writable data and heap of the HOME process, up to 40 MiB, read through the kernel's debug calls. The process keeps running, so the two dumps are not frozen snapshots; that is why the tool only trusts words that differ and hold small numbers.
- `rc=0x00000000` with a size of several megabytes is a good dump. `rc=0xFFFFFFFF` means HOME was not found, `rc=0xFFFFFFFD` the file could not be made, and any other value is the error of the debug call (the console refused). Send the line.
- Attaching a debugger to HOME can make it stop or restart. Nothing is written to HOME's memory. Hold the power button if it hangs.
- The cursor may not be one small integer (it can be a pointer to the selected cell). If the tool finds nothing, the dumps are still useful: send them.
