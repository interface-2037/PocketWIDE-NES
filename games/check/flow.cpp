// flow rom pkg fw script frames : scripted run with the picture check always on. Script lines "frame cmd args":
// pad XX | pad2 XX | auto2 n | auto n (run right, jump, fire; 0 off) | poke A V | hold A V | free A | save K | load K | shot name | skipy a b
#include "chk.h"
#include <fstream>
#include <sstream>
struct Snap{NesState s;u8 r[12],sl[12];u32 col[16];};
static Chk K; static Snap S[8];
int main(int c,char**v){ K.load(v[1],v[2],v[3],!getenv("HH")); K.tag=getenv("TAG")?getenv("TAG"):"flow"; std::multimap<long,std::string> ev; std::ifstream f(v[4]); std::string ln; while(std::getline(f,ln)){long t;int o;if(sscanf(ln.c_str(),"%ld %n",&t,&o)==1)ev.insert({t,ln.substr(o)});}
 long F=atol(v[5]); std::map<int,int> hold; int aut=0,aut2=0; bool was=false; long t0=0; std::vector<int> W; if(getenv("WATCH"))for(char*q=strtok(strdup(getenv("WATCH")),",");q;q=strtok(0,","))W.push_back(strtol(q,0,16));
 auto pr=[&](const char*w){printf("f%ld %s |",K.n.frame,w);for(int a:W)printf(" %02X=%02X",a,K.n.ram[a]);printf(" | A %ld bad %ld\n",K.framesA,K.badA);};
 std::vector<int> old(W.size(),-1); bool trace=getenv("TRACE");
 while(K.n.frame<F){ long t=K.n.frame; auto r=ev.equal_range(t); for(auto i=r.first;i!=r.second;++i){ std::istringstream s(i->second); std::string cmd;s>>cmd; std::string a,b;s>>a>>b; int x=strtol(a.c_str(),0,16),y=strtol(b.c_str(),0,16);
   if(cmd=="pad"){aut=0;K.n.joy[0]=x;} else if(cmd=="pad2"){aut2=0;K.n.joy[1]=x;} else if(cmd=="auto2")aut2=x; else if(cmd=="auto")aut=x; else if(cmd=="poke")K.poke(x,y); else if(cmd=="hold")hold[x]=y; else if(cmd=="free")hold.erase(x); else if(cmd=="shot")K.wantshot="/root/w/tmp/"+a+".ppm";
   else if(cmd=="skipy"){int lo=atoi(a.c_str()),hi=atoi(b.c_str());K.skip=[lo,hi](int,int q){return q<lo||q>=hi;};}
   else if(cmd=="save"){S[x].s=K.n;memcpy(S[x].r,K.F.r,12);memcpy(S[x].sl,K.F.s,12);memcpy(S[x].col,K.F.col,64);pr("saved");}
   else if(cmd=="load"){ long fr=K.n.frame;u64 cy=K.n.cyc; int l=K.n.line,d=K.n.dot; (NesState&)K.n=S[x].s; K.n.frame=fr;K.n.cyc=cy; if(K.n.line!=l||K.n.dot<d-20||K.n.dot>d+20)printf("note: beam moved %d.%d -> %d.%d\n",l,d,K.n.line,K.n.dot); memcpy(K.F.r,S[x].r,12);memcpy(K.F.s,S[x].sl,12);memcpy(K.F.col,S[x].col,64); if(K.cart.chrram)memcpy(K.chrc,K.n.chrram,8192); K.F.loads++; pr("loaded"); } }
  if(aut)K.n.joy[0]=0x01|((t/20)&1?0x40:0)|((t/8&1)?0x80:0); if(aut2)K.n.joy[1]=0x01|((t/26)&1?0x40:0)|((t/7&1)?0x80:0); for(auto&h:hold)K.poke(h.first,h.second);
  K.frame(); if(K.vshow!=was){if(K.vshow)K.epoch++;pr(K.vshow?"WIDE":"normal");was=K.vshow;} if(trace){bool ch=false;for(size_t i=0;i<W.size();i++){if(K.n.ram[W[i]]!=old[i])ch=true;old[i]=K.n.ram[W[i]];}if(ch)pr("ram");} }
 pr("end"); K.truthreport(); printf("picture cut off in %ld frames\n",K.cut); printf("skipped %ld palette %ld CHR; missed commits %ld; fault %d\n",K.palframes,K.chrframes,K.misscommit,K.F.fault); }
