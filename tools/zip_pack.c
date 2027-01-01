// zip_pack.py's inner loops: nibble codes that depend on the last pixel
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef uint8_t u8;
enum { MAX=32000, FAR=256, LONG=66, TOP=14, ROW=48, HARD=12 };   // ROW: 14 codes of one nibble, 32 of two, 2 unused
// operations: 0 and 104..223 a pixel of that colour; the other bytes are copies. Families: left column, one lower, one higher, anywhere, run
static const int fb[6]={0,24,40,56,80,103}, fm[5]={2,2,2,3,2};
// What a step costs: its nibbles and about the cycles car_unpack_to takes for it. NIB is a nibble's 7 cycles and its room in ROM:
// 64 packs 0.1 MB smaller and unpacks 4% slower, 14 the other way round, 0.3 MB for 1%.
enum { NIB=37, LIT=22, RUN=32, ANY=50, LEFT=42 };
static int op_byte(int k){ return k<103 ? k+1 : k+121; }
typedef struct { int cost, from; short d, len; u8 op, fam; } Node;
static int family_op(int f,int n){ int q=n-fm[f], m=fb[f+1]-fb[f]-1; return op_byte(fb[f]+(q<m?q:m)); }
static int family_ext(int f,int n){ return n-fm[f]>=fb[f+1]-fb[f]-1; }
// p: n pixels; spans: top, end of each of w columns; bits[256][256]: nibbles of every operation after every pixel.
// Counts operations into count (if given), writes the codes into out as nibbles (if given; rows: where code -> op is). Returns nibbles.
int plan(const u8*p,int n,const u8*spans,int w,const u8*bits,uint32_t*count,const u8*rows,const int*row_at,u8*out){
  Node*a=malloc((n+1)*sizeof*a); short*dl=malloc(2*n+2); u8*L=malloc((long)(n+1)*(FAR+1));
  { int r=0,pr=0,pt=0; for(int c=0;c<w;c++){ int t=spans[2*c],e=spans[2*c+1],d=r-pr-(t-pt); for(int y=t;y<e;y++) dl[r+y-t]=d; pr=r; if(e>t) r+=e-t; pt=t; } }
  memset(L,0,FAR+1);
  // L[i*(FAR+1)+d]: how many pixels from i on are like those d before
  memset(L+(long)n*(FAR+1),0,FAR+1);
  for(int i=n-1;i>=0;i--){ u8*l=L+(long)i*(FAR+1),*m=l+FAR+1; int lim=i<FAR?i:FAR; l[0]=0; for(int d=1;d<=FAR;d++) l[d]= d<=lim&&p[i]==p[i-d] ? (m[d]<LONG?m[d]+1:LONG) : 0; }
  for(int i=0;i<=n;i++) a[i].cost=1<<29; a[0].cost=0;
  for(int i=0;i<n;i++){ int cc=a[i].cost; const u8*h=bits+256*(i?p[i-1]:0),*l=L+(long)i*(FAR+1);
#define TRY(q,o,x,dd,f) { int v=cc+NIB*(h[o]+(x))+(f==9?LIT:f==4?RUN+(q):f==3?ANY+(q)*4:LEFT+(q)*4); if(v<a[i+(q)].cost) a[i+(q)]=(Node){v,i,dd,q,o,f}; }
    TRY(1,p[i],0,0,9);
    for(int q=2;q<=l[1];q++){ int o=family_op(4,q); TRY(q,o,2*family_ext(4,q),1,4); }
    for(int j=0;j<3;j++){ int d=dl[i]+(j==1)-(j==2); if(d<2||d>FAR||d>i) continue;      // (one back is a run: the unpacker counts on it)
      for(int q=2;q<=l[d];q++){ int o=family_op(j,q); TRY(q,o,2*family_ext(j,q),d,j); } }
    int best=2; for(int d=2;d<=FAR;d++) if(l[d]>best){ for(int q=best+1;q<=l[d];q++){ int o=family_op(3,q); TRY(q,o,2+2*family_ext(3,q),d,3); } best=l[d]; }
  }
  int total=0;
  if(count||out){ int i=n,k=0; int*at=malloc(4*(n+1)); while(i>0){ at[k++]=i; i=a[i].from; } int pos=0;
    while(k--){ Node*e=&a[at[k]]; int f=e->from, last=f?p[f-1]:0;
      if(count) count[256*last+e->op]++;
      if(out){ int b=bits[256*last+e->op]; const u8*r=rows+ROW*row_at[last];
        if(b>2){ out[pos++]=15; out[pos++]=15; out[pos++]=e->op&15; out[pos++]=e->op>>4; }
        else { int c=0; if(row_at[last]<0) return -1; if(b==1){ while(r[c]!=e->op) c++; out[pos++]=c; } else { c=16; while(r[c]!=e->op) c++; out[pos++]=c/16-1+14; out[pos++]=c&15; } }
        if(e->fam==3){ out[pos++]=(e->d-1)&15; out[pos++]=(e->d-1)>>4; }
        if(e->fam<9&&family_ext(e->fam,e->len)){ int x=e->len-fm[e->fam]-(fb[e->fam+1]-fb[e->fam]-1); out[pos++]=x&15; out[pos++]=x>>4; } } }
    total=pos; free(at); }
  free(a); free(dl); free(L); return total;
}
// the other way round, to check every view; the same steps as car_unpack_to (wallcol.s, render.c)
int unplan(const u8*s,int n,const u8*spans,int w,const u8*rows,const int*row_at,u8*p){   // s: nibbles; returns how many were read
  int k=0,i=0,c=-1,end=0,d=0,r=0,pr=0,pt=0,next=0;
  while(i<n){ const u8*t=rows+ROW*row_at[i?p[i-1]:0]; int a=s[k++],o;
    if(a<14) o=t[a]; else { o=t[16*(a-13)+s[k++]]; if(o==224){ o=s[k]|s[k+1]<<4; k+=2; } }
    if(o==0||o>103){ p[i++]=o; continue; }
    while(i>=end){ c++; int top=spans[2*c],e=spans[2*c+1]; pr=r; r=next; d=r-pr-(top-pt); pt=top; if(e>top) next=r+e-top; end=next; }
    o--; int last=23,dist=d,m=2;
    if(o>=80){ o-=80; last=22; dist=1; } else if(o>=56){ o-=56; m=3; dist=1+s[k]+16*s[k+1]; k+=2; } else if(o>=40){ o-=40; last=15; dist=d-1; } else if(o>=24){ o-=24; last=15; dist=d+1; }
    if(o==last){ o+=s[k]+16*s[k+1]; k+=2; }
    for(o+=m;o--;i++) p[i]=p[i-dist]; }
  return i==n?k:-1; }
// column outlines: bytes v[w], tokens of 1..3 of them; cost[256][...] is a small hash kept by the caller
typedef struct { uint32_t key; int nib; } Tok;      // key: bytes | count << 24
static int find(const Tok*t,int n,uint32_t key){ for(int i=0;i<n;i++) if(t[i].key==key) return i; return -1; }
// toks: 256 rows of 45 (empty: key 0). emit: indices into the row, 1000 = by hand. returns nibbles
int outline(const u8*v,int w,const Tok*toks,int first,int*emit_at,int*emit_len,int*emit_slot){
  int cost[300],from[300],slot[300]; for(int i=0;i<=w;i++)cost[i]=1<<29; cost[0]=0;
  for(int i=0;i<w;i++){ const Tok*t=toks+45*(i?v[i-1]:0x88); uint32_t key=0;
    for(int m=1;m<=3&&i+m<=w;m++){ if(v[i+m-1]==0xF0&&m>1) break; key|=(uint32_t)v[i+m-1]<<8*(m-1); int s=find(t,45,key|m<<24), c;
      if(s>=0) c=first?2:s<14?1:2; else if(first) c=2; else if(m==1) c=4; else continue;
      if(v[i+m-1]==0xF0) c+=4; if(cost[i]+c<cost[i+m]){ cost[i+m]=cost[i]+c; from[i+m]=i; slot[i+m]=s; } if(v[i]==0xF0) break; } }
  int k=0; for(int i=w;i;i=from[i]){ emit_at[k]=from[i]; emit_len[k]=i-from[i]; emit_slot[k++]=slot[i]; }
  for(int a=0,b=k-1;a<b;a++,b--){ int x; 
#define SW(q) x=q[a];q[a]=q[b];q[b]=x;
    SW(emit_at) SW(emit_len) SW(emit_slot) }
  emit_at[k]=-1; return cost[w]; }
