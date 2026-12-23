/* The steps a job is made of, as story/*.txt writes them (without the S_). They run in the mission engine in game.c.
   Places: DT and its short forms (per cent of a district's outline box, east then north), or a door's. */

#define DYN NOWHERE, 0                     /* where the last car stopped or target fell */
#define SHOPPOS (-31000), 0                /* Roman's Auto (find_spot in game.c) */
#define SHOPWALK (-31000), 1               /* the sidewalk a few steps from its door */
#define HOMEPOS (-31000), 2                /* the last safehouse you bought */

/* step helpers: { op, n, flags, arg, model, x, y, t, line 1, line 2 } */
#define S_GO(fl, pos, t, a, b)            { OP_GO, 0, fl, 0, 0, pos, t, a, b }
#define S_CAR(model, pos, hd, a, b)       { OP_CAR, 0, 0, hd, model, pos, 0, a, b }
#define S_KEEPCAR(a, b)                   { OP_CAR, 0, F_KEEP, 0, 0, 0, 0, 0, a, b }
#define S_DROP(fl, pos, t, a, b)          { OP_DROP, 0, fl, 0, 0, pos, t, a, b }
#define S_KILL(n, fl, model, pos, hp, a, b) { OP_KILL, n, fl, 0, model, pos, hp, a, b }
#define S_WRECK(n, model, pos, guards, uni, a, b) { OP_WRECK, n, 0, guards, model, pos, uni, a, b }
#define S_CHASE(fl, model, pos, far, a, b) { OP_CHASE, 0, fl, 0, model, pos, far, a, b }
#define S_TAIL(model, pos, secs, a, b)    { OP_TAIL, 0, 0, 0, model, pos, secs, a, b }
#define S_DEFEND(waves, model, pos, a, b) { OP_DEFEND, waves, 0, 0, model, pos, 0, a, b }
#define S_HUNT(n, fl, model, a, b)        { OP_HUNT, n, fl, 0, model, 0, 0, 0, a, b }
#define S_HEAT(n, a, b)                   { OP_HEAT, n, 0, 0, 0, 0, 0, 0, a, b }
#define S_SURVIVE(n, secs, a, b)          { OP_SURVIVE, n, 0, 0, 0, 0, 0, secs, a, b }
#define S_SPOT(pos, a, b)                 { OP_SPOT, 0, 0, 0, 0, pos, 0, a, b }
#define S_TALK(k)                         { OP_TALK, k, 0, 0, 0, 0, 0, 0, 0, 0 }   /* talk while you drive */
#define S_IF(c)                           { OP_IF, c, 0, 0, 0, 0, 0, 0, 0, 0 }     /* the next step only if the choice was made (128: was not) */
#define S_FORK(flag, posa, posb, a, b)    { OP_FORK, flag, 0, 0, 0, posa, 0, a, b }, { OP_NOP, 0, 0, 0, 0, posb, 0, 0, 0 }   /* two places: going to the first sets the flag */
#define S_FLAG(f)                         { OP_FLAG, f, 0, 0, 0, 0, 0, 0, 0, 0 }   /* set a flag */
#define S_CASH(n)                         { OP_CASH, 0, 0, 0, 0, 0, 0, (n) / 10, 0, 0 }
#define S_SAY(k)                          { OP_SAY, k, 0, 0, 0, 0, 0, 0, 0, 0 }
#define S_GIVE(w, ammo)                   { OP_GIVE, w, 0, 0, 0, 0, 0, ammo, 0, 0 }
#define S_BOSS(model, guards, uni, pos, hp, a, b) { OP_BOSS, guards, 0, uni, model, pos, hp, a, b }
#define S_CHOICE(flag, model, pos, a, b)  { OP_CHOICE, flag, 0, 0, model, pos, 0, a, b }
#define S_ROUNDS(n, fl, mps, a, b)       { OP_ROUNDS, n, fl, 0, 0, 0, 0, mps, a, b }   /* n stops in a row, timed for this speed */
#define S_PICKUP(model, pos, t, a, b)     { OP_PICKUP, 0, 0, 0, model, pos, t, a, b }
#define NSTEPS(a) (u8)(sizeof(a) / sizeof((a)[0]))
#define COST_HOME (-1)                     /* not money: you need a safehouse of your own first */

#define DT(d, u, v) 2000 + (d) * 200 + (u), (v)
#define HTS(u, v) DT(NM_D_HEIGHTS, u, v)
#define DWN(u, v) DT(NM_D_DOWNTOWN, u, v)
#define OLD(u, v) DT(NM_D_OLDTOWN, u, v)
#define IND(u, v) DT(NM_D_INDUSTRIAL, u, v)
#define BRK(u, v) DT(NM_D_BROOKSIDE, u, v)
#define SEA(u, v) DT(NM_D_SEASIDE, u, v)
#define CLF(u, v) DT(NM_D_CLIFFSIDE, u, v)
#define GUL(u, v) DT(NM_D_GULL, u, v)
