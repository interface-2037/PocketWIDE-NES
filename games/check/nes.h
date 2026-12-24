// Small NES model for checking PocketWIDE packages: 6502 (official opcodes), dot-stepped PPU, mappers 0/1/2.
// Whole machine is one plain struct so states can be copied. No audio.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
struct NesHooks { virtual void ram_w(u16 a,u8 d){} virtual void ppu_w(int r,u8 d){} virtual void nt_w(u16 ci,u8 d){} virtual void pal_w(u8 i,u8 d){} virtual void chr_w(u16 a,u8 d){} virtual void line(int l){} virtual void exec(u16 pc){} };
struct Cart { std::vector<u8> prg, chr; int mapper=0; bool chrram=false; int mir=0; std::string path; };
inline Cart load_cart(const char*p){ Cart c; FILE*f=fopen(p,"rb"); if(!f){fprintf(stderr,"no rom %s\n",p);exit(2);} std::vector<u8> v; u8 b[65536]; size_t n; while((n=fread(b,1,65536,f))>0)v.insert(v.end(),b,b+n); fclose(f);
  int pn=v[4]*16384, cn=v[5]*8192; c.mapper=(v[6]>>4)|(v[7]&0xF0); c.mir=v[6]&1; c.prg.assign(v.begin()+16,v.begin()+16+pn); if(cn)c.chr.assign(v.begin()+16+pn,v.begin()+16+pn+cn); else {c.chr.assign(8192,0);c.chrram=true;} c.path=p; return c; }
struct NesState {
  u8 ram[2048], ci[2048], pal[32], oam[256], chrram[8192], wram[8192];
  u8 a,x,y,p,sp; u16 pc; u64 cyc;
  // mapper
  u8 m_sh,m_cnt,m_ctl,m_c0,m_c1,m_prg; u64 m_last; u8 bank;
  // ppu
  u8 ctrl,mask,stat,rb,fx,oama; u16 v,t; bool w; int line,dot; bool odd; bool nmi_line,nmi_pend; long frame;
  u16 bgl,bgh; u16 atl,ath; u8 nt,at,lo,hi; 
  int sn; u8 sx[8],sa[8],sl[8],sh[8]; bool s0; 
  u8 joy[2],joysh[2]; bool strobe;
};
struct Nes : NesState {
  Cart*c; NesHooks*h; 
  u8 pix[240*256];      // color | 0x40 if the pixel is a sprite's
  u8 bgpix[240*256];    // the background's own color (before sprites)
  int curbg4=0;         // 4 KB CHR bank the background fetched last
  long lag=0;
  static NesHooks nohooks;
  u32 prga(u16 a){ if(c->mapper==0) return (a&0x7FFF)%c->prg.size(); if(c->mapper==2) return a<0xC000?(bank*0x4000+(a&0x3FFF))%c->prg.size():c->prg.size()-0x4000+(a&0x3FFF);
    int m=m_ctl>>2&3; u32 b; if(m<2)b=((m_prg&0xE)<<14)+(a&0x7FFF); else if(m==2)b=a<0xC000?(a&0x3FFF):((m_prg&15)<<14)+(a&0x3FFF); else b=a<0xC000?((m_prg&15)<<14)+(a&0x3FFF):c->prg.size()-0x4000+(a&0x3FFF); return b%c->prg.size(); }
  u32 chra(u16 a){ if(c->mapper!=1) return a&0x1FFF; if(m_ctl&16) return ((a&0x1000?m_c1:m_c0)<<12|(a&0xFFF)); return ((m_c0&~1)<<12|(a&0x1FFF)); }
  u8 chrr(u16 a){ return c->chrram? chrram[chra(a)&0x1FFF] : c->chr[chra(a)%c->chr.size()]; }
  u16 ntm(u16 a){ int t=a>>10&3,b; int mir= c->mapper==1 ? ((m_ctl&3)==0?0:(m_ctl&3)==1?1:(m_ctl&3)==2?2:3) : (c->mir?2:3); b=mir==0?0:mir==1?1:mir==2?(t&1):(t>>1); return b<<10|(a&0x3FF); }
  int mirroring(){ return c->mapper==1?(m_ctl&3):(c->mir?2:3); }
  u8 vr(u16 a){ a&=0x3FFF; if(a<0x2000)return chrr(a); return ci[ntm(a)]; }
  void reset(Cart*cc,NesHooks*hh){ memset((NesState*)this,0,sizeof(NesState)); c=cc;h=hh?hh:&nohooks; m_ctl=0x0C; sp=0xFD;p=0x24; pc=rd(0xFFFC)|rd(0xFFFD)<<8; memset(pix,0x0F,sizeof pix); }
  // ---- PPU
  void nmi_upd(){ bool l=(stat&0x80)&&(ctrl&0x80); if(l&&!nmi_line)nmi_pend=true; nmi_line=l; }
  void incx(){ if((v&31)==31){v&=~31;v^=0x400;}else v++; }
  void incy(){ if((v&0x7000)!=0x7000)v+=0x1000; else {v&=~0x7000;int y=v>>5&31; if(y==29){y=0;v^=0x800;}else if(y==31)y=0;else y++; v=(v&~0x3E0)|y<<5;} }
  void dot1(){
    bool ren=mask&0x18; bool vis=line<240, pre=line==261;
    if(vis&&dot>=1&&dot<=256){ // output
      int x=dot-1; u8 bp=0,bpal=0; if((mask&8)&&(x>=8||(mask&2))){ u16 m=0x8000>>fx; bp=((bgl&m)?1:0)|((bgh&m)?2:0); bpal=((atl&m)?1:0)|((ath&m)?2:0); }
      u8 sp_=0,spa=0; bool z=false; if((mask&16)&&(x>=8||(mask&4))) for(int i=0;i<sn;i++){ int o=x-sx[i]; if(o<0||o>7)continue; int k=(sa[i]&0x40)?o:7-o; u8 pp=(sl[i]>>k&1)|((sh[i]>>k&1)<<1); if(!pp)continue; sp_=pp;spa=sa[i];z=(i==0&&s0);break; }
      if(z&&bp&&sp_&&x!=255)stat|=0x40;
      u8 bc=pal[bp?bpal*4+bp:0]&0x3F; bgpix[line*256+x]=bc; bool so=sp_&&(!bp||!(spa&0x20)); if(!ren&&(v&0x3F00)==0x3F00) bc=pal[v&31&((v&3)?31:15)]&0x3F;
      pix[line*256+x]= so? (pal[16+(spa&3)*4+sp_]&0x3F)|0x40 : bc; }
    if(ren&&(vis||pre)){
      if((dot>=1&&dot<=256)||(dot>=321&&dot<=336)){ // shift then fetch
        bgl<<=1;bgh<<=1;atl<<=1;ath<<=1;
        switch(dot&7){ case 1: nt=ci[ntm(0x2000|(v&0xFFF))];break; case 3:{u8 b=ci[ntm(0x23C0|(v&0xC00)|(v>>4&0x38)|(v>>2&7))]; at=b>>((v>>4&4)|(v&2))&3;break;} case 5:{u16 a=(ctrl&0x10?0x1000:0)|nt<<4|(v>>12&7); lo=chrr(a); curbg4=chra(a)>>12;break;} case 7: hi=chrr((ctrl&0x10?0x1000:0)|nt<<4|(v>>12&7)|8);break;
          case 0: bgl=(bgl&0xFF00)|lo; bgh=(bgh&0xFF00)|hi; atl=(atl&0xFF00)|((at&1)?0xFF:0); ath=(ath&0xFF00)|((at&2)?0xFF:0); incx(); break; }
      }
      if(dot==256)incy();
      if(dot==257){ v=(v&~0x41F)|(t&0x41F); // sprites for the next line
        int nl=line+1; sn=0;s0=false; if(vis&&line<239+1){ int H=(ctrl&0x20)?16:8; for(int i=0;i<64;i++){ int o=line-oam[i*4]; if(o<0||o>=H)continue; if(sn==8){stat|=0x20;break;} u8 tt=oam[i*4+1],aa=oam[i*4+2]; if(aa&0x80)o=H-1-o; u16 ad= H==16? ((tt&1)<<12|((tt&0xFE)+(o>>3))<<4|(o&7)) : ((ctrl&8?0x1000:0)|tt<<4|o); sl[sn]=chrr(ad);sh[sn]=chrr(ad|8);sa[sn]=aa;sx[sn]=oam[i*4+3]; if(i==0)s0=true; sn++; } } (void)nl; }
      if(pre&&dot>=280&&dot<=304)v=(v&~0x7BE0)|(t&0x7BE0);
    } else if(dot==257&&!ren) sn=0;
    if(line==241&&dot==1){stat|=0x80;nmi_upd();}
    if(pre&&dot==1){stat&=0x1F;nmi_upd();}
    dot++; if(dot==340&&pre&&odd&&(mask&8))dot++;   // short odd frame
    if(dot>=341){dot-=341; if(++line==262){line=0;odd=!odd;} if(line==241)frame++; h->line(line);}
  }
  u8 ppur(int r){ switch(r){ case 2:{u8 q=(stat&0xE0)|(rb&0x1F);stat&=0x7F;w=false;nmi_upd();return q;} case 4:return oam[oama]; case 7:{u16 a=v&0x3FFF;u8 q; if(a<0x3F00){q=rb;rb=vr(a);}else{q=pal[a&31&((a&3)?31:15)];rb=ci[ntm(a)];} v+=(ctrl&4)?32:1;return q;} } return 0; }
  void ppuw(int r,u8 d){ h->ppu_w(r,d); switch(r){ case 0:ctrl=d;t=(t&~0xC00)|(d&3)<<10;nmi_upd();break; case 1:mask=d;break; case 3:oama=d;break; case 4:oam[oama++]=d;break;
    case 5: if(!w){t=(t&~31)|d>>3;fx=d&7;}else t=(t&~0x73E0)|(d&7)<<12|(d&0xF8)<<2; w=!w;break;
    case 6: if(!w)t=(t&0xFF)|(d&0x3F)<<8; else {t=(t&0xFF00)|d;v=t;} w=!w;break;
    case 7:{u16 a=v&0x3FFF; if(a<0x2000){ if(c->chrram){chrram[chra(a)&0x1FFF]=d;h->chr_w(chra(a)&0x1FFF,d);} } else if(a<0x3F00){ci[ntm(a)]=d;h->nt_w(ntm(a),d);} else {u8 i=a&31&((a&3)?31:15);pal[i]=d&0x3F;h->pal_w(i,d&0x3F);} v+=(ctrl&4)?32:1;break;} } }
  // ---- CPU bus
  void tick(int n){ cyc+=n; for(int i=0;i<n*3;i++)dot1(); }
  u8 rd(u16 a){ if(a<0x2000)return ram[a&0x7FF]; if(a<0x4000)return ppur(a&7); if(a==0x4016||a==0x4017){int k=a&1; if(strobe)joysh[k]=joy[k]; u8 q=joysh[k]>>7; joysh[k]=joysh[k]<<1|1; return 0x40|q;} if(a<0x6000)return 0; if(a<0x8000)return wram[a&0x1FFF]; return c->prg[prga(a)]; }
  void wr(u16 a,u8 d){ if(a<0x2000){ram[a&0x7FF]=d;h->ram_w(a&0x7FF,d);return;} if(a<0x4000){ppuw(a&7,d);return;} if(a==0x4014){ for(int i=0;i<256;i++)oam[(oama+i)&255]=rd(d<<8|i); tick(513+(cyc&1)); return;} if(a==0x4016){ strobe=d&1; if(strobe){joysh[0]=joy[0];joysh[1]=joy[1];} return;} if(a<0x6000)return; if(a<0x8000){wram[a&0x1FFF]=d;return;}
    if(c->mapper==2){bank=d&15;return;} if(c->mapper==1){ if(cyc-m_last<2&&m_last){m_last=cyc;return;} m_last=cyc; if(d&0x80){m_sh=0;m_cnt=0;m_ctl|=0x0C;return;} m_sh|=(d&1)<<m_cnt; if(++m_cnt==5){ switch(a>>13&3){case 0:m_ctl=m_sh;break;case 1:m_c0=m_sh;break;case 2:m_c1=m_sh;break;case 3:m_prg=m_sh;break;} m_sh=0;m_cnt=0;} } }
  void nz(u8 q){p=(p&0x7D)|(q&0x80)|(q?0:2);} void setc(bool q){p=(p&~1)|q;}
  void push(u8 q){wr(0x100|sp--,q);} u8 pop(){return rd(0x100|++sp);}
  void adc(u8 q){int r=a+q+(p&1);p=(p&~0x41)|(r>255)|((~(a^q)&(a^r)&0x80)?0x40:0);a=r;nz(a);} void cmp(u8 r,u8 q){setc(r>=q);nz(r-q);}
  u16 rd16(u16 q){return rd(q)|rd(q+1)<<8;}
  // One instruction. The bus access happens after the instruction's cycles have been ticked, less one.
  void step(){
    if(nmi_pend){nmi_pend=false;push(pc>>8);push(pc);push((p&~0x10)|0x20);p|=4;pc=rd16(0xFFFA);tick(7);return;}
    h->exec(pc);
    u8 op=rd(pc++); static const u8 C[256]={7,6,2,8,3,3,5,5,3,2,2,2,4,4,6,6,2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,6,6,2,8,3,3,5,5,4,2,2,2,4,4,6,6,2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,6,6,2,8,3,3,5,5,3,2,2,2,3,4,6,6,2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,6,6,2,8,3,3,5,5,4,2,2,2,5,4,6,6,2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,2,6,2,6,3,3,3,3,2,2,2,2,4,4,4,4,2,6,2,6,4,4,4,4,2,5,2,5,5,5,5,5,2,6,2,6,3,3,3,3,2,2,2,2,4,4,4,4,2,5,2,5,4,4,4,4,2,4,2,4,4,4,4,4,2,6,2,8,3,3,5,5,2,2,2,2,4,4,6,6,2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7,2,6,2,8,3,3,5,5,2,2,2,2,4,4,6,6,2,5,2,8,4,4,6,6,2,4,2,7,4,4,7,7};
    int cy=C[op]; int cc=op>>5,bb=op>>2&7,aa=op&3;
    #define T(n) tick(n)
    switch(op){
      case 0xEA:T(2);return; case 0x18:p&=~1;T(2);return; case 0x38:p|=1;T(2);return; case 0x58:p&=~4;T(2);return; case 0x78:p|=4;T(2);return; case 0xB8:p&=~0x40;T(2);return; case 0xD8:p&=~8;T(2);return; case 0xF8:p|=8;T(2);return;
      case 0xAA:x=a;nz(x);T(2);return; case 0x8A:a=x;nz(a);T(2);return; case 0xA8:y=a;nz(y);T(2);return; case 0x98:a=y;nz(a);T(2);return; case 0xBA:x=sp;nz(x);T(2);return; case 0x9A:sp=x;T(2);return;
      case 0xE8:nz(++x);T(2);return; case 0xC8:nz(++y);T(2);return; case 0xCA:nz(--x);T(2);return; case 0x88:nz(--y);T(2);return;
      case 0x48:push(a);T(3);return; case 0x68:a=pop();nz(a);T(4);return; case 0x08:push(p|0x30);T(3);return; case 0x28:p=(pop()&~0x10)|0x20;T(4);return;
      case 0x20:{u16 q=rd16(pc);pc++;push(pc>>8);push(pc);pc=q;T(6);return;} case 0x60:pc=pop();pc|=pop()<<8;pc++;T(6);return; case 0x40:p=(pop()&~0x10)|0x20;pc=pop();pc|=pop()<<8;T(6);return;
      case 0x4C:pc=rd16(pc);T(3);return; case 0x6C:{u16 q=rd16(pc);pc=rd(q)|rd((q&0xFF00)|((q+1)&0xFF))<<8;T(5);return;}
      case 0x24:case 0x2C:{u16 e; if(op==0x24)e=rd(pc++);else{e=rd16(pc);pc+=2;} T(cy-1);u8 q=rd(e);T(1);p=(p&0x3D)|(q&0xC0)|((q&a)?0:2);return;}
      case 0x00:pc++;push(pc>>8);push(pc);push(p|0x30);p|=4;pc=rd16(0xFFFE);T(7);return;
    }
    if((op&0x1F)==0x10){ bool f; switch(op>>6){case 0:f=p&0x80;break;case 1:f=p&0x40;break;case 2:f=p&1;break;default:f=p&2;} int8_t d=rd(pc++); if(f==!!(op&0x20)){u16 q=pc+d;T(3+((q^pc)>>8?1:0));pc=q;}else T(2); return; }
    if(aa==1){ u16 e=0;bool px=false; switch(bb){case 0:{u8 z=rd(pc++)+x;e=rd(z)|rd((u8)(z+1))<<8;break;}case 1:e=rd(pc++);break;case 2:e=pc++;break;case 3:e=rd16(pc);pc+=2;break;case 4:{u8 z=rd(pc++);u16 b=rd(z)|rd((u8)(z+1))<<8;e=b+y;px=(e^b)>>8;break;}case 5:e=(u8)(rd(pc++)+x);break;case 6:{u16 b=rd16(pc);pc+=2;e=b+y;px=(e^b)>>8;break;}case 7:{u16 b=rd16(pc);pc+=2;e=b+x;px=(e^b)>>8;break;}}
      if(cc==4){ if(bb==2){T(2);return;} T(cy-1);wr(e,a);T(1);return;} T(cy-1+(px?1:0)); u8 q=rd(e);T(1); switch(cc){case 0:nz(a|=q);break;case 1:nz(a&=q);break;case 2:nz(a^=q);break;case 3:adc(q);break;case 5:nz(a=q);break;case 6:cmp(a,q);break;case 7:adc(~q);break;} return; }
    if(aa==2){ if(bb==2&&cc<4){u8 q=a;bool c0=p&1;switch(cc){case 0:setc(q&0x80);q<<=1;break;case 1:setc(q&0x80);q=q<<1|c0;break;case 2:setc(q&1);q>>=1;break;case 3:setc(q&1);q=q>>1|(c0<<7);}a=q;nz(q);T(2);return;}
      bool yi=cc==4||cc==5; u16 e;bool px=false; switch(bb){case 0:e=pc++;break;case 1:e=rd(pc++);break;case 3:e=rd16(pc);pc+=2;break;case 5:e=(u8)(rd(pc++)+(yi?y:x));break;case 7:{u16 b=rd16(pc);pc+=2;e=b+(yi?y:x);px=(e^b)>>8;break;}default:bad(op);return;}
      if(cc==4){if(bb==0)bad(op);T(cy-1);wr(e,x);T(1);return;} if(cc==5){T(cy-1+(px?1:0));x=rd(e);T(1);nz(x);return;} if(bb==0)bad(op);
      T(cy-2);u8 q=rd(e);T(1); u8 old=q; bool c0=p&1; switch(cc){case 0:setc(q&0x80);q<<=1;break;case 1:setc(q&0x80);q=q<<1|c0;break;case 2:setc(q&1);q>>=1;break;case 3:setc(q&1);q=q>>1|(c0<<7);break;case 6:q--;break;case 7:q++;break;} if(c->mapper==1&&e>=0x8000)wr(e,old); wr(e,q);T(1);nz(q);return; }
    if(aa==0){ u16 e;bool px=false; switch(bb){case 0:e=pc++;break;case 1:e=rd(pc++);break;case 3:e=rd16(pc);pc+=2;break;case 5:e=(u8)(rd(pc++)+x);break;case 7:{u16 b=rd16(pc);pc+=2;e=b+x;px=(e^b)>>8;break;}default:bad(op);return;}
      if(cc==4){T(cy-1);wr(e,y);T(1);return;} T(cy-1+(px?1:0));u8 q=rd(e);T(1); switch(cc){case 5:y=q;nz(y);return;case 6:cmp(y,q);return;case 7:cmp(x,q);return;default:bad(op);return;} }
    bad(op);
  }
  void bad(u8 op){ h->exec(0xFFFF); fprintf(stderr,"bad op %02x at %04x frame %ld\n",op,pc-1,frame); exit(3); }
  void run_frame(){ long f=frame; while(frame==f)step(); }
};
inline NesHooks Nes::nohooks;
static const u32 NESPAL[64]={0x666666,0x01247B,0x1B1489,0x39087C,0x520257,0x5C0725,0x571300,0x472300,0x2D3300,0x0E4000,0x004500,0x004124,0x003456,0,0,0,0xADADAD,0x2759C9,0x4845DB,0x6F34CA,0x922B9B,0xA1305A,0x9B4018,0x885400,0x686700,0x3E7A00,0x1B8213,0x0D7C57,0x136C99,0,0,0,0xFFFFFF,0x78ABFF,0x9897FF,0xC086FF,0xE27DEF,0xF281AF,0xED916D,0xDBA43B,0xBDB825,0x92CB33,0x6DD463,0x5AD3A8,0x62C5E9,0x525252,0,0,0xFFFFFF,0xCADBFF,0xD8D2FF,0xE7CCFF,0xF4C9F9,0xFACBDF,0xF7D2C4,0xEEDAAF,0xE1E3A5,0xD0EBAB,0xC2EEBF,0xBBEDDA,0xBFE8F7,0xB8B8B8,0,0};
inline void write_ppm(const char*p,int w,int hh,const std::vector<u32>&px){ FILE*f=fopen(p,"wb"); fprintf(f,"P6\n%d %d\n255\n",w,hh); std::vector<u8> b(w*hh*3); for(int i=0;i<w*hh;i++){b[i*3]=px[i]>>16;b[i*3+1]=px[i]>>8;b[i*3+2]=px[i];} fwrite(b.data(),1,b.size(),f); fclose(f); }
