/* written by tools/gen_map.py: where each table sits in build/newmap/newmap.bin */
#ifndef NEWMAP_GEN_H
#define NEWMAP_GEN_H
#define NM_OFF_CHUNK_TAB 128
#define NM_LEN_CHUNK_TAB 4608
#define NM_OFF_CHUNK_REC 4736
#define NM_LEN_CHUNK_REC 12016
#define NM_OFF_CHUNK_CELLS 16752
#define NM_LEN_CHUNK_CELLS 1538048
#define NM_OFF_SEG_REFS 1554800
#define NM_LEN_SEG_REFS 24924
#define NM_OFF_SEGS 1579724
#define NM_LEN_SEGS 120256
#define NM_OFF_BLD_START 1699980
#define NM_LEN_BLD_START 4610
#define NM_OFF_BLDS 1704592
#define NM_LEN_BLDS 325360
#define NM_OFF_TREE_START 2029952
#define NM_LEN_TREE_START 4610
#define NM_OFF_TREES 2034564
#define NM_LEN_TREES 18340
#define NM_OFF_TREE_KIND 2052904
#define NM_LEN_TREE_KIND 4588
#define NM_OFF_LAMP_START 2057492
#define NM_LEN_LAMP_START 4610
#define NM_OFF_LAMPS 2062104
#define NM_LEN_LAMPS 28064
#define NM_OFF_HMAP 2090168
#define NM_LEN_HMAP 147456
#define NM_OFF_RADAR_TAB 2237624
#define NM_LEN_RADAR_TAB 4608
#define NM_OFF_RADAR_CHUNKS 2242232
#define NM_LEN_RADAR_CHUNKS 754176
#define NM_N_SEGS 7516
#define NM_N_CHUNKS 1502
#define NM_N_BLDS 5810
#define NM_N_TREES 4585
#define NM_N_LAMPS 3508
#define NM_N_RADAR_CHUNKS 1473
#define NM_BLOB_SIZE 2996408
#define NM_NC 48          /* 64 m chunks per side */
#define NM_HMAP_W 384     /* height map: 8 m cells, (height + 1 m) * 4 */
#define NM_RADAR_W 1536    /* radar: 2 m texels, chunks of 32 x 32 (4 bits) */
#define NM_CLS_W8 { 28, 40, 40, 56, 64 }   /* half width of each road class, 1/8 m: lane street edge avenue highway */
#define NM_START_X 21184
#define NM_START_Y 28609
#define NM_START_HEAD 4044
#endif
