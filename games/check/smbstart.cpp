// smbstart rom [v] (build: g++ -O2 -std=c++17 -fpermissive -w -I ../common smbstart.cpp) : the package's own level reader (games/smb/smb.c itself, built for this machine) from every start there is, looking for one
// that never finishes ("never wide") as well as for wrong columns.
//  1 every area in every world, from every page: finishes, in how many slices, and gives the columns a read from page 0 gives, from 16 columns
//    after the start page on (what is in view then)
//  2 every way in (level starts, pipes, vines, halfway starts, coin rooms), as pkg_main starts it: finishes, and gives the columns the game's own
//    parser gives when it starts at that page
//  3 every camera column of a state load; the turn of a castle maze (redo) from every page
#include <string>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>
#include <array>
#include <set>
#include <tuple>
#include <algorithm>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int8_t s8; typedef int16_t s16; typedef int32_t s32;
static u8 rom[32768+8192]; static u32 tmap_[65536], io_[4096], chr_[0x4000], font_[4096]; static u8 nt_[4096];
#define PK_H
#define ROMP rom
#define TMAP ((volatile u32*)tmap_)
#define HW_IO ((volatile u32*)io_)
#define HW_CHR ((volatile u32*)chr_)
#define NT8 ((volatile u8*)nt_)
enum { IO_FRAME, IO_LOADS, IO_SNAPCNT, IO_LINE, IO_STATUS, IO_COMMIT, IO_HUD, FW_W = 640, FW_W_HH = 400, FW_H = 360 };
static u32 cap_12(){return 0;} static u32 cap_34(){return 0;} static u32 cap_56(){return 0;} static u32 cap_78(){return 0;} static u32 cap_9ab(){return 0;} static u32 cap_area(){return 0;}
static void tput(u32 c,u32 r,u32 v){tmap_[(r&255)<<8|(c&255)]=v;} static void view_commit(int,int,int,int,int){} static u32 hudbox(int,int){return 0;}
#include "../smb/smb.c"
typedef std::array<u8,13> Col; typedef std::vector<Col> Cols;
static long maxone=0,maxall=0; static int retr=0;
// n columns from start page p on, as pkg_main would have them; first: the column of out[0]. Empty: never finished
static Cols pk(int a,int w,int p,int h,int n,int*first,bool redo_=false,long cap=20000){ dec_start(a,w,p,h); if(redo_){redo=1;dec_ok=1;paint_from=p*16;} Cols o; long s=0,since=0; retr=0; u32 lo=ring_lo; long tot=0; while((int)o.size()<n){ u32 d=dec_col; pnt=dec_col; dec_slice(1<<30); tot++; since++; if(ring_lo!=lo){lo=ring_lo;o.clear();retr++;since=0;} else if(dec_col!=d){ if(dec_col==0x4000){ Col c;memcpy(c.data(),ring[d&127],13);o.push_back(c);break;} Col c; memcpy(c.data(),ring[d&127],13); if(o.empty())maxall=std::max(maxall,tot); o.push_back(c); maxone=std::max(maxone,since); since=0; } if(++s>cap+n*40L){ *first=lo; return o.empty()?o:Cols(); } } *first=lo; return o; }
static bool run(u16 pc){ vm_start(pc); for(long i=0;i<200000;i++){int r=vm_run(24);if(r==0)return true;if(r<0)return false;} return false; }
static Cols game(int a,int w,int p,int h,int n){ memset(vram,0,2048); vram[0x750]=a;vram[0x75F]=w;vram[0x75D]=h;vram[0x725]=vram[0x728]=p;vram[0x730]=vram[0x731]=vram[0x732]=0xFF; Cols o; if(!run(0x9C22))return o; while((int)o.size()<n){ if(!run(0x93FC))return Cols(); Col c;memcpy(c.data(),vram+0x6A1,13);o.push_back(c); u8 q=(vram[0x726]+1)&15;vram[0x726]=q;if(!q)vram[0x725]++;vram[0x6A0]=(vram[0x6A0]+1)&31; } return o; }
static int g(int a){return VM_ROM(a);}
static int endcol(int a,int w){ memset(vram,0,2048);vram[0x750]=a;vram[0x75F]=w;vram[0x730]=vram[0x731]=vram[0x732]=0xFF;run(0x9C22);u16 d=vram[0xE7]|vram[0xE8]<<8;for(int k=0;k<600;k++){if(!run(0x93FC))return 0;u8 q=(vram[0x726]+1)&15;vram[0x726]=q;if(!q)vram[0x725]++;vram[0x6A0]=(vram[0x6A0]+1)&31;if(VM_ROM(d+vram[0x72C])==0xFD)return k+1;}return 600;}
int main(int c,char**v){ FILE*f=fopen(v[1],"rb"); fseek(f,16,0); if(!f||fread(rom,1,32768,f)!=32768)return 1; fclose(f); bool V=c>2;
 static const int cnt[4]={3,22,3,6}; std::vector<int> areas; for(int t=0;t<4;t++)for(int k=0;k<cnt[t];k++)areas.push_back(t<<5|k);
 long n=0,never=0,wrong=0,back=0,cols=0; int far=0;
 for(int a:areas)if(a!=0x42)for(int w=0;w<8;w++)for(int h=0;h<2;h++){ int end=endcol(a,w),last=(end+30)/16; Cols full=game(a,w,0,h,(last+3)*16+16); for(int p=0;p<=last;p++){ for(int rd=0;rd<2;rd++){ int lo; Cols m=pk(a,w,p,h,48,&lo,rd); n++; if(m.empty()){never++;if(V&&!w&&!h)printf("  never: area %02X page %d%s\n",a,p,rd?" after a wrong turn":"");continue;} if(retr){back++;far=std::max(far,p-lo/16);} bool ok=true; for(size_t k=0;k<m.size();k++){int q=lo+(int)k; if((p&&q<p*16+16)||q>=(int)full.size())continue; cols++; if(m[k]!=full[q]){ if(ok&&V&&!h)printf("  wrong: area %02X world %d page %d column %d\n",a,w+1,p,q); ok=false;}} if(!ok)wrong++; } } }
 printf("every area, world and page: %ld starts, %ld never finish, %ld differ from a read from page 0 (%ld columns compared); %ld went back, at most %d pages\n",n,never,wrong,cols,back,far);
 printf("slowest column %ld slices, slowest first column with the way back %ld\n",maxone,maxall);
 std::set<std::tuple<int,int,int,std::string>> e; // as in the ROM
 for(int w=0;w<8;w++){int o=g(0x9CB4+w),l=0;for(int k=o;k<(w<7?g(0x9CB4+w+1):36);k++){int a=g(0x9CBC+k)&0x7F;e.insert({a,w,0,"level start"});if(a==0x29)continue;int b=g(0x91BD+w*2+(l>>1)),h=l&1?b&15:b>>4;if(h)e.insert({a,w,h,"halfway start"});l++;}}
 for(int i=0;i<34;i++){int p=g(0x9CE4+i)|g(0x9D06+i)<<8;for(int q=0;q<128&&g(p)!=0xFF;q++){if((g(p)&15)!=14){p+=2;continue;}int a=g(p+1)&0x7F;e.insert({a,g(p+2)>>5,g(p+2)&31,a==0x42?"coin room":"pipe or vine"});p+=3;}}
 long en=0,enever=0,ewrong=0,first=0; for(auto&t:e){int a,w,p;std::string k;std::tie(a,w,p,k)=t;for(int h=0;h<2;h++){en++; int s=a==0x42?p:(int)before(p<<4),lo; int N=a==0x42?16:64; Cols m=pk(a,w,s,h,N,&lo); if(m.empty()){enever++;printf("  never: area %02X world %d page %d, %s, read from page %d\n",a,w+1,p,k.c_str(),s);continue;} if(retr&&!h)printf("  went back: area %02X world %d page %d, %s, from page %d to %d\n",a,w+1,p,k.c_str(),s,lo/16); Cols G=game(a,w,p,h,48); int d=0,at=0; if(G.empty())printf("  the game itself never finishes: area %02X page %d %s\n",a,p,k.c_str()); for(size_t q=0;q<m.size();q++){int x=lo+(int)q-p*16;if(x>=0&&x<(int)G.size()&&m[q]!=G[x]){if(!d)at=x;d++;}} if(d==1&&!at)first++; else if(d){ewrong++;printf("  differs: area %02X world %d page %d, %s: %d columns from %d on\n",a,w+1,p,k.c_str(),d,at);} } }
 printf("every way in: %ld starts, %ld never finish, %ld differ from the game's own start there (%ld in the first column only: the view takes that one from the game)\n",en,enever,ewrong,first);
 long ln=0,lnever=0,lwrong=0,lslow=0; for(int a:areas){ if(a==0x42)continue; int end=endcol(a,0); Cols full=game(a,0,0,0,end+80); for(int x=0;x<=end;x++){ ln++; int lo; int s=x<16?0:(int)before(x); int need=x+8+20+1; Cols m=pk(a,0,s,0,need-s*16+48,&lo); if(m.empty()){lnever++;continue;} (void)lslow; int from=std::max(0,x-12); if(lo>from){lwrong++;continue;} for(int q=from;q<need&&q<(int)full.size();q++)if(m[q-lo]!=full[q]){lwrong++;break;} } }
 printf("a load at every camera column: %ld, %ld never finish, %ld wrong\n",ln,lnever,lwrong); return never||wrong||enever||ewrong||lnever||lwrong; }
