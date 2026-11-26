# Vendored image decoder

- Library: `stb_image` v2.30 by Sean Barrett and contributors.
- Upstream: <https://github.com/nothings/stb/blob/master/stb_image.h>
- Git blob SHA: `9eedabedc45b3e6fd88fae6f14a160b4d53272ec`.
- The header is copied unchanged from the upstream repository.
- License: MIT or public domain, as stated in the license block at the end of
  `stb_image.h`. This project uses the MIT option.

Define `STB_IMAGE_IMPLEMENTATION` in exactly one C++ translation unit before
including this header. `stbi_load` can decode the PNG albedo into four 8-bit
channels; release its allocation with `stbi_image_free`.
