# Design notes

## What it is

An app that lists what HOME shows and lets you uninstall a title or move it into a folder. It reads HOME's own save files for the layout and the icon cache for the names and icons, and AM for what is installed.

## What was tried before, and why it is gone

The request was a context menu on the HOME screen itself. That is not possible as a Luma plugin, and the alternative was removed after it froze a console. The facts, so nobody repeats it:

- **A `.3gx` plugin never loads into HOME.** `loader.c` loads a plugin only when `(titleId >> 32) & 0xFFFFFFED == 0x00040000`. HOME is `0x00040030`, which masks to `0x00040020`.
- **A background system module can read the pad, freeze HOME and draw on its framebuffer** (Luma maps all physical memory at `address | 1 << 31` for every process, and `KernelSetState(0x10000)` freezes every process that is not a system module). Releases 0.3 to 0.5 did this. On a console it started, read the pad and froze and restored HOME, but drawing over the bottom screen produced a glitch and a freeze. The cost of a wrong step is a console that has to be powered off with the button, so it was dropped.
- What the experiment left as knowledge: the bottom screen is RGB8 at physical `0x1848F000` with a stride of 720, a buffer in Luma's bit31 window cannot be passed to an IPC call (the kernel dies mapping it into `fs`, which crashed that process), and a system module that copies its skeleton from one that never ran inherits its bugs.

There is no API that says which icon HOME's cursor is on, so even a working overlay would have had to guess it.

## Decisions

**Uninstall never touches the layout.** HOME notices a missing title and drops its icon. The app hides the title for the rest of its session.

**The ticket.** A purchased title's ticket is what allows a re-download, so it is kept unless you say so. A forwarder has no such right (the ticket is made by a tool), so it goes by default.

**Save data is not removed.** A reinstall picks up where you were. DSiWare is the exception because its save lives inside the title.

**Updates and add-on content** are removed with the game: an update is `0x0004000E` with the game's low id, add-on content `0x0004008C` with the game's unique id. They are useless without it and take space.

**The ROM a forwarder points to** is deleted only when you switch that on, only when the path passes `rom_path_clean` (an allowlist of ROM folders, component by component), and only when the file exists. The text comes from inside a CIA, so it is treated as untrusted input that is shown before anything is deleted.

**An emptied folder is removed.** HOME does the same when the last title leaves. Leaving an empty folder behind is a state HOME itself never writes.

**A move ends in a restart.** HOME writes its own copy of the layout back when it resumes, so after a move the app restarts the console, and leaving the app afterwards restarts it too.

## Reuse

`smdh`, `store`, `fsio`, `region` and `ui` come from [hometidy-3ds](https://github.com/orenatobr/hometidy-3ds) (same author, MIT), trimmed to what this project needs. The lessons it learned are kept: big buffers are `static` (the 3DS main thread stack is small, and the build fails above 8 KiB per frame), archives are open only while reading or writing, HOME is locked after a write, and the UI is in English only.

## Open items

- The owner confirmed on a console that 0.6.0 works as wanted. What was tried per kind was not recorded; the checklist in [HARDWARE-TEST.md](HARDWARE-TEST.md) lists what to look at if a kind misbehaves.
- DSiWare may not appear in `AM_GetTitleList(NAND)` on every firmware. If it does not, the screen says the title is not installed and nothing is removed.
- The 60 titles per folder limit is HOME's, taken from the file format (60 folders, the largest folder on the reference console holds 42).
