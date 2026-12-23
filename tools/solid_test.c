/* solid_test: nothing may end up inside a wall or slide along one. Build from src/ like playthrough (tools/playthrough.sh), run from src/.
   1) 12,000 drives from random streets in random directions, 2) every parked car can be driven away, 3) leaning on walls.  */
#include <math.h>
#include "game.c"
unsigned char tex_pixels[1 << 24];
static int depth(int x,int y){ int d=0; while(d<200&&world_point_blocked(x,y,-d)) d++; return d; }
static int drv(double x,double y,int h,double v,int show){ for(int i=1;i<ncars;i++) cars[i].active=0; Car*c=&cars[0]; memset(c,0,sizeof *c); c->active=1; c->model=CAR_COUPE_BLUE; c->x=(int)(x*4096); c->y=(int)(y*4096); c->head=Q8(h); pl.in_car=0; c->vx=(int)(v*4096)*icos(h)/16384; c->vy=(int)(v*4096)*isin(h)/16384; c->speed=v*4096; c->kx=c->ky=c->spin=0;
 int in=0,mx=0; for(int f=0;f<150;f++){ c->dmg=0; drive(c,KEY_A,546); move_car(c,546); int cx=c->x>>8,cy=c->y>>8; if(world_point_blocked(cx,cy,-M(0.1))){in++; if(in>mx)mx=in;} else in=0; if(show==1&&f%15==0||show==2&&in>0&&in<12) printf("  f%d %.1f,%.1f v %.1f h %d in %d depth %d dt-moved %.1f,%.1f\n",f,c->x/4096.,c->y/4096.,c->speed/4096.,c->head>>8,in,depth(cx,cy),c->vx/4096.,c->vy/4096.);} return mx; }
static int drives(void){
 
 /* everywhere: from random road points, drive at random headings; count time with the car's middle inside something solid */
 int bad=0,n=0; for(int t=0;t<12000;t++){ const NmSeg*s=&nm_segs[rnd()%NM_N_SEGS]; int h=rnd()&4095; int v=rnd()%30; int m=drv(s->mx/16.,s->my/16.,h,v,0); n++; if(m>=15){ bad++; if(bad<=3) drv(s->mx/16.,s->my/16.,h,v,2); if(bad<=12) printf("stuck inside: from %d,%d heading %d for %d frames, at %d,%d ground %d\n",s->mx>>4,s->my>>4,h,m,cars[0].x>>12,cars[0].y>>12,ground_mat(cars[0].x>>8,cars[0].y>>8)); } }
 printf("%d drives, %d end inside something\n",n,bad); return bad; }
/* get into each parked car the way the game parks them, all over town, and try to drive off: gas ahead, then reverse, with steering */
static int parked(void){ int n=0,stuck=0,in=0; for(int t=0;t<2500;t++){ const NmSeg*s=&nm_segs[rnd()%NM_N_SEGS]; pl.in_car=-1; pl.x=Q8(s->mx); pl.y=Q8(s->my); for(int i=1;i<ncars;i++) cars[i].active=0; for(int k=0;k<60;k++) recycle_parked();
  for(int i=21;i<50;i+=7){ if(!cars[i].active) continue; Car save[MAX_CARS]; memcpy(save,cars,sizeof(Car)*ncars); Car*c=&cars[i]; pl.in_car=i; c->ai=AI_NONE; int x0=c->x,y0=c->y,far=0,ins=0;
   for(int f=0;f<420;f++){ int k=(f/70)%6; static const u16 ks[6]={KEY_A,KEY_B|KEY_LEFT,KEY_A|KEY_RIGHT,KEY_B|KEY_RIGHT,KEY_A|KEY_LEFT,KEY_B}; drive(c,ks[k],546); move_car(c,546); pl.x=c->x; pl.y=c->y; n_near=0; for(int q=0;q<ncars;q++) if(cars[q].active) near_cars[n_near++]=q; car_car_collisions(); c->dmg=0; if(world_point_blocked(c->x>>8,c->y>>8,-M(0.1))) ins++; int d=dist_approx((c->x-x0)>>8,(c->y-y0)>>8); if(d>far) far=d; if(far>M(8)) break; }
   n++; if(far<M(3)){ stuck++; if(stuck<9) printf("cannot get out: %d,%d head %d model %d (%.1f m)\n",x0>>12,y0>>12,save[i].head>>8,c->model,far/16.); } if(ins>10){ in++; if(in<9) printf("inside %d frames: %d,%d\n",ins,x0>>12,y0>>12);} memcpy(cars,save,sizeof(Car)*ncars); pl.in_car=-1; } }
 printf("%d parked cars tried, %d cannot get out, %d inside something\n",n,stuck,in); return stuck + in; }
static int lean(void){ pl.in_car=-1; for(int i=0;i<ncars;i++) cars[i].active=0; for(int i=0;i<MAX_PEDS;i++) peds[i].active=0; n_near=0;
 int n=0,bad=0; double sum=0,mx=0;
 for(int t=0;t<200000&&n<600;t++){ int x=rnd()%NM_UNITS,y=((rnd()<<4)^rnd())%NM_UNITS; if(world_point_blocked(x,y,M(1.5))) continue;
  int h=rnd()&4095, hit=0; int px=x,py=y; for(int s=0;s<20;s++){ px=x+((icos(h)*M(1)*s)>>15); py=y+((isin(h)*M(1)*s)>>15); if(world_point_blocked(px,py,0)){hit=1;break;} } if(!hit) continue;
  int wx=px,wy=py; if(!world_collide(&wx,&wy,M(0.4))) continue; int nrm=(int)lrint(atan2(push_y,push_x)*2048/M_PI)&4095;
  pl.head=Q8((nrm+2048)&4095); pl.x=Q8(px+((icos(nrm)*M(1.2))>>14)); pl.y=Q8(py+((isin(nrm)*M(1.2))>>14)); foot_v=foot_w=spin_left=knock_x=knock_y=0;
  for(int i=0;i<45;i++) walk(KEY_UP,546); int x0=pl.x,y0=pl.y; for(int i=0;i<60;i++) walk(KEY_UP,546);
  double d=hypot((pl.x-x0)/4096.,(pl.y-y0)/4096.)/2; n++; sum+=d; if(d>mx)mx=d; if(d>0.5)bad++; }
 printf("%d walls: sideways %.2f m/s on average, most %.2f, over half a metre a second on %d\n",n,sum/n,mx,bad); return sum/n > 0.1; }
int main(void)
{
    nm_init(); game_init();
    int bad = drives() + parked() + lean();
    puts(bad ? "FAILED" : "nothing sticks, nothing slides");
    return bad != 0;
}
