// wide rom pkg fw.hex frames pad shots prefix [handheld] [poke "f:addr=val,..."]
#include "cosim.h"
#include <map>
int main(int c,char**v){ static Core K; K.load(v[1],v[2],v[3],!(c>8&&atoi(v[8]))); printf("hold %.0f ms pkg_on %d\n",K.holdms,K.F.pkg_on);
 long F=atol(v[4]); std::map<long,u8> pad; std::map<long,int> shot; char*s=strdup(v[5]); for(char*q=strtok(s,",");q;q=strtok(0,",")){long f;unsigned b;if(sscanf(q,"%ld:%x",&f,&b)==2)pad[f]=b;} char*s2=strdup(v[6]); for(char*q=strtok(s2,",");q;q=strtok(0,","))shot[atol(q)]=1;
 std::multimap<long,std::pair<int,int>> pk; if(c>9){char*s3=strdup(v[9]);for(char*q=strtok(s3,",");q;q=strtok(0,",")){long f;unsigned a,b;if(sscanf(q,"%ld:%x=%x",&f,&a,&b)==3)pk.insert({f,{a,b}});}}
 long bad=0,sh=0; while(K.n.frame<F){ long f=K.n.frame; if(pad.count(f))K.n.joy[0]=pad[f]; auto r=pk.equal_range(f); for(auto i=r.first;i!=r.second;++i){K.n.ram[i->second.first]=i->second.second;K.ram_w(i->second.first,i->second.second);} K.frame(); if(K.vshow)sh++; {static int ps=0;if(K.vshow!=ps){printf("frame %ld show %d\n",K.n.frame,K.vshow);ps=K.vshow;}} if(shot.count(K.n.frame)){char p[300];snprintf(p,300,"%s%05ld.ppm",v[7],K.n.frame);K.wantshot=p;} }
 printf("shown %ld of %ld, frames without a commit %ld, lowest sp %08x\n",sh,K.n.frame,K.misscommit,K.lowsp); }
