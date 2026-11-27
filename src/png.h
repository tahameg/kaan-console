#pragma once
/* Minimal PNG writer (stored deflate blocks, no zlib). rgba rows bottom-up as from glReadPixels. */
int png_write_gl(const char *path, int w, int h, const unsigned char *rgba_bottom_up);
