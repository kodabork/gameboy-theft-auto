/* The new map (NEWMAP builds): vector data written by tools/gen_map.py into build/newmap/newmap.bin.
   World frame: units of 1/16 m, origin at the map's north-west corner, 0..49152 on each axis (3072 m).
   Ground: 64 m chunks of 32 x 32 cells of 2 m. A cell byte is a background material (bit 7 set),
   the index of a road segment in the chunk's segment list (0..126; the renderer works out kerb,
   sidewalk and lane lines from the segment's centre line), or NM_JUNCTION (plain asphalt). */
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
typedef struct { u32 cells; u16 list, n; } NmChunk;            /* offset of the 1024 cell bytes, first entry in seg_refs, count */
typedef struct {
    u16 x[4], y[4];                    /* corners, anticlockwise in maths terms (edge k -> k+1 has outward normal (dy, -dx)) */
    u16 x0, y0, x1, y1;                /* bounding box */
    s16 nx[4], ny[4];                  /* outward unit normal of edge k (Q14) */
    u16 len[4];                        /* edge lengths (units) */
    u16 h; s16 base;                   /* height, ground level of the pad (units) */
    u8 mat, wmat, style, flags;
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
_Static_assert(sizeof(NmSeg) == 16 && sizeof(NmChunk) == 8 && sizeof(NmBld) == 56 && sizeof(NmLamp) == 8 && sizeof(NmShop) == 8, "gen_map.py record layouts");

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
#define nm_cells  NM_T(u8, CHUNK_CELLS)
#define nm_refs   NM_T(u16, SEG_REFS)
#define nm_segs   NM_T(NmSeg, SEGS)
#define nm_bstart NM_T(u16, BLD_START)
#define nm_blds   NM_T(NmBld, BLDS)
#define nm_tstart NM_T(u16, TREE_START)
#define nm_trees  NM_T(NmTree, TREES)
#define nm_tkind  NM_T(u8, TREE_KIND)
#define nm_lstart NM_T(u16, LAMP_START)
#define nm_lamps  NM_T(NmLamp, LAMPS)
#define nm_hmap   NM_T(u8, HMAP)
#define nm_rtab   NM_T(u16, RADAR_TAB)
#define nm_rchunk NM_T(u8, RADAR_CHUNKS)
#define nm_nnodes NM_T(NmNode, NAV_NODES)
#define nm_nlinks NM_T(u16, NAV_NEDGES)
#define nm_nedges NM_T(NmEdge, NAV_EDGES)
#define nm_npts   NM_T(NmPt, NAV_PTS)
#define nm_segref NM_T(NmSegRef, NAV_SEGREF)
#define nm_shops  NM_T(NmShop, SHOPS)
#define nm_wstart NM_T(u16, TOWER_START)
#define nm_towers NM_T(NmTower, TOWERS)

void nm_init(void);

/* the chunk under a world point (units, already known to be on the map) */
static inline const NmChunk *nm_chunk(int x, int y) { return &nm_crec[nm_ctab[(y >> 10) * NM_NC + (x >> 10)]]; }
/* the cell byte at a world point; off the map: water */
static inline int nm_cell(int x, int y)
{
    if ((unsigned)x >= NM_UNITS || (unsigned)y >= NM_UNITS) return NM_WATER;
    const NmChunk *ch = nm_chunk(x, y);
    return nm_cells[ch->cells + (((y >> 5) & 31) << 5) + ((x >> 5) & 31)];
}
/* the segment of a segment cell */
static inline const NmSeg *nm_seg_of(int x, int y, int cell) { return &nm_segs[nm_refs[nm_chunk(x, y)->list + cell]]; }

/* the surface at a world point, resolved through the segment geometry: NM_* background codes, or
   NM_JUNCTION for asphalt (road or junction) */
int nm_surface(int x, int y);
/* radar texel (radar palette index) at map texel (tx, ty), 2 m texels */
static inline int nm_radar(int tx, int ty)
{
    if ((unsigned)tx >= NM_RADAR_W || (unsigned)ty >= NM_RADAR_W) return 3;
    const u8 *c = nm_rchunk + nm_rtab[(ty >> 5) * (NM_RADAR_W / 32) + (tx >> 5)] * 512;
    return (c[((ty & 31) << 4) + ((tx & 31) >> 1)] >> ((tx & 1) << 2)) & 15;
}
#endif
