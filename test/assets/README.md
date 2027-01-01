# Test assets

`FourPixels.png` contains the [image decoder test's](../Image.test.cpp)
original red, green, blue and slate pixels with varying alpha. The
[packaged asset test](../PackagedAssets.test.cpp) reads it from the
installed test data directory alongside the typeface.

## Fungl Test

`FunglTest.ttf` is an original geometric typeface made for these tests.
It contains a space, `!?0123456789ABHTVefgilnostué°Ω` and a missing-glyph box.
At size 32 each character advances 24 pixels and each line is 32 pixels tall.

The flight readout uses seven-segment digits and an octagonal degree mark.
At size 16, the glyphs advance 12 pixels. The degree mark sits entirely in
the upper half of its cell, so a missing-glyph box fails the rendering test.
