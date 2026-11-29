// Host stand-in, only so FreeInk's BoardConfig.h compiles.
#pragma once
#include <cstdio>
#define esp_rom_printf(...) std::fprintf(stderr, __VA_ARGS__)
