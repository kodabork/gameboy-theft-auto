/* written by tools/gen_map.py: where each table sits in build/newmap/newmap.bin */
#ifndef NEWMAP_GEN_H
#define NEWMAP_GEN_H
#define NM_OFF_CHUNK_TAB 168
#define NM_LEN_CHUNK_TAB 4608
#define NM_OFF_CHUNK_REC 4776
#define NM_LEN_CHUNK_REC 12016
#define NM_OFF_CHUNK_CELLS 16792
#define NM_LEN_CHUNK_CELLS 1538048
#define NM_OFF_SEG_REFS 1554840
#define NM_LEN_SEG_REFS 24950
#define NM_OFF_SEGS 1579792
#define NM_LEN_SEGS 120432
#define NM_OFF_BLD_START 1700224
#define NM_LEN_BLD_START 4610
#define NM_OFF_BLDS 1704836
#define NM_LEN_BLDS 325360
#define NM_OFF_TREE_START 2030196
#define NM_LEN_TREE_START 4610
#define NM_OFF_TREES 2034808
#define NM_LEN_TREES 18200
#define NM_OFF_TREE_KIND 2053008
#define NM_LEN_TREE_KIND 4552
#define NM_OFF_LAMP_START 2057560
#define NM_LEN_LAMP_START 4610
#define NM_OFF_LAMPS 2062172
#define NM_LEN_LAMPS 28224
#define NM_OFF_HMAP 2090396
#define NM_LEN_HMAP 147456
#define NM_OFF_RADAR_TAB 2237852
#define NM_LEN_RADAR_TAB 4608
#define NM_OFF_RADAR_CHUNKS 2242460
#define NM_LEN_RADAR_CHUNKS 754176
#define NM_OFF_NAV_NODES 2996636
#define NM_LEN_NAV_NODES 8160
#define NM_OFF_NAV_NEDGES 3004796
#define NM_LEN_NAV_NEDGES 7416
#define NM_OFF_NAV_EDGES 3012212
#define NM_LEN_NAV_EDGES 29664
#define NM_OFF_NAV_PTS 3041876
#define NM_LEN_NAV_PTS 24784
#define NM_OFF_NAV_SEGREF 3066660
#define NM_LEN_NAV_SEGREF 30108
#define NM_N_SEGS 7527
#define NM_N_CHUNKS 1502
#define NM_N_BLDS 5810
#define NM_N_TREES 4550
#define NM_N_LAMPS 3528
#define NM_N_RADAR_CHUNKS 1473
#define NM_N_NAV_NODES 1020
#define NM_N_NAV_EDGES 1854
#define NM_N_NAV_PTS 6196
#define NM_BLOB_SIZE 3096768
#define NM_NC 48          /* 64 m chunks per side */
#define NM_HMAP_W 384     /* height map: 8 m cells, (height + 1 m) * 4 */
#define NM_RADAR_W 1536    /* radar: 2 m texels, chunks of 32 x 32 (4 bits) */
#define NM_CLS_W8 { 28, 40, 40, 56, 64 }   /* half width of each road class, 1/8 m: lane street edge avenue highway */
#define NM_START_X 21184
#define NM_START_Y 28609
#define NM_START_HEAD 4044
#endif
