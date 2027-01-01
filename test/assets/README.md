# Test assets

`FourPixels.png` contains the [image decoder test's](../Image.test.cpp)
original red, green, blue and slate pixels with varying alpha. The
[packaged asset test](../PackagedAssets.test.cpp) reads it from the
installed test data directory alongside the typeface.

## Fungl Test

`FunglTest.ttf` is an original geometric typeface made for these tests.
It contains a space, `!?ABHTVefgilnostuéΩ` and a missing-glyph box.
At size 32 each character advances 24 pixels and each line is 32 pixels tall.
