// Single translation unit that compiles the stb_image decoder (JPEG + PNG, memory input).
// Hard-compile dimension ceiling as defence in depth; call sites still check
// stbi_info before decoding and apply a tighter pixel budget.
#include <climits>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 4096
#include "../vendor/stb_image.h"
