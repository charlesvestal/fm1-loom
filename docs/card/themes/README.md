# Custom LOOM-8 SD themes

Create `/themes/` at the root of the FAT32 volume, then copy `blue-hour.thm`
and `moss.thm` from this directory into it. Restart or remount. With playback
stopped, turn the normal **Theme** control in **Settings → Screen**:
`tape deck → blueprint → b/w → blue-hour → moss`.

No separate browser or selector to create. Theme names are filenames without
`.thm`, sorted case-insensitively after the built-ins. Use 1–24 ASCII letters,
digits, hyphens, or underscores. Hidden files and directories are ignored.
The palette takes effect after a short pause in scrolling. Invalid files do
not change the palette; turn again to pass them. Card reads and selection
writes are deferred or blocked during playback or sample streaming.

The device remembers the filename on the volume in a firmware-managed file
(`themes/selected.txt`). Use the usual SAVE behaviour for the preference to
use a stock or card theme at boot. Missing or invalid saved palettes fall back
to b/w without clearing the selection. The firmware does not cache a growing
list of filenames: stepping through very large directories can be slower.

Format v1: `LOOMTHEME1`, then 18 `#RRGGBB` colours in the order below, then
`tint` and `mid` as decimal integers from 0–16. Separate tokens with ASCII
spaces, tabs, LF or CRLF. The file must be at most 192 bytes.

```
bg panel panel2 line faint dim text now_m rec aux
T1 T2 T3 T4 T5 T6 T7 T8
tint mid
```

Before merging, test wrapping in both directions using both Theme controls,
quick turns followed by a pause, SAVE/reboot, inserting an earlier-sorting
file, deleting or renaming the selected file, a malformed palette, and empty,
missing, and read-only storage. Test both m-card and USB, and verify the
standard build still offers only its built-ins.
