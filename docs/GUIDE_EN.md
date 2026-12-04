# QuickOverlay · user guide

QuickOverlay brings data-driven titles into OBS Studio: lower thirds, names, next-up cards, questions, banners and logos. You prepare a **rundown**, choose the look with **templates** and **themes**, and on air you use **TAKE**, **Continue** and **Clear**. Everything is built from native OBS sources: no browser source, no external app, no connection needed.

QuickOverlay is free and open source (GPL-2.0-or-later). Optional support at [yearnorth.com](https://yearnorth.com/en/quick-overlay#get-plugin) or [Buy Me a Coffee](https://buymeacoffee.com/yearnorth).

## 1. Requirements

- OBS Studio **33.0.1**.
- macOS 13 or later on **Apple Silicon**, with arm64 OBS.
- Windows 10/11 **x64**, or Windows on ARM with native ARM64 OBS (`Windows-arm64` package) or with x64 OBS under emulation (`Windows-x64` package).

## 2. Install and update

Close OBS before installing or updating.

**macOS**: extract `QuickOverlay-<version>-macOS-arm64.zip` and copy `quick-overlay.plugin` into `~/Library/Application Support/obs-studio/plugins/` (in Finder: Go → Go to Folder…). The package is not notarized by Apple: if macOS blocks it, choose **Open Anyway** in **System Settings → Privacy & Security**, or in Terminal run `xattr -cr ~/Library/Application\ Support/obs-studio/plugins/quick-overlay.plugin`.

**Windows**: extract the zip and copy the `quick-overlay` folder into `C:\ProgramData\obs-studio\plugins\`. The file `C:\ProgramData\obs-studio\plugins\quick-overlay\bin\64bit\quick-overlay.dll` must exist. With portable OBS use the `plugins` folder in the OBS root.

To update, replace the plugin with the new version. Rundown, templates and themes are saved in the scene collection and stay.

Restart OBS: the panel is in **Docks → QuickOverlay**. The **i** button shows the version.

## 3. Your first title in two minutes

1. In the scene that needs titles, add the **QuickOverlay** source (Sources → + → QuickOverlay). Put it above the other sources: it is as large as the canvas and transparent where there is no graphic.
2. In the panel open the **Rundown** (list icon). Add a row with **+** and type a Name and a Role.
3. Close or move the Rundown. In the panel the row is selected with an orange dot: it is **ready**.
4. Press **TAKE**: the title comes in with the OBS transition and the dot turns red (**on air**). The selection moves to the next row.
5. Press **Clear** to take it out.

## 4. The panel: going on air

![The QuickOverlay panel: a title on air (red), the next one ready (orange) and the TAKE row with the auto out](images/quickoverlay-panel.png)

The panel stays open for the whole show.
- **Top left**: **Previous** and **Next** choose the next TAKE.
- **Top centre**: the step on air and its time. «1/3 » 6.5 s» means step 1 of 3, the next one in 6.5 seconds; «6.5 s» alone is the time left before the exit.
- **Top right**: About, Rundown, Editor.
- **The list** is the rundown: red dot on what is on air, orange on what is ready. Drag to reorder during the show; double click opens the row in the Rundown.
- **At the bottom**, putting on air, from the left:
  - **the transition** the next title will come in with: "Follow Program" or one of OBS's transitions (section 10);
  - **TAKE** puts the selected row on air and moves to the next;
  - **Continue** goes to the next step; after the last one the graphic goes out;
  - **Clear** takes the graphic out.
- **Under TAKE** a thin red bar follows the transition under way.

**TAKE on the title on air.** If you select the title already on air and have changed its style, theme, texts or steps in the meantime, TAKE **updates** it with a transition, staying at its step. The step time starts again only if you changed the duration or the steps. When there is nothing to put on air or to update, TAKE is off.

## 5. The Rundown: what and when

The Rundown is a window that stays above OBS. It is a table with one row per title:

![The Rundown: style, theme and text of every title](images/quickoverlay-rundown.png)

- the **number**: drag it to reorder;
- a **selection box**;
- **Style** (the template) and **Theme**, as drop-downs, for each row. New rows take those of the row above;
- one column per field: Name, Role, Time, Title…

**Multiple selection.** Tick several rows: a style, theme or text given to a selected row goes to every selected row. The box in the column title selects every row, or none when they all are.

**Rows and columns.** The bar at the top has: import and sources | add and remove rows | add and remove columns. Right click on a row: insert, duplicate, remove. Right click on a column title: rename (the name changes in the templates' `{fields}` too) or remove. A column used by a template cannot be removed: QuickOverlay tells you which templates use it. Removing rows or columns always asks for confirmation.

**Grey cells**: that row's style does not use that field.

## 6. Importing lists

**Import…** reads:

- **CSV** with comma, semicolon (Excel in many European languages) or tab, recognised by itself; quotes, line breaks inside a field and BOM are handled;
- **Excel** (`.xlsx`): if the workbook has several sheets, QuickOverlay asks which one;
- a **Google Sheets link**, shared with "Anyone with the link" (Viewer) or published to the web (File → Share → Publish to the web), or the link of a CSV file on the web.

Imported rows go to the end of the rundown. A template field the list doesn't have takes the column in the same position: a CSV with "Name;Role" fills `{name}` and `{role}`.

**Corrections.** On a row from a file or a sheet, a cell changed by hand is a **correction**: it shows in orange italics and stays when the source is read again. Right click to go back to the source's value.

**Sources…** reads one source or all of them again, chooses whether the first row is a header and removes a source with its rows. Reading again adds only the new rows at the end; a row removed from the rundown doesn't come back. Reading the same file again keeps rows linked, so the rundown doesn't fall apart.

## 7. The Editor: look and timing

The Editor (layers icon) is not modal: keep it open next to the panel during the show, and TAKE, Continue, Clear and the hotkeys keep working.

![The template Editor, with layers and preview](images/quickoverlay-editor.png)

**Templates.** Choose, create (a copy of the chosen template or of a preset) or delete a template. For each template: name, number of steps, time of each step, layers. The preset templates are Lower third, Lower third (compact), Next up, Audience question, Banner, Full screen title and Corner logo.

**Layers.** Text, colour or image, in order (the first is in front of all). For the chosen layer the Editor shows only its options:

- **text**: the text with `{fields}`, colour, font (the theme's or your own), bold, italic, opacity. Type `{{` and `}}` for braces. A text too long for its box is shrunk, never enlarged;
- **colour**: colour, rounded corners, opacity;
- **image**: a file or the theme logo, rounded corners, opacity.

For all of them: position, size and the steps in which the layer is visible ("from step… to…").

**Preview.** It is drawn by OBS with the same code used on air, on a grey background to show transparency. It shows what is ready for TAKE, or a row you choose, or the field names, at a chosen step. Click to choose a layer, drag to move it, use the bottom right corner to resize it, arrows for 1 pixel (Shift: 10).

Every change applies at once to what is in preview; what is on air changes at the next TAKE. **Undo changes** puts templates and themes back as they were when the Editor was opened.

## 8. Themes

A theme has four colours (primary, secondary, text, background), a font for titles and one for body text, and a logo. A layer using a theme colour or font changes when the row's theme changes. The preset themes are Dark, Light, Congress, Corporate, Elegant and High contrast. In the Rundown the theme is chosen for each row, many rows at once too.

The QuickOverlay source has a theme too, in its properties (double click): **Follow Rundown** (default) shows each row's theme; a theme chosen here is for this source, whatever title goes on air. So the same title, with one TAKE, can have the client's colours in the stream and the venue's on the LED wall. Edits to that theme apply from the next title. If the theme is deleted, the source goes back to each row's theme.

## 9. Steps and auto out

A title can have several steps: for example the name at step 1, name and role at step 2. Each layer says in which steps it is visible; Continue shows or hides layers with a fade.

Each step has its own **time**: when it runs out the next step shows, and after the last one the graphic goes out by itself. "By hand" means the step stays until you press Continue or Clear. Continue restarts the time of the new step; Clear cancels it. Changing times or steps in the Editor applies at once to the title on air too.

## 10. Transitions, FlyingLayers and EasyMatrix

The transition between titles is chosen in the list left of TAKE.

- **Follow Program**, at first: QuickOverlay uses Program's transition, the one chosen in OBS's transitions, and follows it if you choose another.
- **One of OBS's transitions** (Fade, Cut, FlyingLayers…): titles always come in with it, whatever Program's transition is. For example the scene on a cut and the lower third with a fade. It is saved with the scene collection; if you delete it in OBS, QuickOverlay goes back to Follow Program.
- **The duration is OBS's** and is changed in OBS's transitions: the same for QuickOverlay, EasyMatrix and Program.

QuickOverlay uses a private copy of the transition, with its settings: if you change them in OBS, the copy follows. If a transition cannot be copied, it uses a Fade.

With **FlyingLayers**, layers that don't change from one title to the next (the band, the logo) stay still and only the text changes.

With **EasyMatrix**, titles go only to the outputs whose scene contains the QuickOverlay source: for example to the stream and the control room monitors, but not to the LED wall. QuickOverlay is already ready for an EasyMatrix preset to prepare a title and for its TAKE to put it on air with the outputs; it needs a version of EasyMatrix that uses this.

## 11. Hotkeys

In **Settings → Hotkeys** you find "QuickOverlay: TAKE", "Continue", "Clear", "next item" and "previous item". They are saved with the scene collection.

**Remote control (obs-websocket).** Bitfocus Companion, a script or a control panel can drive QuickOverlay through **obs-websocket**, which comes with OBS (Tools → WebSocket Server Settings): prepare a title, TAKE, Continue, Clear, next item, and read the rundown and what is ready and on air. The requests and the event are in [INTEGRATION.md](INTEGRATION.md). **Whoever has the obs-websocket password can put titles on air**: keep the password, and use obs-websocket on a trusted network only. With the WebSocket server off nothing reaches QuickOverlay from outside.

## 12. Where your data is

Rundown, templates, themes and lists are saved **in the OBS scene collection**, one second after the last change. To back them up, export the collection (Scene Collection → Export). Shapes with rounded corners are images generated in `plugin_config/quick-overlay/shapes` in the OBS configuration folder: they can be deleted and are made again. Layer images stay where they are: if you move the collection to another computer, copy those files too.

The channel's actions are written in the OBS log with the `[quick-overlay]` prefix.

## 13. Uninstall

Close OBS and delete `quick-overlay.plugin` (macOS) or the `quick-overlay` folder in `plugins` (Windows). The data stays in the scene collection and comes back if you install the plugin again.

## 14. Limits of version 1.2.0

- One title channel: sources with different themes show the same titles.
- Edits to a theme chosen in a source's properties apply from the next title.
- QR codes are not available yet.
- No phone control of its own: use the panel, the hotkeys or a remote control through obs-websocket (section 11).
- Texts use the OBS text sources: FreeType on macOS, GDI+ on Windows; the same font can look slightly different on the two systems.
- Excel only as `.xlsx`; Google Sheets only with a shared or published link.

## 15. Support

Write to info@yearnorth.com, attaching the OBS log (Help → Log Files → Upload Current Log File) and the QuickOverlay version.
