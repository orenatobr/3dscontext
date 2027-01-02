# Hardware test

Nothing in the service or the system calls has run on a console yet. This is the shortest path to find out which part works. Each step says what you should see and where to look when you do not.

Have the console's FTP server open (ftpd) so the log can be read from a computer, and keep the SD card backed up.

## 0. The menu on HOME (0.5.0)

With `launch = overlay` (the default) the service draws the menu on HOME itself. To check only the drawing first, set `launch = panel` in `sd:/3ds/3dscontext/config.ini`: it draws a test panel and nothing else.

1. Copy the service for your region (`0004013000F7E502-EUR.cxi` for Europe) to `sd:/luma/sysmodules/` renamed to `0004013000F7E502.cxi`, open 3dscontext once so the service starts, leave with START.
2. On HOME, nothing suspended, press **Y** (or **L + R + Y** if Y does nothing).
3. The menu should cover the bottom screen: a list of what HOME shows, with your folders marked `+`. `B` or START closes it and HOME goes on as if nothing happened. (With `launch = panel` you get a small panel instead; **B** or **Y** closes it.)
4. Open a folder with **A**, press **B** to come back. On a title, **A** opens its menu. **Cancel** goes back.
5. **Move**: pick a title, Move to folder, choose one. The service writes the layout and restarts the console; HOME must then show the title in the folder. The backup is in `sd:/3ds/3dscontext/backup/`.
6. **Uninstall**: something you do not mind losing first. The confirmation says what goes. After it, the icon disappears from HOME.
7. Read `daemon.log`: `overlay open rc=0 ...` (the registers it found), `overlay screenshot saved`, `menu closed`, `overlay closed`. Send it, and the files in `sd:/3ds/3dscontext/shot/`.

If the screen stays frozen, hold the power button until the console turns off (see [OVERLAY.md](OVERLAY.md)) and send the crash dump from `sd:/luma/dumps/arm11/`.

## 1. Install

1. Install `3dscontext-<region>.cia` with FBI. Copy `0004013000F7E502.cxi` to `sd:/luma/sysmodules/`.
2. Open 3dscontext from HOME.

| You should see | If not |
| --- | --- |
| The HOME grid with icons and folders | "Could not open the HOME Menu saves": the CIA is for another region. The message names the region to install. |
| Top screen: *Background service: started* | *not installed*: the `.cxi` is not in `sd:/luma/sysmodules/`. *could not start*: the error code is in `daemon.log` (nothing is written if the service never ran) and on the screen. Luma's "Enable loading external FIRMs and modules" must be on. |

3. Look at `sd:/3ds/3dscontext/daemon.log`. It should say `service started` and a `config` line that ends with the application memory in use right now. **This number is the gate of the whole feature**: the service assumes HOME does not live in the application memory region, so with no game loaded it should be small (far below `app_mem_limit`). If it is large, Y can never fire and the check has to change. `daemon.status` holds `hb=<time>` and is rewritten every minute.

## 2. Y on HOME

1. Close the app (START), make sure no game is suspended, and press **Y** on HOME.
2. Read `daemon.log`:

```
Y pressed: held=0x800 app_mem=<bytes> idle=1
opening the app
launch reboot rc=0x00000000
```

| You see | Meaning |
| --- | --- |
| No `Y pressed` line | The service is not reading the pad, or is not running. Check `daemon.status` is recent. |
| `idle=0` with a small `app_mem` | `app_mem_limit` is too low for this console: set it above the logged number in `config.ini`. |
| `idle=0` with a large `app_mem` | A game is loaded. Close it from HOME first. |
| `launch reboot rc=` not zero | NS refused the reboot. Send the code. |
| The console reboots but the app does not open | Send the log. |

3. To try the instant path, set `launch = ns` in `config.ini`. `launch ns rc=0x...` in the log, then either the app opens over HOME or the console falls back to a reboot. If the screen goes black with `rc=0`, set `launch = reboot` again and power the console off.

## 3. Autoboot

`./scripts/autoboot.sh on 3dscontext-boot.3dsx`, then power off and on. `daemon.log` should show a new `service started` with a later time, and Y on HOME should work without opening the app first. `./scripts/autoboot.sh off` undoes it.

## 4. Move

1. In the app, open a folder's neighbour, select a title at the top level, press **Y**, **Move to folder**, choose a folder, **A**.
2. Choose **A: restart now**. After HOME is back, the title is in the folder. **B: later** keeps you in the app, and leaving it (START, or B at the top level) restarts the console then, so the change is never lost.
3. `sd:/3ds/3dscontext/backup/<date>/` holds the layout from before. Copy both files back with a save manager to undo.

## 5. Uninstall

Try one title of each kind you have, something you do not mind losing first.

| Kind | Check |
| --- | --- |
| Game or app CIA | It disappears from HOME. FBI's title list no longer shows it or its update. Its save data is still under *Data Management*. |
| NDS forwarder | The confirm screen shows `/roms/nds/...`. With **Y** switched on the ROM file is gone from the SD card; without, it stays. |
| DSiWare | If the screen says "not installed", the firmware does not list it in AM. Tell me. |
| System title | Refused with a message. |

Send back `daemon.log` and anything the app printed in an error box.
