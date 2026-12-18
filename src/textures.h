#ifndef TEXTURES_H
#define TEXTURES_H
/* per-pixel facade textures: column-major bytes (palette indices) in tex_pixels (build/textures.bin);
   TEX_BYTES covers single and paired samples. Double-height paired columns follow.
   Each column of a mip (h >> mip texels) is followed by TEX_PAD copies of its last texel */
typedef struct { unsigned char w, h; unsigned short rw; unsigned int off[32]; } TexTile;  /* texels; rw = ceil(2^20 / w); off[(light*4 + fog)*4 + mip] */
typedef struct { unsigned char ns, ng, st[4], gr[8], co; } TexStyle;
extern const TexTile tex_tiles[31];
extern const unsigned short tex_palette[];
extern const TexStyle tex_styles[6];
extern const unsigned char tex_pixels[];
#define TEX_PAD 6           /* padding copies of each column's last texel */
#define TEX_PAL_BASE 224
#define TEX_NCOL 26
#define TEX_SIGN_BASE 247
#define TEX_TPM 10          /* texels per metre */
#define TEX_BYTES 920064
#endif
