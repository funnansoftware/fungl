# Fallback fonts, shaping and bidirectional editing

This is a plan for [application readiness](roadmap.md#text-layout-and-editing).
Start with horizontal text in Text Editor. Preserve the [existing bitmap and
single-font APIs](../README.md#text-layout-and-hit-testing) for games and UI
labels. Keep document edits, history and keyboard commands in the example.

## 1. Give proportional text one layout

With `--font`, [View](../example/texteditor/View.cpp) now measures each
visible line in full before scrolling and clipping it in window units.
It rasterizes the visible graphemes and their immediate neighbors so a
long line can exceed the GPU texture width. The default bitmap view
retains its fixed grid.

[Document](../example/texteditor/Document.h) keeps positions in extended
grapheme clusters. The view translates [grapheme boundaries](../example/texteditor/Grapheme.cpp)
to code-point offsets for [TextLayout](../src/TextLayout.ixx) queries.
Drawing, clicks, selection, the caret and IME previews use the same advances.
[Tests](../test/Input.test.cpp) cover proportional hit testing and composition.
Preserve this mapping and [byte-preserving saves](../test/EditorFile.test.cpp)
as the layout gains support for multiple fonts and scripts.

## 2. Resolve fonts and shape runs

Let the caller supply an ordered list of loaded faces at one point size.
Retain them for the lifetime of editable labels. Start with explicit fonts
so the same input works on desktop and WebAssembly without system font
discovery. Defer vertical text and color glyphs.

1. Resolve paragraph direction from the first strong character, defaulting
   to left-to-right, with a caller override. Apply the Unicode Bidirectional
   Algorithm to the full paragraph. Group text by direction level, script
   and language while keeping combining marks with their base.
2. Shape each run with its surrounding context. Retry missing glyphs in
   font order, expanding to whole graphemes and keeping a joining sequence
   or Indic syllable together where possible. If every face fails, draw one
   missing-glyph box per unsupported grapheme and preserve its source range.
3. Store each glyph's face, glyph ID, advance, offset and logical source
   range in [PreparedText](../src/PreparedText.cpp). Wrap at legal breaks,
   reshape the affected edges and reorder runs per visual line. Let one
   oversized grapheme overflow to guarantee progress. Align faces on one
   baseline and reserve enough ascent and descent for all faces.
4. Feed those positioned glyphs to [mask generation](../src/TextRasterization.cpp).
   Include font order, language, direction and shaping context in cache
   keys. Changing `rasterScale` should only rebuild masks.

Prototype with a private shaping and bidi backend. Evaluate HarfBuzz for
shaping and ICU for paragraph order and breaks. Before adding dependencies,
verify glyph rasterization by ID, native and web builds, binary size and
Unicode version agreement with the editor's segmentation. Keep backend
types private and propagate failures through `std::expected`.

## 3. Preserve the side of the caret

[FontStops](../src/TextLayout.cpp) currently forces x positions to increase
in source order. For mixed directions, keep a second list of stops sorted
by visual x. Store the logical offset and whether each stop belongs to the
preceding or following text. Return that affinity with a hit so the caret
stays on the clicked side of a direction change. Keep the existing default
of the following line at a soft wrap.

Move Left and Right in visual order. Delete and copy in logical order.
Allow a stop between graphemes in a ligature using font caret positions
or evenly spaced stops when those are missing. Intersect the half-open
selection with each visual run and merge only touching spans on a row.

Insert [IME preview text](../src/EventTextEditing.ixx) into a temporary
line. Map its code-point cursor forward to a grapheme boundary and expand
its selection outwards. Use the visual spans for underlines and the visible
caret for the system candidate rectangle after scrolling or resizing.
Cancel by dropping the preview. Only a commit edits the document.

## Acceptance checks

Pin font revisions and include licenses for any redistributed test subsets.
Keep the [existing test font](../test/assets/README.md) for compatibility.

| Input | Proposed fonts | Check |
| --- | --- | --- |
| `Wi office é` | Noto Sans | Different advances for W and i, stops inside a ligature, one deletion for e and its combining accent. |
| `A日本語B` | Fungl Test, Noto Sans JP | Switch faces for the middle run and return to the first face for B. Remove the fallback and count three boxes. |
| `कि क्ष` | Noto Sans Devanagari | Draw the vowel sign before its consonant and keep the conjunct intact at a narrow wrap. |
| `سلام 123` | Noto Sans Arabic | Preserve joining and digit order after resizing and horizontal scrolling. |
| `AאבB` | Noto Sans, Noto Sans Hebrew | Selecting logical offsets [0, 2) highlights A and alef in two spans. Copy returns A then alef. |

Extend [layout tests](../test/TextLayout.test.cpp) with both base directions,
coincident stops, reversed selections, isolates and CRLF. Check the
[editor](../test/View.test.cpp) with composition beside a direction change.
Compare [retained and fresh renders](../test/TextScaleRendering.test.cpp)
on each backend through density changes. Repeat the [IME walkthrough](../example/README.md#ime-composition)
and [100,000-line benchmark](../example/README.md#repeatable-benchmark),
reporting the bitmap and proportional runs separately.
