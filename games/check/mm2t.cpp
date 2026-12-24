// top-level return address and key RAM over a scripted run (finds what tells "in a stage")
#include "nes.h"
#include <map>
#include <set>
int main(int c,char**v){ Cart k=load_cart(v[1]); static Nes n; static struct H:NesHooks{int st;void exec(u16 p)override{if(p==0x8079&&(n.m_prg&15)==14)n.ram[0x2A]=st;}} h; h.st=atoi(v[2]); n.reset(&k,&h); int st=atoi(v[2]); long F=atol(v[3]); int lt=-1; std::map<int,int> pad; bool in=false; long t0=0; std::set<long> sh; if(c>4)for(char*q=strtok(v[4],",");q;q=strtok(0,","))sh.insert(atol(q));
 while(n.frame<F){ long f=n.frame; n.joy[0]=((f>=300&&f<310)||(f>=420&&f<430)||(f>=540&&f<550)||(f>=700&&f<710)||(f>=960&&f<970))?0x10:(f>=900&&f<906)?0x08:0;
  int top=n.ram[0x1FE]|n.ram[0x1FF]<<8; if(top!=lt){printf("f%ld top %04X 2A=%02X 20=%02X 38=%02X 2C=%02X B1=%02X 14=%02X 15=%02X\n",f,top,n.ram[0x2A],n.ram[0x20],n.ram[0x38],n.ram[0x2C],n.ram[0xB1],n.ram[0x14],n.ram[0x15]);lt=top;}
  if(f>1500)n.joy[0]=(f%64<40)?1|((f/8&1)?0x80:0)|((f/4&1)?0x40:0):0; n.ram[0x6C0]=0x1C; n.run_frame(); if(sh.count(n.frame)){std::vector<u32> px(256*240);for(int i=0;i<256*240;i++)px[i]=NESPAL[n.pix[i]&63];char p[200];snprintf(p,200,"/root/w/tmp/mm/t%05ld.ppm",n.frame);write_ppm(p,256,240,px);} } }
