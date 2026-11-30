# Claude skills for Gutter

## gutter-panels: make a .gut panel file with Claude

Give Claude a comic (CBZ, CBR, CB7 or CBT) and get back a `.gut` file that
Gutter's **Import Panels…** accepts. A script proposes the panels on every
page, Claude looks at each page and fixes the boxes and reading order
(including manga, right to left), and the script writes the file. Gutter
itself isn't needed.

The `.gut` file names the comic by a hash of its contents, so it only fits
the exact file you gave Claude. Use the same file in Gutter.

### Use it on claude.ai (or the Claude desktop app)

You need a plan with skills and code execution.

1. Turn on code execution: **Settings → Capabilities → Code execution and
   file creation**.
2. Make the skill's zip file. In a terminal, from the Gutter source folder:

   ```bash
   cd skills
   zip -r gutter-panels.zip gutter-panels
   ```

3. In Claude, open **Settings → Capabilities**, find **Skills**, choose
   **Upload skill** and pick `gutter-panels.zip`. Make sure it's switched on.
4. Start a new chat, attach your `.cbz`, and ask something like
   *"Make a Gutter panel file for this comic."* For manga, say so (Claude
   also reads it from ComicInfo.xml).
5. Claude checks the pages in batches and tells you how it's going. When it's
   done, download the `.gut` file it gives you.

Very large comics may be over the upload size limit. Use Claude Code on your
own computer for those (below).

### Use it in Claude Code

1. Install the skill for your user:

   ```bash
   mkdir -p ~/.claude/skills
   cp -r skills/gutter-panels ~/.claude/skills/
   ```

2. Make sure Python has Pillow and numpy. On Arch:

   ```bash
   sudo pacman -S python-pillow python-numpy
   ```

   For CBR files also install `libarchive` (it provides `bsdtar`; Gutter
   already depends on it).

3. Run `claude` in any folder and ask: *"Make a Gutter panel file for
   ~/Comics/Some Comic 001.cbz"*. The `.gut` file is written next to the
   work folder Claude makes; ask for it somewhere else if you prefer.

### Import the file into Gutter

1. Open the comic in Gutter.
2. Open the toolbar's overflow menu (**⋮**) and choose **Import Panels…**,
   then pick the `.gut` file. (Dragging the file onto the reader window works
   too.)
3. Press **P** for panel mode. Any page can still be fixed with **E**.

If Gutter says the file was made for a different copy, the comic you opened
isn't byte-for-byte the file Claude worked on.

### Running the script yourself

The script works without Claude too; Claude just does the checking by eye.

```bash
S=skills/gutter-panels/scripts/gutter_panels.py
python3 $S inspect Comic.cbz --work work
python3 $S detect --work work
python3 $S render --work work --sheet      # look at work/review/*.jpg
python3 $S set --work work 3 "0,0,1,0.5; 0,0.5,1,0.5" --snap
python3 $S write --work work -o Comic.gut
python3 $S verify Comic.gut Comic.cbz
```

`python3 $S --help` lists every command.
