/* written by tools/gen_map.py: where each table sits in build/newmap/newmap.bin */
#ifndef NEWMAP_GEN_H
#define NEWMAP_GEN_H
#define NM_OFF_CHUNK_TAB 176
#define NM_LEN_CHUNK_TAB 4608
#define NM_OFF_CHUNK_REC 4784
#define NM_LEN_CHUNK_REC 12016
#define NM_OFF_CHUNK_CELLS 16800
#define NM_LEN_CHUNK_CELLS 1538048
#define NM_OFF_SEG_REFS 1554848
#define NM_LEN_SEG_REFS 24950
#define NM_OFF_SEGS 1579800
#define NM_LEN_SEGS 120432
#define NM_OFF_BLD_START 1700232
#define NM_LEN_BLD_START 4610
#define NM_OFF_BLDS 1704844
#define NM_LEN_BLDS 390320
#define NM_OFF_TREE_START 2095164
#define NM_LEN_TREE_START 4610
#define NM_OFF_TREES 2099776
#define NM_LEN_TREES 18200
#define NM_OFF_TREE_KIND 2117976
#define NM_LEN_TREE_KIND 4552
#define NM_OFF_LAMP_START 2122528
#define NM_LEN_LAMP_START 4610
#define NM_OFF_LAMPS 2127140
#define NM_LEN_LAMPS 28224
#define NM_OFF_HMAP 2155364
#define NM_LEN_HMAP 147456
#define NM_OFF_RADAR_TAB 2302820
#define NM_LEN_RADAR_TAB 4608
#define NM_OFF_RADAR_CHUNKS 2307428
#define NM_LEN_RADAR_CHUNKS 754176
#define NM_OFF_SHOPS 3061604
#define NM_LEN_SHOPS 288
#define NM_OFF_NAV_NODES 3061892
#define NM_LEN_NAV_NODES 8160
#define NM_OFF_NAV_NEDGES 3070052
#define NM_LEN_NAV_NEDGES 7416
#define NM_OFF_NAV_EDGES 3077468
#define NM_LEN_NAV_EDGES 29664
#define NM_OFF_NAV_PTS 3107132
#define NM_LEN_NAV_PTS 24784
#define NM_OFF_NAV_SEGREF 3131916
#define NM_LEN_NAV_SEGREF 30108
#define NM_N_SEGS 7527
#define NM_N_CHUNKS 1502
#define NM_N_BLDS 6970
#define NM_N_TREES 4550
#define NM_N_LAMPS 3528
#define NM_N_RADAR_CHUNKS 1473
#define NM_N_SHOPS 36
#define NM_N_NAV_NODES 1020
#define NM_N_NAV_EDGES 1854
#define NM_N_NAV_PTS 6196
#define NM_BLOB_SIZE 3162024
#define NM_NC 48          /* 64 m chunks per side */
#define NM_HMAP_W 384     /* height map: 8 m cells, (height + 1 m) * 4 */
#define NM_RADAR_W 1536    /* radar: 2 m texels, chunks of 32 x 32 (4 bits) */
#define NM_CLS_W8 { 28, 40, 40, 56, 64 }   /* half width of each road class, 1/8 m: lane street edge avenue highway */
#define NM_START_X 21184
#define NM_START_Y 28609
#define NM_START_HEAD 4044
#endif
