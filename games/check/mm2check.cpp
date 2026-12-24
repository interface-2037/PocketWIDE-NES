// mm2check rom pkg fw stage(0-13) frames : a forced walk through a whole stage. env HH handheld, SHOTS="f,f" after the stage starts, FROM=n start at checkpoint n, V
// The player is carried right in the air and every room change is asked for where the room table says one is.
#include "chk.h"
#include <set>
struct M:Chk{ int st=0; bool started=false; int from=0; bool walk=true; long end=-1; int hist=0; std::set<int> pagesseen; long trans=0; int boss=0;
 // LAG=n: about every n-th frame the game's own work (not its NMI) runs slower, so it takes two or more frames
 // (its catch-up sound call, bank 12 from $C022, is left at full speed: slowed to a whole frame it would be cut into by the next NMI, which then
 // leaves the wrong bank in and crashes the game)
 long lagn=0,lagw=0,burn=0,longest=0,cur=0; int lagev=getenv("LAG")?atoi(getenv("LAG")):0; bool innmi=false; u32 rs=getenv("SEED")?atoi(getenv("SEED")):4711; u32 rnd(){rs=rs*1664525+1013904223;return rs>>8;}
 void slow(u16 pc){ if(pc==0xCFF0){innmi=true; if(n.ram[0x1D]&&started){lagn++;cur++;if(cur>longest)longest=cur;if(vshow)lagw++;}else cur=0;} else if(pc==0xD0D6)innmi=false; if(!lagev||!started)return; u16 top=n.ram[0x1FE]|n.ram[0x1FF]<<8; if(pc==0xC07F&&burn<=0&&(n.m_prg&15)==14&&top>=0x8100&&top<0x8268&&rnd()%lagev==0)burn=3000+rnd()%70000; if(burn>0&&!innmi&&(n.m_prg&15)!=12&&!(pc>=0xC000&&pc<0xC051)&&!(pc>=0xC07F&&pc<0xC0D7)){n.tick(8);burn-=8;} }
 struct T{u16 pc;u8 b,sp,nm;int line;}; T ring[400]; int ri=0; void dumpr(){ for(int i=0;i<400;i++){auto&t=ring[(ri+i)%400];printf("%04X.%X s%02X l%d%s ",t.pc,t.b,t.sp,t.line,t.nm?"n":"");if(i%8==7)printf("\n");} }
 struct Q{long f;int l;u16 pc;int a;u8 d,b,nm;}; Q qr[60]; int qi=0; void ram_w(u16 a,u8 d)override{ Chk::ram_w(a,d); if(a==0x29||a==0x68||a==0x69||a==0x67){qr[qi++%60]={n.frame,n.line,n.pc,a,d,(u8)(n.m_prg&15),(u8)innmi};qi%=60;} }
 void exec(u16 pc)override{ if(pc==0xFFFF)for(int i=0;i<60;i++){auto&q=qr[(qi+i)%60];printf("f%ld l%d pc %04X bank %X %s $%02X=%02X\n",q.f,q.l,q.pc,q.b,q.nm?"nmi":"   ",q.a,q.d);} if(getenv("RING")){static bool d=false; ring[ri++%400]={pc,(u8)(n.m_prg&15),n.sp,(u8)innmi,n.line}; ri%=400; if(!d&&pc==0xFFFF){d=true;dumpr();}} slow(pc); if(pc<0x8000||pc>=0xC000||(n.m_prg&15)!=14)return; u8*r=n.ram;
  if(pc==0x8079&&!started){poke(0x2A,st);started=true;}
  if(pc==0x80D2&&from&&started){poke(0xB0,from);}
  if(!started)return;
  if((pc==0x8196||pc==0x8248)&&walk){ poke(0x6C0,0x1C); int pg=r[0x20]; pagesseen.insert(pg); const u8*k=&cart.prg[(st&7)*0x4000+0x3400]; int f=k[r[0x38]]; if(pg==r[0x15]&&r[0x1F]==0&&n.frame>lt+20){ int w=f&0x40?3:f&0x80?1:f&0x20?2:0; if(w){poke(0x4A0,w==3?0xE0:w==1?0x18:0x60);poke(0x37,w);trans++;lt=n.frame;} else if(end<0)end=n.frame; } }
  if((pc==0x8DF5||pc==0x8E65)&&walk&&end<0){n.pc=0x8E64;return;}
  if((pc==0x8181||pc==0x8236)&&walk&&end<0&&r[0x2C]>=1){ if(scrf!=n.frame){ scrf=n.frame; if(r[0x20]!=r[0x15]){ r[0]=spd; u16 q=pc-1; n.push(q>>8);n.push(q&255); n.pc=0x8E00; return; } }
    int x=(r[0x20]<<8|r[0x1F])+0xA0; poke(0x440,x>>8);poke(0x460,x&255);poke(0x4B,0x20);poke(0x4A0,0x40);poke(0xF9,0);poke(0x660,0);poke(0x640,0); } }
 long scrf=-1,lt=0; int spd=getenv("SPD")?atoi(getenv("SPD")):2;
 bool vshow0=true; };
static M K;
int main(int c,char**v){ K.tcam=[]{return (long)K.n.ram[0x20]<<8|K.n.ram[0x1F];}; K.load(v[1],v[2],v[3],!getenv("HH")); K.st=atoi(v[4]); long F=atol(v[5]); K.from=getenv("FROM")?atoi(getenv("FROM")):0; char tg[40];snprintf(tg,40,"mm%d",K.st);K.tag=tg; std::map<long,int> sh; if(getenv("SHOTS"))for(char*q=strtok(strdup(getenv("SHOTS")),",");q;q=strtok(0,","))sh[atol(q)]=1; bool V=getenv("V");
 std::map<std::pair<int,int>,u16> pred; std::map<std::pair<int,int>,int> seen; long okc=0,badc=0; std::map<std::pair<int,int>,int> badpg; long t0=-1; int lp=-1,lr=-1; bool was=false; long normal=0,wide=0;
 while(K.n.frame<F&&!(K.end>=0&&K.n.frame>K.end+(getenv("KILL")?2400:getenv("TELE")?2600:500))){ long f=K.n.frame; u8*r=K.n.ram; K.n.joy[0]=((f>=300&&f<310)||(f>=420&&f<430)||(f>=540&&f<550)||(f>=700&&f<710)||(f>=960&&f<970))?0x10:(f>=900&&f<906)?0x08:0; int top=r[0x1FE]|r[0x1FF]<<8; bool in=top>=0x8171&&top<0x8268; if(in&&t0<0)t0=f;  if(t0<0&&f>1400&&K.st>=8&&top<0x8128&&(f/16&1))K.n.joy[0]=0x10;
  if(t0>=0&&sh.count(f-t0)){char p[200];snprintf(p,200,"/root/w/tmp/v_%s_%05ld.ppm",tg,f-t0);K.wantshot=p;}
  { bool mv=r[0x22]||r[0x37]; static int hold=0; hold=mv?3:hold?hold-1:0; K.skip=hold?std::function<bool(int,int)>([](int x,int y){return y>=224||y<16;}):nullptr; }
  if(getenv("KILL")&&K.end>=0){ static bool dn=false; if(!dn&&K.n.frame>K.end+260&&r[0xB1]>=1){dn=true;K.poke(0x5AA,1);printf("beaten at f%ld\n",f);} static long ks=K.end; for(long q:{300L,500L,700L,1000L,1500L,2000L})if(f==ks+q){char p[200];snprintf(p,200,"/root/w/tmp/k_%s_%05ld.ppm",tg,q);K.wantshot=p;} }
  if(getenv("TELE")&&K.st==12&&K.end>=0){ int k=atoi(getenv("TELE")); long q=f-K.end; if(q==90)K.poke(0xBC,getenv("LAST")?0xFF&~(1<<(k-1)):0); if(q==100){K.poke(0xBA,k);K.poke(0xAD,0x7C);} if(q==600)K.poke(0x5AA,1); if(q==900&&r[0x20]==0x19)K.poke(0xAD,0x7D); if(q==1300&&getenv("LAST"))K.poke(0xAD,0x7E); static int l2=-1,lb=-1; if(r[0x2A]!=l2||r[0xB1]!=lb){printf("  +%ld 2A=%02X B1=%02X page %02X show %d top %02X%02X\n",q,r[0x2A],r[0xB1],r[0x20],K.vshow,r[0x1FF],r[0x1FE]);l2=r[0x2A];lb=r[0xB1];} for(long z:{90L,130L,400L,915L,930L,1100L,1290L,1330L,1420L,1700L})if(q==z){char p[200];snprintf(p,200,"/root/w/tmp/k_t%d%s_%05ld.ppm",k,getenv("NAME")?getenv("NAME"):"",z);K.wantshot=p;} }
  K.frame(); if(in){if(K.vshow)wide++;else normal++;}
  if(getenv("T")&&f>=atol(getenv("T"))&&f<atol(getenv("T"))+50)printf("  t%ld 22 %02X 37 %02X 20 %02X.%02X F.s %02X %02X vy %d bad %ld\n",f,r[0x22],r[0x37],r[0x20],r[0x1F],K.F.s[3],K.F.s[4],K.vvy,K.badA);
  if(V&&(r[0x38]!=lr||K.vshow!=was)){printf("f%ld room %02X page %02X.%02X y %02X 14-15 %02X-%02X B1 %02X 2C %02X show %d top %04X\n",f,r[0x38],r[0x20],r[0x1F],r[0x22],r[0x14],r[0x15],r[0xB1],r[0x2C],K.vshow,top);lr=r[0x38];was=K.vshow;}
  if(K.vshow&&in){ // cells of the view outside the NES picture: remember; inside for 3 frames: compare with the nametable
   int ox=K.vvx>>3,oy=K.vvy>>3; int sx=K.vvx+K.vcx,sy=K.vvy+K.vcy; bool still=r[0x22]==0&&K.n.ram[0x37]==0;
   for(int y=0;y<45;y++)for(int x=0;x<K.W/8;x++){ int X=(ox+x)*8,Y=(oy+y)*8; std::pair<int,int> k(ox+x,oy+y); bool ins=X>=sx&&X+8<=sx+256&&Y>=sy&&Y+8<=sy+240; if(!ins){ if(X+8<=sx-8||X>=sx+264||Y+8<=sy||Y>=sy+240)if(!seen.count(k))pred[k]=K.tmap[((oy+y)&255)<<8|((ox+x)&255)]; }
     else if(still&&++seen[k]==6){ auto it=pred.find(k); if(it!=pred.end()){ int px=(X-sx+(r[0x1F]|(r[0x20]&1)<<8))&511,py=Y-sy; int nt=(px>>8)<<10,tx=(px&255)>>3,ty=py>>3; u8 t=K.n.ci[nt+ty*32+tx],a=K.n.ci[nt+0x3C0+(ty>>2)*8+(tx>>2)]>>((ty&2)<<1|(tx&2))&3; if(it->second==(a<<8|t))okc++;else{badc++; if(badpg[{r[0x20],ty>>2}]++==0&&V)printf("   page %02X.%02X cell %d,%d painted %03x game %03x\n",r[0x20],r[0x1F],tx,ty,it->second,a<<8|t);} pred.erase(it);} } } }
 }
 if(K.lagn)printf("   %ld slow frames, %ld while wide, longest %ld in a row\n",K.lagn,K.lagw,K.longest); K.truthreport(); if(K.cut)printf("   NES picture cut off in %ld frames\n",K.cut); printf("stage %d: %zu pages, %ld room changes, end %ld; frames wide %ld normal %ld; A %ld frames %ld bad (%ld px), %ld/%ld skipped; ahead: %ld cells right, %ld different in",K.st,K.pagesseen.size(),K.trans,K.end,wide,normal,K.framesA,K.badA,K.badpx,K.palframes,K.chrframes,okc,badc); std::set<int> bp;for(auto&b:badpg)bp.insert(b.first.first);for(int p:bp)printf(" %02X",p);printf(" ; missed %ld sp %08x fault %d last top %02X%02X\n",K.misscommit,K.lowsp,K.F.fault,K.n.ram[0x1FF],K.n.ram[0x1FE]); }
