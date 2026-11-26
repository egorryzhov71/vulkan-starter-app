# Laboratory texture

`pyramid_albedo.png` is the single albedo texture used by Lab 3. It is an original
512 × 512 RGBA PNG with a repeating brick pattern. The application decodes this
file from disk; it does not generate the texture at startup.

The image can be reproduced with Python 3 and its standard library:

```sh
python3 assets/generate_texture.py
```

The image and its generator are supplied under the repository's Apache 2.0
license. No external image assets are used.
