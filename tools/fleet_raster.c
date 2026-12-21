// Orthographic depth buffer. Each triangle carries its paint or wheel tag.
#include <math.h>
#include <stdint.h>
void raster(int w, int h, int n, const float *p, const int *colors, int *out, float *depth) {
    for (int t=0; t<n; t++,p+=9) {
        float ax=p[0],ay=p[1],bx=p[3]-ax,by=p[4]-ay,cx=p[6]-ax,cy=p[7]-ay;
        float det=bx*cy-by*cx;
        if (fabsf(det)<0.00001f) continue;
        int x0=fmaxf(0,fminf(ax,fminf(p[3],p[6])));
        int y0=fmaxf(0,fminf(ay,fminf(p[4],p[7])));
        int x1=fminf(w-1,fmaxf(ax,fmaxf(p[3],p[6])));
        int y1=fminf(h-1,fmaxf(ay,fmaxf(p[4],p[7])));
        for (int y=y0;y<=y1;y++) for(int x=x0;x<=x1;x++) {
            float u=((x-ax)*cy-(y-ay)*cx)/det,v=((y-ay)*bx-(x-ax)*by)/det;
            if (u<-.00001f || v<-.00001f || u+v>1.00001f) continue;
            float z=p[2]+u*(p[5]-p[2])+v*(p[8]-p[2]);
            int k=y*w+x;
            if(z<depth[k]) { depth[k]=z; out[k]=colors[t]; }
        }
    }
}
