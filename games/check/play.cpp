// plays a ROM with a pad script, writes pictures: play rom frames "f:btn,f:btn" "f,f,f" outprefix
#include "nes.h"
#include <map>
int main(int c,char**v){ Cart k=load_cart(v[1]); static Nes n; n.reset(&k,0); long F=atol(v[2]); std::map<long,u8> pad; char*s=strdup(v[3]); for(char*q=strtok(s,",");q;q=strtok(0,",")){long f;unsigned b;if(sscanf(q,"%ld:%x",&f,&b)==2)pad[f]=b;} std::map<long,int> shot; char*s2=strdup(v[4]); for(char*q=strtok(s2,",");q;q=strtok(0,","))shot[atol(q)]=1;
 while(n.frame<F){ if(pad.count(n.frame))n.joy[0]=pad[n.frame]; n.run_frame(); if(shot.count(n.frame)){ std::vector<u32> px(256*240); for(int i=0;i<256*240;i++)px[i]=NESPAL[n.pix[i]&63]; char p[300]; snprintf(p,300,"%s%05ld.ppm",v[5],n.frame); write_ppm(p,256,240,px);} } printf("pc %04x frame %ld\n",n.pc,n.frame); }
