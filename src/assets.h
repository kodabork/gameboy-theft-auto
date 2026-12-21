#ifndef ASSETS_H
#define ASSETS_H
typedef struct { unsigned char w, h; signed char ox; signed short oy; unsigned short upx; unsigned int off; } SprFrame;
extern const SprFrame spr_frames[];
extern const unsigned short spr_palette[];
extern const unsigned char spr_pixels[];
#define SPR_NCOL 120
#define SPR_PAL_BASE 103
extern const unsigned char car_dims[][2];   /* half length, half width per car set (1/16 m) */
extern const unsigned char car_lamps[][5];  /* front/rear lamp height, front/rear half spacing, roof height (1/16 m) */
#define CAR_SET_FRAMES 100
#define CAR_NSETS 39
#define PED_DIR_FRAMES 37
#define PED_CYCLE 16
#define PED_IDLE 4
#define PED_DOWN 333
#define PED_TUMBLE 341
#define PED_BLOCK 365
#define PED_STANCE 365
#define PED_NSTANCE 4
#define CAR_COUPE_BLUE 0
#define CAR_COUPE_BLACK 100
#define CAR_MUSCLE_ORANGE 200
#define CAR_MUSCLE_SILVER 300
#define CAR_HATCH_LIME 400
#define CAR_HATCH_WHITE 500
#define CAR_SUPER_RED 600
#define CAR_SUPER_YELLOW 700
#define CAR_SEDAN_SILVER 800
#define CAR_SEDAN_BLUE 900
#define CAR_TAXI 1000
#define CAR_SUV_BLACK 1100
#define CAR_SUV_WHITE 1200
#define CAR_POLICE 1300
#define CAR_HATCH5_RED 1400
#define CAR_HATCH5_GREEN 1500
#define CAR_PICKUP_WHITE 1600
#define CAR_PICKUP_BLUE 1700
#define CAR_VAN_WHITE 1800
#define CAR_WAGON_BROWN 1900
#define CAR_TUNER_GREEN 2000
#define CAR_LUXURY_BLACK 2100
#define CAR_MINIVAN_SILVER 2200
#define CAR_BOXTRUCK_WHITE 2300
#define CAR_YACHT_MAROON 2400
#define CAR_AMBULANCE 2500
#define CAR_SEDAN00 2600
#define CAR_SUV00 2700
#define CAR_PICKUP00 2800
#define CAR_WAGON00 2900
#define CAR_TAXI90 3000
#define CAR_SUV90 3100
#define CAR_MINIVAN90 3200
#define CAR_SEDAN80 3300
#define CAR_WEDGE80 3400
#define CAR_VAN80 3500
#define CAR_CLASSIC_PICKUP 3600
#define CAR_LIMO 3700
#define CAR_POLICE_SUV 3800
#define PED_PLAYER 3900
#define PED_GREY 4301
#define PED_RED 5031
#define PED_NAVY 5761
#define PED_SUIT 6491
#define PED_GREEN 7221
#define PED_WHITE 7951
#define PED_COP 8681
#define PED_BOHDAN 9411
#define PED_DEE 10141
#define PED_MARTA 10871
#define PED_WOMAN_A 11601
#define PED_WOMAN_B 12331
#define BLOOD_POOL 13061
#define BLOOD_DROP 13073
#define FX_SIREN 13074
#define FX_FLASH 13076
#define FX_MARKER 13077
#define FX_PICKUP 13079
#define FX_ROCKET 13085
#define TREE 13086
#define LAMP 13087
#define SPR_NFRAMES 13351
#define PROP_TLIGHT 13095
#define PROP_HYDRANT 13103
#define PROP_TRASH 13104
#define PROP_BENCH 13105
#define PROP_STREETTREE 13109
#define PROP_WATERTOWER 13110
#define CAT_TABBY 13111
#define CAT_BLACK 13151
#define CAT_GREY 13191
#define CAR_WRECK 13231
#define FX_SMOKE 13331
#define FX_FIRE 13335
#define FX_EXPL 13339
#define FX_BEAM 13345
#define FX_TSMOKE 13347
#endif
