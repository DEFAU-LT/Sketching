# Sketching

Draw on the pages of any book in Skyrim: brushes, layers, shapes, a stabilizer, mirror drawing, undo,
saved with your game. An add-on for **Dynamic Book Framework** (2.1, API v10 or later), with its own tab
in **Extended Book Menu** (optional: without it, drawing is turned on with a key).

## Using it

- Open a book, show Extended Book Menu (H) and pick the **Sketch** tab: drawing is on while the tab is
  open. Without Extended Book Menu, press **K** (the toggle key) with a book open.
- The left mouse button draws on the page under the cursor (also on a turned, tilted book). Pages turn
  with the keyboard (A / D, the arrows) while drawing is on: clicks are for drawing.
- The ring under the cursor shows the brush (or the eraser) size.

| Key | |
|---|---|
| B | brush |
| E | eraser (cuts strokes where it passes) |
| L | straight line (or hold Ctrl with the brush; Ctrl snaps to 15 degrees) |
| U | rectangle, again ellipse (Ctrl: square / circle) |
| F | shapes filled |
| I, or hold Alt | take a colour from the page |
| X | swap the two colours |
| [ ] or the mouse wheel | size ([ ] with Shift: opacity) |
| 1 - 9, 0 | opacity 10 - 100 % |
| M | mirror (left / right) |
| G | grid |
| N | new layer; , and . pick the layer under / over |
| Delete | clear the layer on this page (undo brings it back) |
| Ctrl+Z, Ctrl+Y / Ctrl+Shift+Z | undo, redo |
| K | drawing on / off |

Every key can be changed in game (SKSE Menu Framework > Sketching > Keys: click a key, press the new one; optional),
or in `Data/SKSE/Plugins/Sketching.ini` (DirectX scan codes). The Settings page there has the stabilizer, the eraser
size and the undo steps.

- A click on the colour in hand opens the colour picker (any colour); the second colour behind it swaps them.

## Reference pictures

Put PNG pictures in `Documents\My Games\Skyrim Special Edition\Sketching\References\` (the folder is made
on the first start). The **Reference picture** row of the panel shows them one by one on the page last under the
cursor, faintly, under the drawing: a guide to draw over, not part of the drawing (not saved; one per book, for as
long as the game runs). **L / R** moves it to the other page, the % button sets how strong it is, **x** removes it.
The pictures are copied to `Data/Textures/Sketching/References/` (the game loads pictures from Data only).

With Extended Book Menu, **T** makes the book see-through, to draw what is behind it.

## Layers

Layers belong to the book (all its pages share them), up to 8: shown / hidden, locked, opacity, moved up
and down. New strokes go on the active layer. Deleting a layer deletes its strokes on every page (undo
brings them back).

## Brushes

Brushes are text files in `Data/SKSE/Plugins/Sketching/Brushes/*.ini`, and in your own folder
`Documents\My Games\Skyrim Special Edition\Sketching\Brushes\` (new files there are seen at once, also
under Mod Organizer): one `[section]` per brush. **Reload** in the Sketch tab reads them again while the
game runs, so a brush can be tried, changed and tried again without restarting. The
shipped ones (pens, pencils, charcoal, markers, ink wash, leaves, grass, trees, rocks, stipple, sparkles,
mountains, waves, routes, footsteps, rope, hatching) show every setting; `00_Pens.ini` lists them all.

- **pen / marker**: one line, thinner when fast (`Thin`), tapering ends (`TaperStart`, `TaperEnd`)
- **pencil / charcoal**: several thin lines (`Strands`) that wander (`Jitter`), uneven ink (`Grain`)
- **stamp**: a shape repeated along the stroke (`Shape`: `M x y L x y Q cx cy x y Z` in a box from -0.5
  to 0.5), spaced, scattered, turned (`Spacing`, `Scatter`, `SizeJitter`, `AngleJitter`, `Follow`)
- **image**: a picture repeated along the stroke, tinted with the colour (white on transparent PNG)

### A picture as a brush, without any tool

Drop a PNG with a transparent background (the shape in any colour: it is drawn in your ink) into
`Documents\My Games\Skyrim Special Edition\Sketching\Brushes\` and press **Reload**: it is a brush,
named after the file. To set its spacing, scatter or turn, add an ini block there with `Image=<file>.png`.

### Photoshop / GIMP brushes

`tools/brushconvert.py` (Python 3 with Pillow) turns `.abr` (Photoshop, sampled brushes), `.gbr` (GIMP)
and plain pictures into image brushes:

    python tools\brushconvert.py MyBrushes.abr --out "<MO2>\mods\Sketching"

It writes the tips to `Textures/Sketching/Brushes/` and a section per tip to `95_Imported.ini`. Only the
brush shapes are read (not Photoshop's brush settings): set the spacing, scatter and the rest in the ini.

## For mod authors

`include/SketchingAPI.h` (copy it into your plugin): add strokes to any book's pages, read them, layers,
the brushes, the player's tool, events. Extended Book Menu's tab API is in its
`include/ExtendedBookMenuAPI.h`.

## Building

`build.cmd` (the plugin), `build-swf.cmd` (`SketchPage.swf`, drawn into the book's page movie, and
`SketchPanel.swf`, the tab), then `package.cmd` (the release zip, `build/Sketching-<version>.zip`). Needs the sibling repos `../Shared/CommonLibSSE-NG` and `../NewMod`
(Dynamic Book Framework), as Extended Book Menu does.

## How it works

Skyrim's Flash player cannot paint into pixel images, so every stroke is vector shapes, drawn into the
page movie's page clips (the pictures the game puts on the book). Finished layers are cached as pictures
(`cacheAsBitmap`) so a page does not redraw every shape each frame. Coordinates are fractions of the
page's text area, so a drawing fits any book.

Saved in the SKSE co-save (record `DRAW`).

## License

Sketching
Copyright (C) 2026 DEFAU7LT

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program. If not, see <https://www.gnu.org/licenses/>.

The full text is in [LICENSE](LICENSE). Built with [CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG)
(GPL-3.0-or-later with its Modding Exception and GPL-3.0 Linking Exception). `external/SKSEMenuFramework/SKSEMenuFramework.h`
is LGPL-2.1 (its own LICENSE is beside it).
