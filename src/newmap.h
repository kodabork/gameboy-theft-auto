/* The new map (NEWMAP builds): vector data written by tools/gen_map.py into build/newmap/newmap.bin.
   World frame: units of 1/16 m, origin at the map's north-west corner, 0..49152 on each axis (3072 m).
   Ground uses shared 4x4 blocks of 2 m cells. Road cells hold global segment
   indices. Other cells store the surface type and a pre-shaded palette base. */
#ifndef NEWMAP_H
#define NEWMAP_H
#include "engine.h"
#include "newmap_gen.h"

#define NM_UNITS (NM_NC * 1024)        /* map size in units */
#define NM_JUNCTION 127
enum { NM_LOT = 0x80, NM_WATER, NM_PARK, NM_SAND, NM_GRASS, NM_SIDEWALK };
enum { NM_C_LANE, NM_C_STREET, NM_C_EDGE, NM_C_AVENUE, NM_C_HIGHWAY };

typedef struct { u16 mx, my; s16 tx, ty; u16 hl; u8 w8, cls, side0, side1; u16 s0; } NmSeg;   /* midpoint, unit direction (Q14),
                                       half length (units), half width (1/8 m), class, surface beyond each sidewalk (side0: the left,
                                       lat < 0, where lat = (p - mid) . (-ty, tx)), arc length at the midpoint (units, mod 65536) */
typedef struct { u8 cls; s8 lo, hi; u8 pad; } NmZVar;    /* a shadow variant (gen_map.py street_details; zones.bin entry 1 on): class, shaded lat lo..hi (1/4 m) */
typedef struct { u16 list, n; } NmChunk;    /* first entry in seg_refs, count */
typedef struct {
    u16 x[4], y[4];                    /* corners, anticlockwise in maths terms (edge k -> k+1 has outward normal (dy, -dx)) */
    u16 x0, y0, x1, y1;                /* bounding box */
    s16 nx[4], ny[4];                  /* outward unit normal of edge k (Q14) */
    u16 len[4];                        /* edge lengths (units) */
    u16 h; s16 base;                   /* height, ground level of the pad (units) */
    u8 mat, light, style, flags;       /* light: bit k = edge k is a lit wall (it looks more north or south than east or west) */
} NmBld;
typedef struct { u16 x, y; } NmTree;
/* road network (gen_map.py build_nav): nodes at junctions, edges = road pieces between two nodes */
typedef struct { u16 x, y, e0; u8 n, pad; } NmNode;            /* e0: first entry in nav_nedges (edge << 1 | 1 if this is the edge's end b) */
typedef struct { u16 a, b; u32 p0; u16 n, len; u8 cls, w8; u16 pad; } NmEdge;   /* nodes, first point, point count, length (m), class, half width (1/8 m) */
typedef struct { u16 x, y; } NmPt;
typedef struct { u16 e, k; } NmSegRef;                         /* a ground segment's edge and the first edge point at or past its midpoint */
typedef struct { u16 x, y; s16 head; u16 pad; } NmLamp;
typedef struct { u16 x, y; s8 ex, ey; u8 type, pad; } NmShop;
typedef struct { u16 x, y; s16 h; u16 bld; } NmTower;          /* a roof water tower: roof centre, building height, building index */    /* door on the sidewalk, step out toward the street (units), SHOP_* */
_Static_assert(sizeof(NmNode) == 8 && sizeof(NmEdge) == 16 && sizeof(NmSegRef) == 4, "gen_map.py nav records");
_Static_assert(sizeof(NmSeg) == 16 && sizeof(NmChunk) == 4 && sizeof(NmBld) == 56 && sizeof(NmLamp) == 8 && sizeof(NmShop) == 8, "gen_map.py record layouts");

#ifdef HOST
extern const u8 *nm_blob_p;            /* newmap.c loads the file */
#define NM_BLOB nm_blob_p
#else
extern const u8 nm_blob[];             /* newmap.s */
#define NM_BLOB nm_blob
#endif
#define NM_T(type, sec) ((const type *)(NM_BLOB + NM_OFF_##sec))
#define nm_ctab   NM_T(u16, CHUNK_TAB)
#define nm_crec   NM_T(NmChunk, CHUNK_REC)
#define nm_index  NM_T(u16, GROUND_INDEX)
#define nm_tiles  NM_T(u16, GROUND_DATA)           /* 4 of its 4 m squares: bit 15 + a road piece, or a square's number */
#define nm_quads  NM_T(u16, GROUND_QUADS)          /* the 4 cells of a square */
#define nm_refs   NM_T(u16, SEG_REFS)
#define nm_segs   NM_T(NmSeg, SEGS)
#define nm_segvar NM_T(u16, SEG_X)          /* per segment: its shadow variant, 0 none */
#define nm_zvar   NM_T(NmZVar, ZVAR)
#ifdef HOST
extern const u8 *nm_zones_p;           /* newmap.c loads build/newmap/zones.bin */
#define NM_ZONES nm_zones_p
#else
extern const u8 nm_zones[];            /* nmzones.s */
#define NM_ZONES nm_zones
#endif
#define nm_bstart NM_T(u16, BLD_START)
#define nm_blds   NM_T(NmBld, BLDS)
#define nm_tstart NM_T(u16, TREE_START)
#define nm_trees  NM_T(NmTree, TREES)
#define nm_tkind  NM_T(u8, TREE_KIND)
#define nm_lstart NM_T(u16, LAMP_START)
#define nm_lamps  NM_T(NmLamp, LAMPS)
#define nm_fstart NM_T(u16, FURN_START)          /* street, park and beach furniture: an NmLamp whose pad is the kind */
#define nm_furn   NM_T(NmLamp, FURN)
#define nm_hmap   NM_T(u8, HMAP)
#define nm_radar_index NM_T(u16, RADAR_INDEX)      /* tile number per 16 m square */
#define nm_radar_tiles NM_T(u16, RADAR_TILES)      /* 8 x 8 texels: 4 numbers of row pairs */
#define nm_radar_rows NM_T(u32, RADAR_ROWS)        /* 2 rows of 8 texels, a word a row, low nibble first */
#define NM_RADAR_T (NM_RADAR_W / 8)
#define nm_nnodes NM_T(NmNode, NAV_NODES)
#define nm_nlinks NM_T(u16, NAV_NEDGES)
#define nm_nnstart NM_T(u16, NAV_NSTART)
#define nm_nnext  NM_T(u8, NAV_NEXT)          /* first link of the quickest way from a junction, runs over the target junctions
                                                from nm_nnstart[from]: link << 4 | length - 1 (link 15: none) */
#define nm_nedges NM_T(NmEdge, NAV_EDGES)
#define nm_npts   NM_T(NmPt, NAV_PTS)
#define nm_segref NM_T(NmSegRef, NAV_SEGREF)
#define nm_shops  NM_T(NmShop, SHOPS)
#define nm_wstart NM_T(u16, TOWER_START)
#define nm_towers NM_T(NmTower, TOWERS)

typedef struct { u16 x, y; u8 d, a; u16 b; } NmLetter;        /* one of Roman's lost letters: where, and in which district */
#define nm_letters NM_T(NmLetter, LETTERS)
void nm_init(void);

/* the chunk under a world point (units, already known to be on the map) */
static inline const NmChunk *nm_chunk(int x, int y) { return &nm_crec[nm_ctab[(y >> 10) * NM_NC + (x >> 10)]]; }
/* A negative result is the complement of a segment index. This keeps
   all roads below NM_JUNCTION and all background surface codes unchanged. */
#ifndef NM_CODE
#define NM_CODE            /* render.c and collide.c put these two in ROM: only their ROM and VRAM code asks (v3.5) */
#endif
static inline __attribute__((always_inline)) int nm_word(int tile, int x, int y)   /* a mixed tile's cell */
{
    int q = nm_tiles[tile * 4 + ((y >> 6) & 1) * 2 + ((x >> 6) & 1)];
    return q & 0x8000 ? q & 0x7fff : nm_quads[q * 4 + ((y >> 5) & 1) * 2 + ((x >> 5) & 1)];
}
static inline NM_CODE int nm_cell(int x, int y)
{
    if ((unsigned)x >= NM_UNITS || (unsigned)y >= NM_UNITS) return NM_WATER;
    int tile = nm_index[(y >> 7) * (NM_NC * 8) + (x >> 7)];
    if (tile & 0x8000) return ~(tile & 0x7fff);
    int word = nm_word(tile, x, y);
    if (word < 0x8000) return ~word;
    return word >= 0xff00 ? NM_JUNCTION : word >> 8;
}
/* the palette base stored with a background or junction cell (junctions in a building's shadow are darker) */
static inline __attribute__((always_inline)) int nm_cell_pal(int x, int y)
{
    if ((unsigned)x >= NM_UNITS || (unsigned)y >= NM_UNITS) return -1;
    int tile = nm_index[(y >> 7) * (NM_NC * 8) + (x >> 7)];
    if (tile & 0x8000) return -1;
    int word = nm_word(tile, x, y);
    return word < 0x8000 ? -1 : word & 255;
}
static inline NM_CODE const NmSeg *nm_seg_of(int cell)
{
    return &nm_segs[~cell];
}

/* the surface at a world point, resolved through the segment geometry: NM_* background codes, or
   NM_JUNCTION for asphalt (road or junction) */
int nm_surface(int x, int y);
/* radar texel (radar palette index) at map texel (tx, ty), 2 m texels */
static inline int nm_radar(int tx, int ty)
{
    if ((unsigned)tx >= NM_RADAR_W || (unsigned)ty >= NM_RADAR_W) return 3;
    return (nm_radar_rows[nm_radar_tiles[nm_radar_index[(ty >> 3) * NM_RADAR_T + (tx >> 3)] * 4 + ((ty & 7) >> 1)] * 2 + (ty & 1)] >> ((tx & 7) * 4)) & 15;
}
#endif
