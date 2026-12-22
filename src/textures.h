#ifndef TEXTURES_H
#define TEXTURES_H
/* per-pixel facade textures: column-major bytes (palette indices) in tex_pixels (build/textures.bin);
   every texel is a pair, the two pixels of a wall column. off[(light*4 + fog)*4 + mip]; mip 0 (fog 0 only) is the
   20 texel/m close bank. In each, the columns of horizontal levels 0..3 (1..3 for mips 1..3) follow each other
   (tex_cols gives the start). Each column is followed by TEX_PAD (close bank: twice that) copies of its last texel */
typedef struct { unsigned char w, h; unsigned short rw; unsigned int off[32]; } TexTile;  /* texels; rw = ceil(2^20 / w) */
typedef struct { unsigned char ns, ng, st[4], gr[8], co; } TexStyle;
extern const TexTile tex_tiles[32];
extern const unsigned short tex_palette[];
extern const TexStyle tex_styles[7];
extern const unsigned char tex_pixels[];
extern const unsigned short tex_cols[4][16][128];
#define TEX_PAD 6           /* padding copies of each column's last texel */
#define TEX_PAL_BASE 224
#define TEX_NCOL 26
#define TEX_SIGN_BASE 247
#define TEX_TPM 10          /* texels per metre */
#define TEX_BYTES 1909352
#endif
