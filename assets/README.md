# Font assets

`MonofurNerdFontMono-Regular.ttf`, `MonofurNerdFontMono-Bold.ttf`, and
`MonofurNerdFontMono-Italic.ttf` are the Monofur Nerd Font Mono Regular, Bold,
and Italic faces (Nerd Fonts 3.4.0 patch of monofur © 2000 Tobias Benjamin
Köhler). The BoldItalic face is not shipped by Nerd Fonts for Monofur; the
renderer's fallback chain is BoldItalic → Bold → Italic → Regular.

License: the original monofur freeware terms are in `Monofur-LICENSE.txt`
(freeware, redistributable together with that text file). See the original
monofur and Nerd Fonts projects for their respective license terms.

## Measuring render quality

`make metrics` (see README "Font quality") reports the rasterisation properties
of these faces: metrics per face, ink overflow past the cell box, atlas packing
health, and summed coverage. Worth knowing when the face or its packaging
changes:

- `MonofurNerdFontMono-Italic.ttf` reports a taller line height and a higher
  ascender than the Regular face at the same pixel size (32/26 vs 30/25 at
  30 px). Cell metrics are taken from the Regular face, so a mixed-style row can
  shift an italic glyph slightly against the grid.
- Some glyphs place ink up to 1 px outside their cell: box drawing and block
  elements (they are designed to tile edge to edge), Powerline separators, and a
  few icons.
- The packer's 2 px padding exceeds any ink overhang these faces produce, so
  packed glyphs never share atlas pixels. `make metrics` reports this as
  "overlapping glyph pairs"; it must stay 0.

## Shaping scope

Glyph rasterisation is per codepoint via FreeType with the fallback chain above
and a `?` replacement for unsupported codepoints; complex script shaping /
HarfBuzz is not integrated yet. Combining-mark graphemes compose FreeType
glyphs sequentially (documented limitation until shaping lands).
