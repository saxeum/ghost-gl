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

## Hinting policy

Glyphs are rasterised with `FT_LOAD_RENDER | FT_LOAD_TARGET_NORMAL`: grayscale
antialiasing with the face's native hinter, and FreeType's auto-hinter as the
fallback when a face ships no native hints. That is what the previous bare
`FT_LOAD_RENDER` resolved to, now pinned explicitly so the pipeline cannot drift
with a FreeType default. `make metrics` prints the loading-mode comparison this
is chosen from (see README "Font quality"); the decision and its measured
rationale are in the comment on `kLoadFlags` in `src/text.cpp`.

## Blending space

Antialiasing coverage is a *linear-light* quantity, so the renderer blends it in
linear light: the GL config asks for an sRGB-encoded framebuffer
(`SDL_GL_FRAMEBUFFER_SRGB_CAPABLE`), `GL_FRAMEBUFFER_SRGB` is enabled when one is
granted, and the fragment shader decodes the sRGB byte colours to linear before
letting the fixed-function blend mix them. Coverage itself (the `GL_R8` atlas) is
already linear and is used as alpha unmodified. Using the coverage directly as an
sRGB-space alpha — what the renderer did before issue #51 — is wrong by up to
57/255 at mid coverage and renders text too light; the two agree at 0 and 1
coverage, so solid cells are unaffected.

If the platform grants no sRGB visual (some remote/software GL stacks), the app
logs `no sRGB framebuffer available` on stderr and falls back to the sRGB-space
blend, drawing text as before rather than failing. The rendered-pixel test in
`tests/test_render.cpp` asserts the linear-light value at a measured mid
coverage, so a regression in either path is caught.

## Shaping scope

Glyph rasterisation is per codepoint via FreeType with the fallback chain above
and a `?` replacement for unsupported codepoints; complex script shaping /
HarfBuzz is not integrated yet. Combining-mark graphemes compose FreeType
glyphs sequentially (documented limitation until shaping lands).
