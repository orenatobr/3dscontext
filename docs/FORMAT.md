# Files 3dscontext reads and writes

All numbers are little endian. Offsets for the layout files follow [HomeMenuEditor3DS](https://github.com/mrissaoussama/HomeMenuEditor3DS) and are the same ones [hometidy-3ds](https://github.com/orenatobr/hometidy-3ds) uses.

## Where the files live

| Region | SD extdata | System save (NAND) |
| --- | --- | --- |
| JPN | `0x82` | `0x00020082` |
| USA | `0x8F` | `0x0002008F` |
| EUR, AUS | `0x98` | `0x00020098` |
| CHN | `0xA1` | `0x000200A1` |
| KOR | `0xA9` | `0x000200A9` |
| TWN | `0xB1` | `0x000200B1` |

| File | Archive | Size | Used for |
| --- | --- | --- | --- |
| `Launcher.dat` | system save | 9560 | layout of system titles, folders and their names (read and written) |
| `SaveData.dat` | extdata | 11680 | layout of the games (read and written) |
| `Cache.dat` | extdata | 360 x 16 | which title each icon block belongs to (read) |
| `CacheD.dat` | extdata | 360 x 0x36C0 | the SMDH of each title: names and icons (read) |

The app opens each archive only while it reads or writes, and closes it right after. HOME can't open its own saves while another process holds them.

## Layout files

360 title slots plus 60 folders.

| | `Launcher.dat` | `SaveData.dat` |
| --- | --- | --- |
| cell of the game card (u16) | `0x02` | |
| title ids (u64 x 360) | `0x008` | `0x008` |
| positions (s16 x 360) | `0xD9A` | `0xCB0` |
| folder index (s8 x 360) | `0x106A` | `0xF80` |
| folder positions (s16 x 60) | `0x11DC` | |
| folder names (UTF-16, `0x22` bytes x 60) | `0x1560` | |

An empty title slot has the id `0xFFFFFFFFFFFFFFFF`. A position of `-1` means unused, and a folder index of `-1` means the title is at the top level. A folder exists when its position is not `-1` and its name is not empty.

The rules the layout has to keep, and `hl_valid` checks before and after every edit:

- a top level cell holds one title or one folder;
- a title's folder index is `-1` or an existing folder;
- inside a folder the slots are `0..n-1`, each used once, counting the titles of both files.

## What a move writes

`hl_move` changes, and nothing else:

- the folder index and position of the moved title (in whichever file holds it);
- the position of the titles that follow it in the folder it left, one slot down;
- when the folder it left is empty now, that folder's position (`-1`) and its name (zeroed).

It writes the smallest span of bytes that differs, `SaveData.dat` first and `Launcher.dat` last (this one must commit), reads both files back, and puts the original bytes back if anything differs.

A title going to the top level takes the first free cell from 0, never the cell of the game card. A title going into a folder goes last. A folder holds at most 60 titles.

## Title ids

| High word | Kind | Here |
| --- | --- | --- |
| `0x00040000` | application (eShop, virtual console, homebrew, forwarders) | removable |
| `0x00040002` | demo | removable |
| `0x00048004` | DSiWare (NAND) | removable, except `0x0004800453524C41` ("SRLA", the DS cartridge icon) |
| `0x00040010`, `0x00040030`, `0x00040130`, `0x00040138`, `0x00048005`, others | system | refused |
| `0x0004000E` | update | removed with its game (same low word) |
| `0x0004008C` | add-on content | removed with its game (same unique id, the low word without its last byte) |

The project's own ids are `0x000400000F7E5100` (the app) and `0x0004013000F7E502` (the service). Neither appears in the layout of the console the tests were taken from.

## NDS forwarders

An ntr-forwarder style CIA has product code `CTR-H-…` and one RomFS file, `/path.txt`, holding the ROM path with no line break, for example `sd:/roms/nds/Chrono Trigger (Europe) (En,Fr).nds`. All 42 forwarders on the console this was written for follow it. See `rom_path_clean` for what is accepted as a path to delete.

## Exheader rights

`meta/app.rsf.in` is filled in per region by `scripts/build-cia.sh`. It declares the region's extdata as the app's own extdata so it can be written, the region's system save, and the file system access bits of the HOME Menu and system tools. It lists `am:net` (titles), `ns:s` (start the service), `ptm:sysm` (restart) and `hid:USER`. `meta/daemon.rsf.in` is filled in per region by `scripts/build-daemon.sh`. It gives the service the same HOME saves and file system bits as the app, plus `fs:USER`, `ns:s` (start the app), `am:net` (titles), `cfg:u` (the region) and `ptm:sysm` (restart), and maps the I/O range `0x1EC00000-0x1ECFFFFF` so it can read the pad register `0x1EC46000` directly, as Plug-n-play does (no `hid` service).
