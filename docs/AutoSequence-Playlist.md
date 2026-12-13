# FD-502 Drive 3 AutoSequence — user help

**Applies to the published VCC-EDB 2.1.9.39 release (December 12, 2026).** Both native x86 and x64 packages support the same playlist interface.

## Add software from an entire directory

1. Open **FD-502 Drive 3 AutoSequence → Playlist / Settings** in VCC-EDB. FD-502 must be loaded.
2. Leave **Include subdirs** unchecked for only the selected folder, or check it to include nested folders.
3. Click **Add Directory...** and choose the directory containing your DSK files.
4. Review the import summary and the newly appended entries. Use Remove, Up or Down if necessary.
5. Click **Save** to apply the edited playlist, or **Cancel** to discard the edits.

Use **Add File...** to add an individual DSK, just as in earlier releases. The import adds paths to existing disk images; it does not copy, move, create or modify the DSK files.

## Import behavior

| Rule | Behavior |
| --- | --- |
| File filter | Regular files with a .dsk extension, case-insensitive |
| Subdirectories | Optional; unchecked by default |
| Directory links | Recursive traversal avoids directory junctions and symlinks |
| Ordering | New batch sorted case-insensitively by full path; existing order retained |
| Duplicates | Normalized absolute paths and file identity, including aliases to the same image; separate image files are distinct. |
| Capacity | 255 total entries; only the available number of entries is appended |
| Unsupported paths | Paths too long for the existing MAX_PATH buffers or not representable in the existing narrow path encoding are excluded |
| Scan failure | An enumeration error cancels the batch before insertion; previously edited entries remain |
| Persistence | Save stores the edited list using the existing INI format |
| Rescanning | One-time scan, not a watched folder; re-import to add newly placed disks |

### Example

A software directory contains:

```text
StarBridge/
  ENGINEERING.DSK
  STARBRIDGE.DSK
  animation/
    FLYBY00.DSK
    FLYBY01.DSK
    WARP00.DSK
```

With **Include subdirs** unchecked, only the two root-level disks are added. With it checked, all five are discovered. If the two root files are already on the playlist, importing again with recursion enabled adds only the three new animation files. Existing entries stay in their current order.

The summary shows the total DSK files found, number added, duplicates skipped, files excluded by the 255-entry limit, and unsupported or too-long paths. No image is mounted merely because it was discovered. Imported paths are not a guarantee of valid disk geometry or unique volume labels; validation occurs when media is mounted. Normal EDB volume selection still applies.

## Programmatic selection and existing controls

The default AutoSequence base address is `&H7F00` and remains configurable in the dialog. **Wrap after last entry** controls sequential wraparound. The guest protocol is unchanged:

- `POKE &H7F00,0` requests the next entry.
- `POKE &H7F00,n` for a valid index 1–255 requests that numbered entry.
- A write to base+1 requests the previous entry.
- Requests are processed through the existing safe disk-switch mechanism.

**For EDB software, use `CD` (volume name) or its programmatic equivalent to select required media. Do not hardcode playlist indices or assume relative ordering of content disks**. _`SEQ` is available when explicitly sequential or indexed navigation is needed._ Folder import does not change either command or the extended AutoSequence status interface. 

**Use unique volume labels for software packs.**

## Troubleshooting

- **No disks found:** Verify the extension is .dsk and enable subdirectory scanning if the images are nested.
- **Duplicates skipped:** This is expected when importing a folder again. The original entries remain.
- **Playlist full:** Remove unused entries or import a smaller collection; the existing one-byte protocol supports 255 entries.
- **Cannot scan directory:** Check read permissions and access to nested folders; retry after correcting the problem.
- **Disk moved or renamed:** The saved playlist contains paths, not copies of the files. Remove stale entries and import the new location.
- **Changes not retained:** Click Save, not Cancel. The existing application-local Vcc.ini stores the playlist under [FD-502 AutoSequence].
- **Wrong disk selected in a program:** Use the actual disk volume name with EDB CD rather than relying on the order produced by scanning.

## Downloads and verification

- [Official releases](https://github.com/neuroviewalex/VCC-EDB/releases)
- [Baseline history and SHA-256 checksums](../BASELINE_HISTORY.md)
- [README](../README.md)

The native import and FD502/MPI regression tests are part of the dual-architecture release gate. A saved playlist can contain missing slots; their indices are preserved and an unavailable selection is reported without replacing valid mounted media. Startup can seed an empty drive 3 from accessible entries. The [successful dual-architecture qualification](https://github.com/neuroviewalex/VCC-EDB/actions/runs/49056627548) passed native directory import, FD502/MPI, named-volume selection and repeated CD 0 cache restoration on both Windows architectures. Use the logs for the scope of verification.
