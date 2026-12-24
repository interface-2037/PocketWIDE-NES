// smbcheck rom pkg fw [area world] : visits every area of SMB by poking the area pointer, pushes the scroll along, and checks
//  A  every pixel of the NES screen inside the wide picture, against the NES's own picture
//  B  every tile column the program painted ahead, against what the game draws when the column scrolls in
#include "cosim.h"
#include <map>
#include <set>
#include <array>
#include <functional>
struct Chk : Core {
  #include "truth.inc"
  long garbage=-1, cut=0, waits=0, waitmax=0;
  u8 nes[256*240]; long framesA=0,badA=0,badpx=0; std::map<long,std::array<u16,26>> pred; long colsB=0,badB=0; int shotn=0; std::string tag; bool verbose=true; long lastbad=-1,coinpx=0; long firstshow=-1; int mism_shots=0;
  u8 pal0[16]; long palframes=0; void grab(){ if(tr)memcpy(bg0,n.bgpix,sizeof bg0); memcpy(pal0,n.pal,16); for(int i=0;i<256*240;i++)nes[i]=n.pix[i]&63; }
  void line(int l)override{ Core::line(l); if(l==240)grab(); }
  void onview()override{ Core::onview(); truth(); if(vshow&&(vcx<0||vcx+256>W))cut++; check(); }
  long check(){ // called at end of view
    if(!vshow||n.frame==garbage)return 0; if(memcmp(pal0,n.pal,16)){palframes++;return 0;} long bad=0; int x0=vcx,y0=vcy; int bx=999,by=999,ex=-1,ey=-1; for(int y=0;y<240;y++)for(int x=0;x<256;x++){int X=x0+x,Y=y0+y;if(X<0||X>=W||Y<0||Y>=360)continue;u8 q=vidx[Y*640+X]; if(y>=24&&y<32&&x>=88&&x<104){if(NESPAL[q&63]!=NESPAL[nes[y*256+x]])coinpx++;continue;} if((q&0x80)||NESPAL[q&63]!=NESPAL[nes[y*256+x]]){bad++;if(x<bx)bx=x;if(x>ex)ex=x;if(y<by)by=y;if(y>ey)ey=y;}}
    framesA++; if(bad){badA++;badpx+=bad; if(verbose&&badA<6)printf("   A frame %ld bad %ld px box %d-%d,%d-%d\n",n.frame,bad,bx,ex,by,ey); if(mism_shots<2){mism_shots++;char p[200];snprintf(p,200,"/root/w/tmp/bad_%s_%ld.ppm",tag.c_str(),n.frame);shot(p); std::vector<u32> o(256*240);for(int i=0;i<256*240;i++)o[i]=NESPAL[nes[i]&63];snprintf(p,200,"/root/w/tmp/bad_%s_%ld_nes.ppm",tag.c_str(),n.frame);write_ppm(p,256,240,o);} } return bad; }
};
#include <array>
static Chk K;
int main(int c,char**v){ K.load(v[1],v[2],v[3],!getenv("HH")); K.ownskip=32; static NesState s0; 
  // to the title and into the game
  while(K.n.frame<60)K.frame(); K.n.joy[0]=0x10; for(int i=0;i<4;i++)K.frame(); K.n.joy[0]=0; while(K.n.ram[0x770]!=1)K.frame(); K.n.ram[0x772]=0;K.ram_w(0x772,0);
  static Core base; long tot=0; struct Snap{Nes n;RvState R;FeedState F;u8 fw[24576],prgc[0x20000],chrc[0x10000];u16 tmap[65536];u8 fb[65536];u64 last;}; static Snap S; auto save=[&]{S.n=K.n;S.R=K.R;S.F=K.F;memcpy(S.fw,K.fw,sizeof S.fw);memcpy(S.prgc,K.prgc,sizeof S.prgc);memcpy(S.chrc,K.chrc,sizeof S.chrc);memcpy(S.tmap,K.tmap,sizeof S.tmap);memcpy(S.fb,K.fb,sizeof S.fb);S.last=K.last;}; auto rest=[&]{K.n=S.n;K.R=S.R;K.F=S.F;memcpy(K.fw,S.fw,sizeof S.fw);memcpy(K.prgc,S.prgc,sizeof S.prgc);memcpy(K.chrc,S.chrc,sizeof S.chrc);memcpy(K.tmap,S.tmap,sizeof S.tmap);memcpy(K.fb,S.fb,sizeof S.fb);K.last=S.last;}; save();
  std::vector<std::array<int,3>> jobs; if(c>5&&getenv("PAGES")){for(int p=0;p<7;p++)jobs.push_back({(int)strtol(v[4],0,16),atoi(v[5]),p});} else if(c>5)jobs.push_back({(int)strtol(v[4],0,16),atoi(v[5]),c>6?atoi(v[6]):0}); else { const u8*R=K.cart.prg.data(); auto g=[&](int a){return R[a-0x8000];}; std::set<int> seen; for(int w=0;w<8;w++){int o=g(0x9CB4+w),e=w<7?g(0x9CB4+w+1):36;for(int k=o;k<e;k++){int a=g(0x9CBC+k);jobs.push_back({a,w,0});seen.insert(a&0x7F);}} int cnt[4]={3,22,3,6}; for(int t=0;t<4;t++)for(int k=0;k<cnt[t];k++){int a=t<<5|k;if(!seen.count(a))for(int p=0;p<6;p+=1)jobs.push_back({a,0,p});} }
  long TA=0,TB=0,FA=0,CB=0; for(auto&j:jobs){ rest(); K.own.clear();K.mg.clear(); K.pred.clear(); K.framesA=K.badA=K.badpx=K.colsB=K.badB=0;K.mism_shots=0;K.coinpx=0;K.firstshow=-1; char tg[64];snprintf(tg,64,"%02x_w%d_p%d",j[0],j[1]+1,j[2]);K.tag=tg;
    long f0=K.n.frame; long lastcam=-99999,still=0; bool started=false; long pagejump=0,vict=0; long t3=-1; int scrolllock=0; bool first=true; std::set<std::string> done;
    for(long f=0;f<9000;f++){ u8*r=K.n.ram; auto poke=[&](int a,int d){r[a]=d;K.ram_w(a,d);};
      if(!started){ if(r[0x772]==0){poke(0x750,j[0]);poke(0x75F,j[1]);poke(0x751,j[2]);poke(0x752,j[2]?2:0);} else started=true; }
      if(r[0x770]==1&&r[0x772]==3){ if(t3<0)t3=K.n.frame; poke(0x79E,0x20); poke(0x7F8,3); if(r[0x0E]==8){ poke(0xCE,0x50); poke(0xB5,1); poke(0x9F,0); poke(0x755,0x80); poke(0x3A1,3); poke(0x785,0); if(getenv("NOLOOP"))poke(0x745,0);} }
      { static long nj=-1; static int lastpg=-1; static long prevcam=0; long cm=(int16_t)(r[0x71A]<<8|r[0x71C]); if(t3<0){nj=-1;lastpg=-1;prevcam=0;} auto ld=[&](bool ep){ for(int i=44*256;i<74*256;i++)K.tmap[i]=(i*7+3)&0x3FF; K.garbage=K.n.frame; K.F.loads++; if(ep)K.epoch++; K.pred.clear(); if(getenv("V"))printf("  load at frame %ld cam %ld\n",K.n.frame,cm); };
        if(getenv("LOADJ")&&t3>=0){ if(cm<prevcam-8)nj=K.n.frame+atol(getenv("LOADJ")); if(nj>=0&&K.n.frame==nj){ld(true);nj=-1;} } // LOADJ=n: a state load n frames after each maze jump
        if(getenv("LOADP")&&t3>=0){ int off=atoi(getenv("LOADP")); if(cm>=256+off&&(int)((cm-off)>>8)!=lastpg){lastpg=(cm-off)>>8;ld(false);} } prevcam=cm; } // LOADP=x: one at x pixels into every page
      { static long lf=-1; static u32 ll=0; if(K.F.loads!=ll){ll=K.F.loads;lf=K.n.frame;} if(getenv("V")&&lf>=0&&K.n.frame>lf+3&&K.vshow){printf("  wide %ld frames after the load\n",K.n.frame-lf);lf=-1;} }
      K.viewdone=false; K.frame(); // the view of the previous picture ended during this frame
      if(started&&K.vshow){ if(K.firstshow<0)K.firstshow=K.n.frame; }
      // never wide: the longest wait for the wide view in play, from the start of play or a load (reported over 75 frames as a fault; a load and a wrong turn together take 64)
      { static long wait=0; if(t3<0||r[0x770]!=1||r[0x772]!=3||r[0x774])wait=0; else if(K.vshow)wait=0; else if(++wait>K.waitmax)K.waitmax=wait; if(wait==76){K.waits++;printf("   NOT WIDE after 75 frames in play: area %02X world %d page %d, frame %ld, camera %d\n",j[0],j[1]+1,j[2],K.n.frame,(int)(int16_t)(r[0x71A]<<8|r[0x71C]));} }
      if(getenv("SHOTAT")&&t3>=0&&K.n.frame==t3+atol(getenv("SHOTAT"))){K.wantshot=std::string("/root/w/tmp/v_")+tg+"_"+getenv("SHOTAT")+".ppm";}
      if(getenv("SHOTAT")&&t3>=0&&K.n.frame>t3+atol(getenv("SHOTAT"))+2)break;
      long cam=(int16_t)(r[0x71A]<<8|r[0x71C]);
      if(vict&&getenv("VICT")&&K.n.frame==vict+400)K.wantshot=std::string("/root/w/tmp/v_vict")+tg+".ppm"; if(!vict&&started&&(r[0x770]!=1||(t3>=0&&r[0x772]!=3)))break;
      if(t3>=0){ // B
        long bs=((K.vvx+(K.W==640?192:72)-cam+512)>>10)<<7; long c1=(cam+255)>>3; if(cam<lastcam-8)K.pred.clear(); if(K.vshow&&K.n.frame>K.garbage+1)for(long q=c1+3;q<c1+3+20;q++){std::array<u16,26> a;for(int y=0;y<26;y++)a[y]=K.tmap[((44+y)&255)<<8|((q+bs)&255)];K.pred[q]=a;}
        for(long q=(cam>>3)+20;q<=c1;q++){ auto it=K.pred.find(q); if(it==K.pred.end())continue; int nt=(q>>5&1)<<10,x=q&31; bool ok=true; for(int y=0;y<26;y++){int ry=y+4;u8 t=K.n.ci[nt+ry*32+x],at=K.n.ci[nt+0x3C0+(ry>>2)*8+(x>>2)]>>((ry&2)<<1|(x&2))&3; if(it->second[y]!=(at<<8|t)){ if(!(t==0x24&&(it->second[y]&255)==0x24)){ if(ok&&K.badB<4)printf("   B col %ld row %d: painted %03x game %03x\n",q,y,it->second[y],at<<8|t); ok=false; } } } K.colsB++; if(!ok)K.badB++; K.pred.erase(it); }
        if(cam==lastcam){ if(still==200&&getenv("ENDSHOT"))K.wantshot=std::string("/root/w/tmp/e_")+tg+".ppm"; if(++still>240){ if(getenv("VICT")&&r[0x770]==1){poke(0x770,2);poke(0x772,0);still=0;vict=K.n.frame;} else if(!vict||K.n.frame>vict+500)break; } } else still=0; if(cam<lastcam-8){pagejump++; if(getenv("V"))printf("jump at frame %ld cam %ld from %ld\n",K.n.frame,cam,lastcam);} lastcam=cam; if(pagejump>4)break; }
    }
    printf("area %02X world %d page %d: shown from frame +%ld after play starts, A %ld frames %ld bad (%ld px), B %ld columns %ld bad, last camera %ld, jumps %ld, coin/x px %.1f a frame\n",j[0],j[1]+1,j[2],t3>=0&&K.firstshow>=0?K.firstshow-t3:-999,K.framesA,K.badA,K.badpx,K.colsB,K.badB,lastcam,pagejump,K.framesA?(double)K.coinpx/K.framesA:0.0); fflush(stdout); TA+=K.badA;TB+=K.badB;FA+=K.framesA;CB+=K.colsB; (void)f0;(void)tot; }
  K.truthreport(); if(K.cut)printf("   NES picture cut off in %ld frames\n",K.cut); printf("TOTAL not wide %ld times, longest wait %ld frames; A %ld frames, %ld bad; B %ld columns, %ld bad; commits missed %ld; lowest sp %08x\n",K.waits,K.waitmax,FA,TA,CB,TB,K.misscommit,K.lowsp); }
