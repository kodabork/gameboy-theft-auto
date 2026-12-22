// Build-time shortest path through literal, repeat and LZ choices.
// Matches can overlap. The decoder uses the existing tuning scratch space.
#include <stdint.h>
#include <string.h>
typedef uint8_t byte;
enum { MAX = 32000 };                          // pixels of one view
int encode(const byte *p, int size, byte *out) {
    int head[16384] = {0}, prev[MAX], cost[MAX+1], distance[MAX], span[MAX];
    for (int i = 0; i+2 < size; i++) {
        int hash = (p[i]*307 + p[i+1]*103 + p[i+2]) & 16383;
        prev[i] = head[hash]-1;
        head[hash] = i+1;
    }
    cost[size] = 0;
    for (int i = size-1; i >= 0; i--) {
        cost[i] = 1 + cost[i+1];
        span[i] = 1;
        if (i) {
            for (int n=1; n<=8 && i+n<=size && p[i+n-1]==p[i-1]; n++) {
                if (1+cost[i+n] <= cost[i]) {
                    cost[i]=1+cost[i+n]; span[i]=n; distance[i]=0;
                }
            }
        }
        if (i+2 >= size) continue;
        int best=2, limit=size-i < 34 ? size-i : 34;
        for (int j=prev[i]; j>=0 && i-j<=1024; j=prev[j]) {
            if (p[j+best] != p[i+best]) continue;
            int n=0;
            while (n<limit && p[i+n]==p[j+n]) n++;
            while (best<n) {
                best++;
                if (2+cost[i+best] <= cost[i]) {
                    cost[i]=2+cost[i+best]; span[i]=best; distance[i]=i-j;
                }
            }
            if (best==limit) break;
        }
    }
    int pos=0;
    for (int i=0; i<size; i+=span[i]) {
        if (span[i]==1) out[pos++]=p[i] ? p[i]-104 : 120;
        else if (!distance[i]) out[pos++]=119+span[i];
        else {
            out[pos++]=128+4*(span[i]-3)+((distance[i]-1)>>8);
            out[pos++]=distance[i]-1;
        }
    }
    return pos;
}
