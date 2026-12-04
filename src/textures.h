#ifndef TEXTURES_H
#define TEXTURES_H
/* per-pixel facade textures: column-major bytes (palette indices) in tex_pixels (build/textures.bin) */
typedef struct { unsigned char w, h; unsigned short rw; unsigned int off[32]; } TexTile;  /* texels; rw = ceil(2^20 / w); off[(light*4 + fog)*4 + mip] */
typedef struct { unsigned char ns, ng, st[4], gr[8], co; } TexStyle;
extern const TexTile tex_tiles[];
extern const unsigned short tex_palette[];
extern const TexStyle tex_styles[];
extern const unsigned char tex_pixels[];
#define TEX_PAL_BASE 224
#define TEX_NCOL 28
#define TEX_TPM 10          /* texels per metre */
#define TEX_BYTES 711640
#endif
