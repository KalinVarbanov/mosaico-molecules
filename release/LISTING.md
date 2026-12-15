# IDEA Center listing: Molecules 1.0.0

Uploaded as one IDEA Center package (`build/ideas/molecules-1.0.0-ideas.zip`,
built from `mosaico-ideas.json`, see `tools/ideas/README.md`). It carries the
website fields below and the device icon, name and description (English and
Simplified Chinese). The fields stay here for reference.

## Title

Molecules

## Summary (500 characters max)

57 everyday molecules on the ESP-Mosaico, in 3D: hormones, food, medicines, mind-altering substances, household chemicals and gases. Browse them in a tile catalogue grouped four ways, turn any molecule with a finger or by tilting the board, and switch between ball and stick, space filling, sticks, skeleton and the 2D formula. Swipe up for three pages: what it does, how it is built and who discovered it.

## Software Category

Tools (id 30)

## GitHub Link

https://github.com/KalinVarbanov/mosaico-molecules

## Images (first image is the cover)

All 1920×1080, in this order:

1. `images/cover.jpg` (cover)
2. `images/02_catalog.png`
3. `images/03_views.png`
4. `images/04_turn.png`
5. `images/05_facts.png`

Device icon: `images/icon_64.png` (64×64), shipped in the package, not as a website image.

## Software Files

`molecules-1.0.0.irisfw` (Vibe Mode 0.2 System Update bundle, 1,248,091 bytes,
SHA-256 `84a5bc6b3f9b8bc8170ba73e1a79a3f0f1b6c258d0285446539ccf6aef082dbc`)

## Content (Markdown)

Same text as `ideas/content.md`:

```markdown
## Molecules

57 everyday molecules on the ESP-Mosaico, in 3D: hormones, food and drink, medicines, mind-altering substances, household chemicals and the gases of the air. Pick one from the catalogue, turn it with a finger or by tilting the board, and swipe up to read what it does, how it is built and who discovered it.

> For learning and curiosity. The texts are short summaries, not medical advice.

### The catalogue
- **Tiles** with a 3D thumbnail, name and formula.
- **Four ways to group them:** tap the pill at the top for category (body, food and drink, medicine, mind-altering, home, air), origin (made by the body, from nature, made in a lab), size or the elements they contain. Swipe the grid sideways to move between groups.

### The 3D view
- **Five styles:** ball and stick, space filling, sticks, skeleton without hydrogens and the 2D skeletal formula.
- **Drag** to spin it (it keeps turning), or **tilt the board** and the molecule follows. After a few seconds it slowly turns by itself.
- **Tap an atom** to see its element and bonds; double tap to reset the pose.
- **‹ ›** at the sides for the previous and next molecule.

### Three pages of facts
- **About:** what it does, where it is found and three surprising facts.
- **Structure:** the 2D formula, molar mass, atoms, bonds, rings, stereocentres, shape, functional groups, fat or water soluble, and the systematic name.
- **History:** the year of discovery and the people behind it.

### How to use
1. Tap a tile to open a molecule.
2. Drag or tilt to turn it; use the button at the top right to change the style or switch tilt off.
3. Tap FACTS or swipe up from the bottom; swipe sideways between the pages.
4. Swipe down, tap the back button or press the AI button to go back.

### Compatibility
- ESP-Mosaico (ESP32-S31), Vibe Mode 0.2 or later. No modules or network needed.
- Install with System Update the first time.
- Built with ESP-IDF commit 7b9cc1ac and ESP-GSP 1.5.1.

### Data
Structures and properties from PubChem (public domain). Facts and history written for this app. Font: Inter (SIL Open Font License 1.1).

### Source code
Full source, simulator support and build instructions are on GitHub (link above). Licensed under Apache 2.0.
```
