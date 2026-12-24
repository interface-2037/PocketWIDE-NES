// smbmap rom: runs the area parser of the ROM on the 6502 of the package, offline. For every area and page: does a decode that starts one or two
// pages before the page give the same columns as one from page 0? (what a state load or a halfway start shows)
#include <string>
#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <vector>
#include <array>
#include <set>
#include <map>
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
 std::set<std::pair<int,int>> aw; for(auto&t:ent)aw.insert({std::get<0>(t),std::get<1>(t)});
 // halfway starts
 std::vector<int> nyb; for(int k=0;k<16;k++)nyb.push_back(g(0x91BD+k)); printf("halfway table:");for(int q:nyb)printf(" %02X",q);printf("\n");
 std::map<int,std::map<std::array<int,3>,int>> res; long tot=0,bad=0; for(auto&q:aw){ int a=q.first,w=q.second; int end; parse(a,w,0,0,0,0,512,0,&end); if(!end)end=400; auto full=parse(a,w,0,0,0,0,end+60); for(int p=1;p*16<end;p++){ auto m=parse(a,w,p-1,0,0,0,end+60); auto m2=parse(a,w,p>1?p-2:0,0,0,0,end+60); for(int B:{1,2})for(int k=p*16-12;k<(int)full.size();k++){ int st=std::max(0,p-B); auto&mm=B==1?m:m2; int off=st*16; if(k-off>=(int)mm.size())break; tot++; if(mm[k-off]!=full[k]){bad++; res[B][{a,w,p}]++;} } } }
 for(int B:{1,2}){printf("start %d page(s) back: ",B);for(auto&r:res[B])printf("%02X/w%d p%d:%d  ",r.first[0],r.first[1]+1,r.first[2],r.second);printf("\n");} }
