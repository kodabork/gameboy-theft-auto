/* written by tools/gen_map.py: where each table sits in build/newmap/newmap.bin */
#ifndef NEWMAP_GEN_H
#define NEWMAP_GEN_H
#define NM_OFF_CHUNK_TAB 264
#define NM_LEN_CHUNK_TAB 4608
#define NM_OFF_CHUNK_REC 4872
#define NM_LEN_CHUNK_REC 5960
#define NM_OFF_GROUND_INDEX 10832
#define NM_LEN_GROUND_INDEX 294912
#define NM_OFF_GROUND_DATA 305744
#define NM_LEN_GROUND_DATA 873888
#define NM_OFF_SEG_REFS 1179632
#define NM_LEN_SEG_REFS 17924
#define NM_OFF_SEGS 1197556
#define NM_LEN_SEGS 80304
#define NM_OFF_SEG_X 1277860
#define NM_LEN_SEG_X 10038
#define NM_OFF_ZVAR 1287900
#define NM_LEN_ZVAR 568
#define NM_OFF_BLD_START 1288468
#define NM_LEN_BLD_START 4610
#define NM_OFF_BLDS 1293080
#define NM_LEN_BLDS 407680
#define NM_OFF_TREE_START 1700760
#define NM_LEN_TREE_START 4610
#define NM_OFF_TREES 1705372
#define NM_LEN_TREES 23084
#define NM_OFF_TREE_KIND 1728456
#define NM_LEN_TREE_KIND 5772
#define NM_OFF_LAMP_START 1734228
#define NM_LEN_LAMP_START 4610
#define NM_OFF_LAMPS 1738840
#define NM_LEN_LAMPS 25632
#define NM_OFF_HMAP 1764472
#define NM_LEN_HMAP 147456
#define NM_OFF_RADAR_INDEX 1911928
#define NM_LEN_RADAR_INDEX 73728
#define NM_OFF_RADAR_TILES 1985656
#define NM_LEN_RADAR_TILES 201504
#define NM_OFF_SHOPS 2187160
#define NM_LEN_SHOPS 600
#define NM_OFF_DIST_CHUNK 2187760
#define NM_LEN_DIST_CHUNK 2304
#define NM_OFF_TOWER_START 2190064
#define NM_LEN_TOWER_START 4610
#define NM_OFF_TOWERS 2194676
#define NM_LEN_TOWERS 5976
#define NM_OFF_NAV_NODES 2200652
#define NM_LEN_NAV_NODES 5208
#define NM_OFF_NAV_NEDGES 2205860
#define NM_LEN_NAV_NEDGES 4572
#define NM_OFF_NAV_EDGES 2210432
#define NM_LEN_NAV_EDGES 18288
#define NM_OFF_NAV_PTS 2228720
#define NM_LEN_NAV_PTS 17200
#define NM_OFF_NAV_SEGREF 2245920
#define NM_LEN_NAV_SEGREF 20076
#define NM_OFF_NAV_NSTART 2265996
#define NM_LEN_NAV_NSTART 1302
#define NM_OFF_NAV_NEXT 2267300
#define NM_LEN_NAV_NEXT 49600
#define NM_OFF_FURN_START 2316900
#define NM_LEN_FURN_START 4610
#define NM_OFF_FURN 2321512
#define NM_LEN_FURN 65768
#define NM_OFF_COLLISION 2387280
#define NM_LEN_COLLISION 147456
#define NM_N_SEGS 5019
#define NM_N_CHUNKS 1490
#define NM_N_BLDS 7280
#define NM_N_TREES 5771
#define NM_N_LAMPS 3204
#define NM_N_SHOPS 75
#define NM_N_FURN 8221
#define NM_N_NAV_NODES 651
#define NM_N_NAV_EDGES 1143
#define NM_N_NAV_PTS 4300
#define NM_N_ZVAR 142
#define NM_ZR { 84, 96, 96, 110, 120 }   /* shaded zone tables: 1/8 m either side of the centre line, per class */
#define NM_BLOB_SIZE 2534736
#define NM_NC 48          /* 64 m chunks per side */
#define NM_HMAP_W 384     /* height map: 8 m cells, (height + 1 m) * 4 */
#define NM_RADAR_W 1536    /* radar: 2 m texels, two per byte */
#define NM_CLS_W8 { 28, 40, 40, 56, 64 }   /* half width of each road class, 1/8 m: lane street edge avenue highway */
#define NM_SAFE0 43   /* the first safehouse: one per district, in NM_D_ order */
#ifndef __ASSEMBLER__
enum { NM_D_HEIGHTS, NM_D_DOWNTOWN, NM_D_OLDTOWN, NM_D_INDUSTRIAL, NM_D_BROOKSIDE, NM_D_SEASIDE, NM_D_CLIFFSIDE, NM_D_GULL, NM_NDIST };
#endif
#define NM_DBOX { { 14502, 1558, 23465, 10816 }, { 13643, 10816, 24576, 28736 }, { 14125, 28736, 23278, 38658 }, { 26638, 1407, 47521, 18144 }, { 27129, 18848, 47631, 39456 }, { 27841, 39456, 47320, 43599 }, { 1679, 1672, 10436, 28599 }, { 2423, 35067, 13629, 43786 } }   /* district outline bounding boxes (units): x0, y0, x1, y1 */
#define NM_START_X 16784
#define NM_START_Y 33658
#define NM_START_HEAD 848
#endif
