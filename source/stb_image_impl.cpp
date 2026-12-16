// Single translation unit that compiles the stb_image decoder (JPEG only, memory input).
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "../vendor/stb_image.h"
