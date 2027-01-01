# Design notes

## The request and what is possible

The request: a Luma plugin that adds a context menu when you press Y on a HOME icon, running from boot, with uninstall (the right way for a forwarder, a CIA or anything else) and move to folder.

**A `.3gx` plugin cannot do it.** The plugin loader in Luma3DS decides per process:

```c
// sysmodules/loader/source/loader.c
if (!res && ((u32)((titleId >> 0x20) & 0xFFFFFFEDULL) == 0x00040000)) { ... PLGLDR_LoadPlugin(processID, isHomebrew); }
```

`0xED` clears the bits `0x02` and `0x10`, so `0x00040000` (application), `0x00040002` (demo) and `0x00040010` (system application) pass. HOME is `0x00040030`, which masks to `0x00040020` and never loads a plugin. The other ways into HOME are a `code.ips` patch of its binary, a fork of Luma, or a process that reads HOME's memory. All of them depend on the region and the firmware and cannot be tested without the console, and none is a "plugin".

**What was built instead** runs all the time and opens the menu from HOME with one key:

```
 boot ──autoboot──▶ 3dscontext-boot.3dsx ──ns:s──▶ 3dscontextd (system module, always on)
                                                       │ reads the pad register every 33 ms
                       Y alone, no game loaded         ▼
 HOME ────────────────────────────────────────▶ NS: launch or reboot into 3dscontext (CIA)
                                                       │ shows the layout, Y on a title
                                                       ▼
                                        uninstall (AM)  /  move (HOME save files)
```

## Decisions

**The service does not know which icon HOME's cursor is on.** HOME keeps that in its own memory, in a layout that differs per firmware. Reading it would be the fragile part of the whole project. The app shows the same grid and folders, so choosing the icon again costs a couple of D-pad presses, and nothing breaks when Nintendo updates HOME.

**The pad is read from its register, not through the `hid` service.** Plug-n-play, which runs on hardware, does the same: the exheader maps `0x1EC00000-0x1ECFFFFF` and the service reads `0x1EC46000`, where a cleared bit is a pressed key. It removes a service session, a shared memory block and the code that sets them up, none of which a system module needs to get a button.

**"No game loaded" is the gate, not "HOME is on screen".** The service reads the memory used in the application region (`osGetMemRegionUsed`). With no application loaded (a suspended game still holds its memory) Y belongs to HOME. This keeps Y working in every game. It needs no APT session, which a system module cannot hold. It also fires in System Settings and the like, because those are applets; the cost is a menu that opens on a Y press there. The threshold is a guess (4 MiB) and is logged on every Y press, and `app_mem_limit` in `config.ini` overrides it.

**Y alone.** `Y` with any other button held is ignored, and a press that began while a game was closing does not count, so the menu never opens by surprise. After it fires there is a 4 second cooldown, enough for the app to come up.

**How the app opens.** `launch = reboot` (the default) asks NS to reboot the console straight into the app. It takes about ten seconds, but the console starts with HOME not running, so a layout change is already in place when HOME starts. `launch = ns` starts the app over HOME without a reboot, and falls back to a reboot when NS refuses. It is instant, and it is the unproven one: an application started without the applet manager's handshake may not get the screen. That is why it is opt-in.

**Uninstall never touches the layout.** HOME notices a missing title and drops its icon. The app hides the title for the rest of its session.

**The ticket.** A purchased title's ticket is what allows a re-download, so it is kept unless you say so. A forwarder has no such right (the ticket is made by a tool), so it goes by default.

**Save data is not removed.** A reinstall picks up where you were. DSiWare is the exception because its save lives inside the title.

**Updates and add-on content** are removed with the game: an update is `0x0004000E` with the game's low id, add-on content `0x0004008C` with the game's unique id. They are useless without it and take space.

**The ROM a forwarder points to** is deleted only when you switch that on, only when the path passes `rom_path_clean` (an allowlist of ROM folders, component by component, see the function), and only when the file exists. The text comes from inside a CIA, so it is treated as untrusted input that is shown before anything is deleted.

**An emptied folder is removed.** HOME does the same when the last title leaves. Leaving an empty folder behind is a state HOME itself never writes.

**The heartbeat knows about reboots.** The status file outlives a restart. A heartbeat counts only if it is newer than this boot (`uptime`), otherwise a quick reboot would make the launcher think the service was still running and never start it.

## Reuse

`smdh`, `store`, `fsio`, `region` and `ui` come from [hometidy-3ds](https://github.com/orenatobr/hometidy-3ds) (same author, MIT), trimmed to what this project needs. The lessons it learned are kept: big buffers are `static` (the 3DS main thread stack is small, and the build fails above 8 KiB per frame), archives are open only while reading or writing, HOME is locked after a write, and the UI is in English only.

## Open items

- Everything that talks to the system is untested on a console. The checklist is in [HARDWARE-TEST.md](HARDWARE-TEST.md).
- DSiWare may not appear in `AM_GetTitleList(NAND)` on every firmware. If it does not, the screen says the title is not installed and nothing is removed.
- The 60 titles per folder limit is HOME's, taken from the file format (60 folders, the largest folder on the reference console holds 42).
- Reading the cursor of HOME would make Y act on the icon under it. It needs the address of that value in HOME's memory on each firmware. The diagnostic build in [PROBE.md](PROBE.md) dumps HOME's memory so it can be found offline. It is a separate `.cxi` because it needs debug system calls and the force debug flag, which the released service does not ask for.
- After a move the app keeps `restart_pending` and leaving restarts the console, because HOME writes its own copy of the layout back when it resumes.
