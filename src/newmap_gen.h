/* written by tools/gen_map.py: where each table sits in build/newmap/newmap.bin */
#ifndef NEWMAP_GEN_H
#define NEWMAP_GEN_H
#define NM_OFF_CHUNK_TAB 248
#define NM_LEN_CHUNK_TAB 4608
#define NM_OFF_CHUNK_REC 4856
#define NM_LEN_CHUNK_REC 5960
#define NM_OFF_GROUND_INDEX 10816
#define NM_LEN_GROUND_INDEX 294912
#define NM_OFF_GROUND_DATA 305728
#define NM_LEN_GROUND_DATA 873888
#define NM_OFF_SEG_REFS 1179616
#define NM_LEN_SEG_REFS 17924
#define NM_OFF_SEGS 1197540
#define NM_LEN_SEGS 80304
#define NM_OFF_SEG_X 1277844
#define NM_LEN_SEG_X 20076
#define NM_OFF_ZVAR 1297920
#define NM_LEN_ZVAR 568
#define NM_OFF_BLD_START 1298488
#define NM_LEN_BLD_START 4610
#define NM_OFF_BLDS 1303100
#define NM_LEN_BLDS 407680
#define NM_OFF_TREE_START 1710780
#define NM_LEN_TREE_START 4610
#define NM_OFF_TREES 1715392
#define NM_LEN_TREES 23084
#define NM_OFF_TREE_KIND 1738476
#define NM_LEN_TREE_KIND 5772
#define NM_OFF_LAMP_START 1744248
#define NM_LEN_LAMP_START 4610
#define NM_OFF_LAMPS 1748860
#define NM_LEN_LAMPS 25632
#define NM_OFF_HMAP 1774492
#define NM_LEN_HMAP 147456
#define NM_OFF_RADAR_PIXELS 1921948
#define NM_LEN_RADAR_PIXELS 1179648
#define NM_OFF_SHOPS 3101596
#define NM_LEN_SHOPS 344
#define NM_OFF_DIST_CHUNK 3101940
#define NM_LEN_DIST_CHUNK 2304
#define NM_OFF_TOWER_START 3104244
#define NM_LEN_TOWER_START 4610
#define NM_OFF_TOWERS 3108856
#define NM_LEN_TOWERS 5976
#define NM_OFF_NAV_NODES 3114832
#define NM_LEN_NAV_NODES 5208
#define NM_OFF_NAV_NEDGES 3120040
#define NM_LEN_NAV_NEDGES 4572
#define NM_OFF_NAV_EDGES 3124612
#define NM_LEN_NAV_EDGES 18288
#define NM_OFF_NAV_PTS 3142900
#define NM_LEN_NAV_PTS 17200
#define NM_OFF_NAV_SEGREF 3160100
#define NM_LEN_NAV_SEGREF 20076
#define NM_OFF_NAV_NEXT 3180176
#define NM_LEN_NAV_NEXT 211901
#define NM_OFF_FURN_START 3392080
#define NM_LEN_FURN_START 4610
#define NM_OFF_FURN 3396692
#define NM_LEN_FURN 65864
#define NM_OFF_COLLISION 3462556
#define NM_LEN_COLLISION 147456
#define NM_N_SEGS 5019
#define NM_N_CHUNKS 1490
#define NM_N_BLDS 7280
#define NM_N_TREES 5771
#define NM_N_LAMPS 3204
#define NM_N_SHOPS 43
#define NM_N_FURN 8233
#define NM_N_NAV_NODES 651
#define NM_N_NAV_EDGES 1143
#define NM_N_NAV_PTS 4300
#define NM_N_ZVAR 142
#define NM_ZR { 84, 96, 96, 110, 120 }   /* shaded zone tables: 1/8 m either side of the centre line, per class */
#define NM_XWALK 0       /* crosswalks drawn (nmxw.s) */
#define NM_BLOB_SIZE 3610012
#define NM_NC 48          /* 64 m chunks per side */
#define NM_HMAP_W 384     /* height map: 8 m cells, (height + 1 m) * 4 */
#define NM_RADAR_W 1536    /* radar: 2 m texels, two per byte */
#define NM_CLS_W8 { 28, 40, 40, 56, 64 }   /* half width of each road class, 1/8 m: lane street edge avenue highway */
#ifndef __ASSEMBLER__
enum { NM_D_HEIGHTS, NM_D_DOWNTOWN, NM_D_OLDTOWN, NM_D_INDUSTRIAL, NM_D_BROOKSIDE, NM_D_SEASIDE, NM_D_CLIFFSIDE, NM_D_GULL, NM_NDIST };
#endif
#define NM_DBOX { { 14502, 1558, 23465, 10816 }, { 13643, 10816, 24576, 28736 }, { 14125, 28736, 23278, 38658 }, { 26638, 1407, 47521, 18144 }, { 27129, 18848, 47631, 39456 }, { 27841, 39456, 47320, 43599 }, { 1679, 1672, 10436, 28599 }, { 2423, 35067, 13629, 43786 } }   /* district outline bounding boxes (units): x0, y0, x1, y1 */
#define NM_START_X 16784
#define NM_START_Y 33658
#define NM_START_HEAD 848
#endif
