// shared checks: the NES screen inside the wide picture against the NES's own picture
#pragma once
#include "cosim.h"
#include <map>
#include <array>
struct Chk : Core { u8 nes[256*240]; u8 pal0[32]; long framesA=0,badA=0,badpx=0,palframes=0; int mism=0; std::string tag; bool verbose=true; int skipl=0; std::function<bool(int,int)> skip; long hidden=0; bool haveskip=false; u8 chr0[8192]; long chrframes=0;
  void line(int l)override{ Core::line(l); if(l==240){for(int i=0;i<256*240;i++)nes[i]=n.pix[i]&63;memcpy(pal0,n.pal,32);if(tr)memcpy(bg0,n.bgpix,sizeof bg0);memcpy(chr0,n.chrram,8192);} }
  void onview()override{ Core::onview(); truth(); outside(); if(!vshow||!checking)return; if(vcx<0||vcy<0||vcx+256>W||vcy+240>360)cut++; if(memcmp(pal0,n.pal,16)){palframes++;return;} if(cart.chrram&&memcmp(chr0,n.chrram,8192)){chrframes++;return;} long bad=0; int bx=999,by=999,ex=-1,ey=-1; for(int y=0;y<240;y++)for(int x=0;x<256;x++){int X=vcx+x,Y=vcy+y;if(X<0||X>=W||Y<0||Y>=360)continue; if(skip&&skip(x,y))continue; u8 q=vidx[Y*640+X]; if((q&0x80)||NESPAL[q&63]!=NESPAL[nes[y*256+x]]){bad++;if(x<bx)bx=x;if(x>ex)ex=x;if(y<by)by=y;if(y>ey)ey=y;}}
    framesA++; if(bad){badA++;badpx+=bad; if(verbose&&badA<6)printf("   A frame %ld bad %ld px box %d-%d,%d-%d (screen at %d,%d)\n",n.frame,bad,bx,ex,by,ey,vcx,vcy); if(mism<2){mism++;char p[200];snprintf(p,200,"/root/w/tmp/bad_%s_%ld.ppm",tag.c_str(),n.frame);shot(p);std::vector<u32> o(256*240);for(int i=0;i<256*240;i++)o[i]=NESPAL[nes[i]&63];snprintf(p,200,"/root/w/tmp/bad_%s_%ld_nes.ppm",tag.c_str(),n.frame);write_ppm(p,256,240,o);} } }
  bool checking=true; long cut=0;
  // beyond the room's ends (limits: left, right, top, bottom in world pixels) only the backdrop may show; sprites aside
  std::function<bool(int*)> limits; int outmin=0; long outpx=0,outframes=0,outseen=0;
  void outside(){ int q[4]; if(!vshow||!checking||!limits||!limits(q))return; long b=0; for(int y=outmin;y<360;y+=2)for(int x=0;x<W;x++){int wx=vvx+x,wy=vvy+y; if(wx>=q[0]&&wx<q[1]&&wy>=q[2]&&wy<q[3])continue; outseen++; u8 v=vidx[y*640+x]; if(v&0xC0)continue; if((v&63)!=(F.col[0]&63))b++;} if(b){outframes++;outpx+=b;} }
  #include "truth.inc"
  void poke(int a,int d){n.ram[a]=d;ram_w(a,d);}
};
