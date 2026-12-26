#include <cstdio>
#include "../src/prayer.h"
int main(){
  int t[NPRAY];
  for(int d=26; d<=27; d++){ prayerTimes(2026,12,d,-6.1754,106.8272,7,20,t);
    printf("2026-12-%d Jakarta:",d); for(int i=0;i<NPRAY;i++) printf(" %02d:%02d",t[i]/60,t[i]%60); puts(""); }
}
