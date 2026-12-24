// ram rom frames pad "f,f" ranges(hex a-b,a-b) [pokes f:a=v] : prints RAM at frames
#include "nes.h"
#include <map>
int main(int c,char**v){ Cart k=load_cart(v[1]); static Nes n; n.reset(&k,0); long F=atol(v[2]); std::map<long,u8> pad; for(char*q=strtok(strdup(v[3]),",");q;q=strtok(0,",")){long f;unsigned b;if(sscanf(q,"%ld:%x",&f,&b)==2)pad[f]=b;} std::map<long,int> sh; for(char*q=strtok(strdup(v[4]),",");q;q=strtok(0,","))sh[atol(q)]=1; std::vector<std::pair<int,int>> R; for(char*q=strtok(strdup(v[5]),",");q;q=strtok(0,",")){int a,b;if(sscanf(q,"%x-%x",&a,&b)==2)R.push_back({a,b});}
 std::multimap<long,std::pair<int,int>> pk; if(c>6)for(char*q=strtok(strdup(v[6]),",");q;q=strtok(0,",")){long f;unsigned a,b;if(sscanf(q,"%ld:%x=%x",&f,&a,&b)==3)pk.insert({f,{a,b}});}
 while(n.frame<F){ if(pad.count(n.frame))n.joy[0]=pad[n.frame]; auto r=pk.equal_range(n.frame); for(auto i=r.first;i!=r.second;++i)n.ram[i->second.first]=i->second.second; n.run_frame(); if(sh.count(n.frame)){printf("== frame %ld bank %d\n",n.frame,n.bank);for(auto&q:R)for(int a=q.first;a<=q.second;a+=16){printf("%04X:",a);for(int i=0;i<16&&a+i<=q.second;i++)printf(" %02X",n.ram[a+i]);puts("");}} } }
