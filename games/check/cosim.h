// The core around the NES model, for checking packages: the map CPU running the core's real program image and the
// package, the feed's captures, DMA, and the compositor at the beam. Hand-translated from wv_feed.sv, wv_comp.sv and
// core_top.v (the RV32I timing table is the reviewer's model.cpp's). A model, not the RTL.
#pragma once
#include "nes.h"
#include <functional>
struct RvState { u32 r[32],pc; long wait; };
struct FeedState { u8 r[12],s[12]; u16 cap[12]; u32 snapcnt,frame,loads; bool bg_on,bg_frame; bool copy_wr,pkg_on,fault,chr_ram,no_rooms; u32 camcfg,chr_base; int fetched,chr_bank; int hx,hy; int p_vx,p_vy,p_cx,p_cy; bool p_new,p_show,p_solid,show,solid; int vx,vy,cx,cy; u32 dm_addr; u64 dm_data; long dm_busy; u32 col[16]; bool held; int wd; bool slots; u64 clk; bool docked; bool map_seen; int slot; u32 mir; };
struct Core : NesHooks {
  Nes n; Cart cart; std::vector<u8> pk; RvState R; FeedState F; u8 fw[24576],fwimg[24576]; u8 prgc[0x20000],chrc[0x10000]; u16 tmap[65536]; u8 fb[256*256]; u32 fp; u64 last=0; long nframes=0; u64 rvclk=0;
  std::vector<u32> view; int W=640; bool render=true; bool viewdone=false; std::vector<u8> vidx; // vidx: color index per view pixel, 0x80 set if black
  bool vshow=false; int vvx=0,vvy=0,vcx=0,vcy=0; long commits=0,misscommit=0; bool committed=false; std::string err; bool nov=false;
  u64 idleclk=0;
  void load(const char*rom,const char*pkg,const char*fwhex,bool dock){ cart=load_cart(rom); if(pkg){FILE*f=fopen(pkg,"rb");if(!f){fprintf(stderr,"no pkg\n");exit(2);}u8 b[70000];size_t k=fread(b,1,70000,f);pk.assign(b,b+k);fclose(f);} FILE*f=fopen(fwhex,"r"); if(!f){fprintf(stderr,"no fw\n");exit(2);} unsigned w;size_t p=0;memset(fwimg,0,sizeof fwimg);while(p<24576&&fscanf(f,"%x",&w)==1){memcpy(fwimg+p,&w,4);p+=4;}fclose(f);
    memset(&F,0,sizeof F);memset(&R,0,sizeof R);memcpy(fw,fwimg,sizeof fw);memset(chrc,0xEE,sizeof chrc);memset(prgc,0,sizeof prgc);for(size_t i=0;i<0xC000&&i<cart.prg.size();i++)prgc[i]=cart.prg[i];memset(tmap,0,sizeof tmap);
    fp=0;for(size_t i=0;i<cart.prg.size();i++)fp=i?((fp<<5|fp>>27)^cart.prg[i]):cart.prg[0]; F.docked=dock;W=dock?640:400; F.held=true; F.slots=true; static const u16 bm[12]={0x14,0x1c,0x1d,0x1e,0x1f,0x402,0x403,0x404,0x405,0xf1,0xfc,0xfd};memcpy(F.cap,bm,24);F.camcfg=0x44;F.chr_base=8; view.assign(640*360,0);vidx.assign(640*360,0x80); n.reset(&cart,this); for(int i=0;i<2048;i++)n.ram[i]=0;
    long guard=0; while(F.held&&guard++<200000000L){rv(1);} holdms=guard/21477.27; F.clk=0; last=n.cyc; }
  double holdms=0; std::string wantshot; virtual void onview(){ if(!wantshot.empty()){shot(wantshot.c_str());wantshot.clear();} }
  // hooks from the NES
  void ram_w(u16 a,u8 d)override{ for(int i=0;i<12;i++)if((a&0x7FF)==F.cap[i])F.r[i]=d; }
  void ppu_w(int r,u8 d)override{ if(r==1)F.bg_on=d>>3&1; if(r==5){memcpy(F.s,F.r,12);F.snapcnt++;} }
  void pal_w(u8 i,u8 d)override{ if(i<16)F.col[i]=d; }
  void chr_w(u16 a,u8 d)override{ if(F.pkg_on&&F.chr_ram)chrc[a]=d; }
  void line(int l)override{
    sync(); int prev=l?l-1:261;
    if(prev<240)for(int x=0;x<256;x++){u8 q=n.pix[prev*256+x];bool sp=q&0x40;bool h=sp&&x>=16&&x<24&&prev>=96&&prev<216;fb[prev*256+x]=(q&63)|(h?0x80:sp?0x40:0);}
    if(n.mask&0x18&&l>=1&&l<240){ if(F.pkg_on&&F.chr_ram)F.fetched=n.curbg4&1; else {int b=n.curbg4-(int)(F.pkg_on?F.chr_base:8);if(b>=0&&b<16)F.fetched=b;} }
    if(l==120)F.bg_frame=F.bg_on;
    if(l==241){F.frame++; if(F.pkg_on){if(F.wd==179){F.fault=true;F.pkg_on=false;F.copy_wr=false;F.wd=0;memcpy(fw,fwimg,sizeof fw);R.pc=0;fprintf(stderr,"WATCHDOG frame %ld\n",n.frame);}else F.wd++;}}
    int k=(l-160+262)%262*2-10; if(k>=0&&k<360&&render){row(k);if(k+1<360)row(k+1);} if(k==360||k==361){viewdone=true;onview();}
    if(l==160){ // frame_start
      if(!committed)misscommit++; committed=false; F.chr_bank=F.fetched; if(F.p_new){F.show=F.p_show;F.solid=F.p_solid;F.vx=F.p_vx;F.vy=F.p_vy;F.p_new=false;}
      int px=cam(0),py=cam(1); auto s11=[](int v){v&=0x7FF;return v&0x400?v-0x800:v;}; F.cx=s11(px-F.vx);F.cy=s11(py-F.vy); if(F.show)F.map_seen=true; vshow=F.show;vvx=F.vx;vvy=F.vy;vcx=F.cx;vcy=F.cy; if(render){} }
  }
  int cam(int y){ if(F.camcfg>>9&1)return (y?F.p_cy:F.p_cx)&0x7FF; if(!y)return ((F.s[2]<<8|F.s[1])>>(F.camcfg&7))&0x7FF; if(F.camcfg>>8&1)return (F.s[4]*240+F.s[3])&0x7FF; return ((F.s[4]<<8|F.s[3])>>(F.camcfg>>4&7))&0x7FF; }
  void row(int v){ for(int x=0;x<W;x++){ u8 out; bool blk=false; if(F.show){ int wx=F.vx+x,wy=F.vy+v; u16 t=tmap[(wy>>3&255)<<8|(wx>>3&255)]; u32 a=(F.chr_bank&15)<<12|(t&255)<<4|(wy&7); int b=7-(wx&7); int c=(chrc[a]>>b&1)|((chrc[a|8]>>b&1)<<1); int sx=x-F.cx,sy=v-F.cy,ux=x-F.hx,uy=v-F.hy; u8 f1=(sx>=0&&sx<256&&sy>=0&&sy<240)?fb[sy*256+sx]:0, f2=(ux>=0&&ux<256&&uy>=0&&uy<240)?fb[uy*256+ux]:0;
        if(f2>>6==2)out=f2&63; else if(f1>>6==1)out=f1&63; else if(!F.no_rooms){out=0;blk=true;} else out=(c==0||F.solid)?F.col[0]:F.col[(t>>8&3)*4+c]; out|=(f2>>6==2||f1>>6==1)?0x40:0; }
      else { int sx=x-(W==640?192:72),sy=v-60; if(sx>=0&&sx<256&&sy>=0&&sy<240)out=fb[sy*256+sx]&63; else {out=0;blk=true;} }
      vidx[v*640+x]=blk?0x80:out; view[v*640+x]=blk?0:NESPAL[out&63]; } }
  void sync(){ u64 c=n.cyc; (void)c; u64 t=((u64)n.frame*262+0)*0; (void)t; u64 now=n.cyc*12; if(now>last){long d=now-last;last=now;if(!nov)rv(d);} }
  // ---- map CPU
  u32 io_r(u32 i){switch(i){case 0:return F.snapcnt;case 1:return F.s[0];case 2:return F.s[2]<<8|F.s[1];case 3:return F.s[4]<<8|F.s[3];case 4:return F.s[6]<<8|F.s[5];case 5:return F.s[8]<<8|F.s[7];case 6:return F.s[9]<<16|F.s[10]<<8|F.s[11]; case 7:return F.docked<<4|8|F.bg_frame<<2|n.mirroring();case 8:return F.frame;case 9:return n.line;case 10:return F.loads;case 12:return 0;case 13:return fp;case 15:return cart.prg.size();case 14:return (cart.prg.size()/16384)|(cart.chrram?0:cart.chr.size()/8192)<<8;
     case 24:return 1|(F.dm_busy>0?2:0)|F.copy_wr<<2|F.pkg_on<<3|F.fault<<4|(F.slots?32:0)|64|(pk.empty()?0:128)|(F.held?256:0)|512;case 16:case 17:return (pk.size()+3)&~3u;case 25:return F.dm_data;case 26:return F.dm_data>>32;}return 0;}
  u8 sdr(u32 a){ if(a<0x200000)return a<cart.prg.size()?cart.prg[a]:0; if(a<0x300000){a-=0x200000;return cart.chrram?n.chrram[a&0x1FFF]:(a<cart.chr.size()?cart.chr[a]:0);} if(a>=0x380000&&a<0x380800)return n.ram[a&0x7FF]; if(a>=0x3A0000&&a<0x3A0800)return n.ci[a&0x7FF]; if(a>=0x1E00000&&a<0x1E10000){a-=0x1E00000;return a<pk.size()?pk[a]:0;} return 0; }
  int dmlat=100;
  void io_w(u32 i,u32 v){switch(i){case 16:F.p_vx=(int16_t)v;break;case 17:F.p_vy=(int16_t)v;break;case 18:F.p_cx=(int16_t)v;break;case 19:F.p_cy=(int16_t)v;break;case 22:F.p_show=v&1;F.p_solid=v>>1&1;F.p_new=true;F.wd=0;commits++;committed=true;break;
     case 23:F.copy_wr=v&1&&!F.fault;F.pkg_on=(v&2)&&!F.fault;if(v&8)F.held=false;break;case 24:{int s=v>>12&15;F.cap[s<12?s:0]=v&0x7FF;break;}case 25:F.camcfg=v;break;case 26:F.chr_base=v&31;F.chr_ram=v>>8&1;break;case 27:F.hx=(int16_t)v;F.hy=(int16_t)(v>>16);break;case 28:F.dm_addr=v&0x1FFFFF8;break;case 29:if(F.dm_busy<=0){for(int k=0;k<8;k++)((u8*)&F.dm_data)[k]=sdr(F.dm_addr+k);F.dm_busy=dmlat;}break;case 30:F.no_rooms=v&1;break;case 31:if((v>>8&15)<12)F.r[v>>8&15]=v;break;}}
  u32 mr(u32 a){switch(a>>28){case 0:{u32 w;if((a&0x7FFC)+4>24576)return 0;memcpy(&w,fw+(a&0x7FFC),4);return w;}case 1:{u32 w;memcpy(&w,prgc+(a&0x1FFFC),4);return w;}case 2:{u32 w;memcpy(&w,n.ci+(a&0x7FC),4);return w;}case 3:return io_r(a>>2&31);}return 0;}
  void mw(u32 a,u32 v,int be){switch(a>>28){case 0:if((a&0x7FFC)+4<=24576)for(int i=0;i<4;i++)if(be>>i&1)fw[(a&0x7FFC)+i]=v>>(8*i);break;case 1:if(F.copy_wr&&(a&0x3FFFF)<0xC000)for(int i=0;i<4;i++)if(be>>i&1)prgc[(a&0xFFFC)+i]=v>>(8*i);break;case 3:io_w(a>>2&31,v);break;case 4:tmap[a>>2&0xFFFF]=v&0x3FF;break;case 5:if(F.copy_wr)chrc[a>>2&0xFFFF]=v;break;}}
  u32 lowsp=0xFFFFFFFF; std::vector<u64> prof;
  void rv(long clocks){ rvclk+=clocks; while(clocks>0){ if(R.wait>0){long k=R.wait<clocks?R.wait:clocks;R.wait-=k;clocks-=k;F.dm_busy-=k;continue;}
    u32 pc=R.pc,i=mr(pc),np=pc+4;u32*x=R.r;int rd=i>>7&31,f3=i>>12&7,r1=i>>15&31,r2=i>>20&31;int32_t Ii=(int32_t)i>>20;int cy=4;u32 v=0;bool w=true; if(!prof.empty()&&pc>=0x10008000&&pc<0x1000C000)prof[(pc-0x10008000)>>2]++;
    switch(i&0x7F){ case 0x37:v=i&0xFFFFF000;break;case 0x17:v=pc+(i&0xFFFFF000);break;
     case 0x6F:{int32_t o=((int32_t)(i&0x80000000)>>11)|(i&0xFF000)|((i>>9)&0x800)|((i>>20)&0x7FE);v=pc+4;np=pc+o;break;}
     case 0x67:v=pc+4;np=(x[r1]+Ii)&~1u;cy=7;break;
     case 0x63:{int32_t o=((int32_t)(i&0x80000000)>>19)|((i&0x80)<<4)|((i>>20)&0x7E0)|((i>>7)&0x1E);bool t=false;switch(f3){case 0:t=x[r1]==x[r2];break;case 1:t=x[r1]!=x[r2];break;case 4:t=(int32_t)x[r1]<(int32_t)x[r2];break;case 5:t=(int32_t)x[r1]>=(int32_t)x[r2];break;case 6:t=x[r1]<x[r2];break;case 7:t=x[r1]>=x[r2];break;}if(t)np=pc+o;cy=t?6:4;w=false;break;}
     case 0x03:{u32 a=x[r1]+Ii;if((f3&3)==1&&(a&1)||(f3&3)==2&&(a&3)){fprintf(stderr,"misaligned load %08x at %08x\n",a,pc);exit(5);}u32 q=mr(a)>>(8*(a&3));switch(f3){case 0:v=(int32_t)(int8_t)q;break;case 1:v=(int32_t)(int16_t)q;break;case 2:v=q;break;case 4:v=q&0xFF;break;case 5:v=q&0xFFFF;break;}cy=7;break;}
     case 0x23:{int32_t o=((int32_t)i>>25<<5)|rd;u32 a=x[r1]+o;int s=a&3;if(f3==1&&(a&1)||f3==2&&(a&3)){fprintf(stderr,"misaligned store %08x at %08x\n",a,pc);exit(5);}mw(a,f3==0?(x[r2]&0xFF)*0x01010101u:f3==1?(x[r2]&0xFFFF)*0x10001u:x[r2],f3==0?1<<s:f3==1?3<<s:15);cy=7;w=false;break;}
     case 0x13:case 0x33:{u32 b=(i&0x7F)==0x13?(u32)Ii:x[r2];if((i&0x7F)==0x33&&(i>>25&1)){fprintf(stderr,"mul at %08x\n",pc);exit(5);}bool alt=i>>30&1;int sh=b&31;switch(f3){case 0:v=((i&0x7F)==0x33&&alt)?x[r1]-b:x[r1]+b;break;case 1:v=x[r1]<<sh;cy=5+sh/4+sh%4;break;case 2:v=(int32_t)x[r1]<(int32_t)b;break;case 3:v=x[r1]<b;break;case 4:v=x[r1]^b;break;case 5:v=alt?(u32)((int32_t)x[r1]>>sh):x[r1]>>sh;cy=5+sh/4+sh%4;break;case 6:v=x[r1]|b;break;case 7:v=x[r1]&b;break;}break;}
     case 0x0F:w=false;break;
     default:fprintf(stderr,"rv op %08x at %08x\n",i,pc);exit(4);}
    if(w&&rd){x[rd]=v;if(rd==2&&(v>>28)==1&&v<lowsp)lowsp=v;} R.pc=np; R.wait=cy-1; clocks--; F.dm_busy--; } }
  void step(){ n.step(); sync(); }
  void frame(){ long f=n.frame; while(n.frame==f)step(); nframes++; }
  void shot(const char*p){ std::vector<u32> o(W*360); for(int y=0;y<360;y++)for(int x=0;x<W;x++)o[y*W+x]=view[y*640+x]; write_ppm(p,W,360,o); }
};
