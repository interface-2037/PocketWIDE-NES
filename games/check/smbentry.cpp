// smbentry rom: every level start and every pipe or vine of the ROM: scroll locks, and whether second quest, level number or the hidden 1-up flag
// change the columns
#include <string>
#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <vector>
#include <array>
#include <set>
#include <tuple>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int8_t s8; typedef int16_t s16; typedef int32_t s32;
static u8 rom[32768];
#define VM_ROM(a) (rom[(a)&0x7FFF])
#include "../common/vm6502.h"
typedef std::array<u8,13> Col;
static bool run(u16 pc){ vm_start(pc); for(long i=0;i<2000000;i++){int r=vm_run(24);if(r==0)return true;if(r<0)return false;} return false; }
static std::vector<Col> parse(int area,int world,int page,int h1,int hard,int level,int ncol,std::vector<int>*lock=0,int*end=0){ memset(vram,0,2048); vram[0x750]=area;vram[0x75F]=world;vram[0x75D]=h1;vram[0x76A]=hard;vram[0x75C]=level;vram[0x725]=vram[0x728]=page;vram[0x730]=vram[0x731]=vram[0x732]=0xFF; std::vector<Col> o; if(!run(0x9C22))return o; int col=page*16; u16 data=vram[0xE7]|vram[0xE8]<<8; if(end)*end=0; for(;col<ncol;col++){ int l=vram[0x723]; if(!run(0x93FC))return o; Col c; memcpy(c.data(),vram+0x6A1,13); o.push_back(c); if(lock&&vram[0x723]!=l)lock->push_back(col); if(end&&!*end&&VM_ROM(data+vram[0x72C])==0xFD)*end=col+1; u8 q=(vram[0x726]+1)&15; vram[0x726]=q; if(!q)vram[0x725]++; vram[0x6A0]=(vram[0x6A0]+1)&31; } return o; }
int main(int c,char**v){ FILE*f=fopen(v[1],"rb"); fseek(f,16,0); if(fread(rom,1,32768,f)!=32768)return 1; fclose(f); auto g=[&](int a){return (int)VM_ROM(a);};
 std::set<std::tuple<int,int,int>> ent; int cnt[4]={3,22,3,6}; // entrances: levels, then every pipe or vine
 static const int hof=0x9D28-0; (void)hof; for(int w=0;w<8;w++){int o=g(0x9CB4+w),e=w<7?g(0x9CB4+w+1):36;for(int k=o;k<e;k++)ent.insert({g(0x9CBC+k)&0x7F,w,0});}
 for(int i=0;i<34;i++){int p=g(0x9CE4+i)|g(0x9D06+i)<<8; for(int q=0;q<128&&g(p)!=0xFF;q++){ if((g(p)&15)!=14){p+=2;continue;} int to=g(p+1)&0x7F,pg=g(p+2)&31,w=g(p+2)>>5; ent.insert({to,w,pg}); p+=3; }}
 printf("%zu entrances\n",ent.size());
 for(auto&t:ent){ int a,w,p; std::tie(a,w,p)=t; std::vector<int> lk; int end; int N=(p+16)*16; auto full=parse(a,w,0,1,0,0,N,&lk,&end); auto ent1=parse(a,w,p,1,0,0,N); auto mine=p?parse(a,w,p-1,1,0,0,N):full; int off=p?(p-1)*16:0; int dl=0,dr=0,dg=0; std::string s; for(int k=off;k<N&&k-off<(int)mine.size();k++){ if(k<p*16){ if(k>=p*16-12&&mine[k-off]!=full[k]){dl++;char b[20];snprintf(b,20," L%d",k-p*16);s+=b;} } else if(mine[k-off]!=ent1[k-p*16]){dr++;char b[20];snprintf(b,20," R%d",k-p*16);s+=b;} } 
  int dh=0,dv=0,d1=0; auto H=parse(a,w,p,1,1,0,N); for(size_t k=0;k<H.size();k++)dh+=H[k]!=ent1[k]; for(int L=1;L<5;L++){auto V=parse(a,w,p,1,0,L,N);for(size_t k=0;k<V.size();k++)dv+=V[k]!=ent1[k];} auto O=parse(a,w,p,0,0,0,N); for(size_t k=0;k<O.size();k++)d1+=O[k]!=ent1[k];
  printf("area %02X world %d page %2d: end col %d, locks",a,w+1,p,end); for(int l:lk)printf(" %d",l); printf("; left of start differs %d, right %d%s; hard mode %d, level number %d, hidden 1-up %d\n",dl,dr,s.c_str(),dh,dv,d1); } }
