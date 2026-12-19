# Font assets

`MonofurNerdFontMono-Regular.ttf`, `MonofurNerdFontMono-Bold.ttf`, and
`MonofurNerdFontMono-Italic.ttf` are the Monofur Nerd Font Mono Regular, Bold,
and Italic faces (Nerd Fonts 3.4.0 patch of monofur © 2000 Tobias Benjamin
Köhler). The BoldItalic face is not shipped by Nerd Fonts for Monofur; the
renderer's fallback chain is BoldItalic → Bold → Italic → Regular.

License: the original monofur freeware terms are in `Monofur-LICENSE.txt`
(freeware, redistributable together with that text file). See the original
monofur and Nerd Fonts projects for their respective license terms.

## Shaping scope

Glyph rasterisation is per codepoint via FreeType with the fallback chain above
and a `?` replacement for unsupported codepoints; complex script shaping /
HarfBuzz is not integrated yet. Combining-mark graphemes compose FreeType
glyphs sequentially (documented limitation until shaping lands).
