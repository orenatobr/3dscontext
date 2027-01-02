# Hardware test

The app opened and listed the HOME layout on a console. What follows has not been confirmed there yet. Each step says what you should see and where to look when you do not. Keep the SD card backed up.

## 1. Install and open

1. Install `3dscontext-<region>.cia` with FBI (if you ran 0.3 to 0.5, first delete `sd:/luma/sysmodules/0004013000F7E502.cxi`).
2. Open 3dscontext from HOME.

| You should see | If not |
| --- | --- |
| The HOME grid with icons and folders | "Could not open the HOME Menu saves": the CIA is for another region. The message names the region to install. |
| The cursor moving with the D-pad, **A** opening a folder, **B** going back | Send what the screen says. |

## 2. Move

1. Select a title at the top level, press **Y**, **Move to folder**, choose a folder, **A**.
2. Choose **A: restart now**. After HOME is back, the title is in the folder. **B: later** keeps you in the app, and leaving it (START, or B at the top level) restarts the console then, so the change is never lost.
3. `sd:/3ds/3dscontext/backup/<date>/` holds the layout from before. Copy both files back with a save manager to undo.

## 3. Uninstall

Try one title of each kind you have, something you do not mind losing first.

| Kind | Check |
| --- | --- |
| Game or app CIA | It disappears from HOME. FBI's title list no longer shows it or its update. Its save data is still under *Data Management*. |
| NDS forwarder | The confirm screen shows `/roms/nds/...`. With **Y** switched on the ROM file is gone from the SD card; without, it stays. |
| DSiWare | If the screen says "not installed", the firmware does not list it in AM. Tell me. |
| System title | Refused with a message. |

If the console crashes, the dump is in `sd:/luma/dumps/arm11/`; `python3 tools/decode_crash.py <dump> 3dscontext.elf` says which process crashed and where. Send the screen text and the dump.
