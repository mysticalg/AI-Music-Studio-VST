# Personal pad library

Each of the 23 pads can select a private sample independently. Choose **Browse**
for the pad, narrow the list by pack or title and select a row to audition and
assign it. Close the browser with **Done** or Escape. **Use kit sound** puts
that pad back on the selected factory kit. The library is optional.

## Try the four Orbit kicks

The studio downloads include Clean glide, Short pulse, Dark matter and Hard
edge under `examples/Orbit/Kicks`. Each is an original 24-bit electronic kick.
The sounds are optional. They never replace a factory kit. Run the importer
on `examples` in the instructions below, restart Mutagen and select **Orbit**
in the browser on a kick pad. The [generator](../scripts/generate_orbit_kicks.py)
can recreate the WAVs with NumPy and SciPy.

## Import from a Windows folder

Use Python 3.12 or later. A typical first import from a folder of sample packs
looks like this in PowerShell from the installed program folder, the extracted
portable folder or the plug-in repository.

```powershell
$library = Join-Path $env:LOCALAPPDATA 'Mutagen Music Studio\Pad Library'
python -B .\scripts\import_pad_library.py 'D:\My samples' --output $library
```

To try Orbit, substitute `.\examples` for `D:\My samples`.

## Import on macOS and Linux

Use Python 3.12 or later. Run these commands in Terminal, replacing the
example source folder with your own if desired. With the portable Linux
build, set `studio` to the extracted Mutagen directory instead. The sample
library stays in your home directory. If you set `MUTAGEN_PAD_LIBRARY`,
also set it when launching the application.

```sh
case "$(uname -s)" in
  Darwin)
    studio="/Applications/Mutagen.app/Contents/Resources"
    library="$HOME/Library/Mutagen Music Studio/Pad Library" ;;
  Linux)
    studio="/opt/mutagen"
    library="${XDG_CONFIG_HOME:-$HOME/.config}/Mutagen Music Studio/Pad Library" ;;
esac
python3 -B "$studio/scripts/import_pad_library.py" "$studio/examples" --output "$library"
```

## Choosing packs

Repeat `--pack 'Folder name'` to restrict the import to named subfolders
directly under the source. The destination must be separate from the source.
The importer reads typical drum folder and file names, skips known loop
folders, and copies matching short WAVs. It accepts uncompressed mono and
stereo PCM or 32-bit float, 8–192 kHz, from 4 ms through 10 seconds, up to
12 MiB per file. Check the printed counts as folder names vary across packs.

The original files stay in place. Each distinct file is stored once under
`Audio` by its SHA-256 digest. A sound may be available from more than one
pad. Importing again adds new sounds after the existing slots. It can also
repair a missing or damaged cached file if the source is still available.
Use one importer at a time. Restart the host after adding sounds.

## Moving projects

Back up **index.tsv and the Audio folder together**. To use the same projects
on another machine, copy the private library as a unit before opening them.
If a different collection is already installed on the other machine, keep it
separate. Set `MUTAGEN_PAD_LIBRARY` for the host process to select the location
of the intended collection, then start the host in that environment.

Each pad has a `Library` parameter. Value 0 uses the kit. Slots 1 through
4095 refer to the corresponding row for that pad in the index. Mutagen CLI
parameter values use 0 through 100, so the value for a slot is
`slot * 100 / 4095`. The project stores the slot. Reordering, deleting or
regenerating the index can change the sound used in older projects. Preserve
the original assignments when restoring a backup.

The pad browser uses a shared catalogue and loads the selected files on demand.
Bundled kits and the private library remain separate. Keep samples and the
private index out of release packages and source control.

## Regression checks

```powershell
python -B .\scripts\test_pad_library.py
```
