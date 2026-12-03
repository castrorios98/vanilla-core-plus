// Host-only. g++ -std=c++17 -pthread coop_producer_test.cpp. Own CK macro (works with NDEBUG). Positive + negative controls.
#include "coop_producer.hpp"
#include <cstdio>
#include <vector>
using namespace cop;
static int fails=0,checks=0;
#define CK(c) do{++checks;if(!(c)){++fails;std::printf("FAIL line %d: %s\n",__LINE__,#c);}}while(0)
struct Log{std::vector<Event> ev;Producer* p=nullptr;bool probe=false;R re[3]{};};
static void sink(void* u,const Event& e){auto*l=static_cast<Log*>(u);l->ev.push_back(e);
 if(l->probe){l->re[0]=l->p->revoke(Why::Operator);l->re[1]=l->p->detach();l->re[2]=l->p->tick(9999);}}
static Grant G(std::uint64_t gen=1){return Grant{100,200,gen,3,0xC0FFEE,kAll};}
static Manifest M(){Manifest m;m.add(G(1));m.add(G(2));return m;}
static bool mono(const Log& l){for(size_t i=1;i<l.ev.size();++i)if(l.ev[i].sequence!=l.ev[i-1].sequence+1||l.ev[i].epoch<l.ev[i-1].epoch)return false;return true;}
static void up(Producer& p,Log& l,std::uint64_t gen=1){p.set_sink(sink,&l);l.p=&p;CK(p.link(G(gen))==R::Ok);CK(p.world_usable()==R::Ok);}
int main(){
 { // N1 empty manifest: fail closed, autonomous
  Producer p{Manifest{}};CK(p.link(G())==R::Rejected&&p.source()==Source::Autonomous&&p.tick(1)==R::Absent&&p.restart_notice()==R::Absent);}
 { // P1 positive: admitted, epoch event precedes first tick, monotone sequence
  Producer p(M());Log l;p.set_sink(sink,&l);l.p=&p;CK(p.link(G())==R::Ok&&p.source()==Source::Cooperative&&p.attach()==R::Ok);
  CK(p.tick(1)==R::Rejected&&l.ev.empty()); // world not usable yet
  CK(p.world_usable()==R::Ok&&p.tick(1)==R::Ok&&p.tick(2)==R::Ok);
  CK(l.ev.size()==3&&l.ev[0].site==Site::Restart&&l.ev[0].epoch==1&&l.ev[1].site==Site::Tick&&l.ev[2].site==Site::Tick&&mono(l));
  // P2 restart: invalidate, no ticks until usable, second notice same transition = one bump, epoch event before tick
  CK(p.restart_notice()==R::Ok&&p.tick(3)==R::Rejected&&p.restart_notice()==R::Ok&&p.epoch()==2&&p.tick(3)==R::Rejected);
  CK(p.world_usable()==R::Ok&&p.tick(3)==R::Ok&&l.ev.size()==5&&l.ev[3].site==Site::Restart&&l.ev[3].epoch==2&&l.ev[4].site==Site::Tick&&l.ev[4].epoch==2);
  CK(p.tick(4)==R::Ok&&l.ev.size()==6&&l.ev[5].site==Site::Tick&&mono(l)); // no repeated epoch event
  // N2 frame control: duplicate and regression publish nothing
  CK(p.tick(4)==R::Duplicate&&p.tick(2)==R::Stale&&l.ev.size()==6);
  // P3 retirement: stop immediately, no parallel path while draining, autonomous after confirmed detach, frame mark kept
  CK(p.revoke(Why::Operator)==R::Ok&&p.source()==Source::Draining&&p.tick(5)==R::Stale&&p.restart_notice()==R::Absent&&l.ev.size()==6);
  CK(p.link(G(2))==R::Duplicate&&p.source()==Source::Draining); // no new session while draining
  CK(p.detach()==R::Ok&&p.source()==Source::Autonomous&&p.last_frame()==4);
  CK(p.link(G(1))==R::Rejected); // same generation cannot reconnect
  CK(p.link(G(2))==R::Ok&&p.world_usable()==R::Ok&&p.tick(4)==R::Duplicate&&p.tick(5)==R::Ok&&l.ev.back().epoch==1);} // fresh session, retained frame
 { // N3 grant mutations (not reviewed) and partial coverage (reviewed but incomplete)
  Manifest m=M();Producer p(m);
  Grant a=G();a.instance++;Grant b=G();b.profile++;Grant c=G(7);Grant d=G();d.revision++;Grant e=G();e.chain++;
  CK(p.link(a)==R::Rejected&&p.link(b)==R::Rejected&&p.link(c)==R::Rejected&&p.link(d)==R::Rejected&&p.link(e)==R::Rejected);
  for(std::uint32_t bit=1;bit<=kFailedLoad;bit<<=1){Grant x=G(3);x.coverage=kAll&~bit;Manifest mm=M();CK(mm.add(x));Producer q(mm);CK(q.link(x)==R::Rejected&&q.source()==Source::Autonomous);}
  CK(p.link(Grant{})==R::Invalid&&p.link(G(kMax))==R::Invalid);
  Manifest z;CK(!z.add(Grant{})&&!z.add(G(kMax))&&z.n==0);}
 { // N4 wrong thread: nothing happens, owner can still proceed
  Producer p(M());R r[5]{};std::thread t([&]{r[0]=p.link(G());r[1]=p.tick(1);r[2]=p.revoke(Why::Operator);r[3]=p.attach();r[4]=p.restart_notice();});t.join();
  for(R x:r){CK(x==R::WrongThread);}
  CK(p.source()==Source::Autonomous&&p.link(G())==R::Ok);}
 { // N5 duplicate producer revokes active authorization
  Producer p(M());CK(p.link(G())==R::Ok&&p.link(G(2))==R::Duplicate&&p.source()==Source::Autonomous&&p.why()==Why::Duplicate);}
 { // N6 revocation triggers; P4 consistent observation keeps the grant
  Producer p(M());CK(p.link(G())==R::Ok&&p.observe(200,0xC0FFEE,3)==R::Ok&&p.source()==Source::Cooperative);
  Producer a(M());a.link(G());a.observe(201,0xC0FFEE,3);CK(a.source()==Source::Autonomous&&a.why()==Why::Profile);
  Producer b(M());b.link(G());b.observe(200,0xBAD,3);CK(b.source()==Source::Autonomous&&b.why()==Why::Unannounced);
  Producer c(M());c.link(G());c.observe(200,0xC0FFEE,4);CK(c.source()==Source::Autonomous&&c.why()==Why::Revision);
  Producer d(M());d.link(G());CK(d.announce_chain_change()==R::Ok&&d.source()==Source::Autonomous&&d.why()==Why::Announced&&d.link(G())==R::Rejected);}
 { // N7 no reentry from callback
  Producer p(M());Log l;l.probe=true;up(p,l);CK(p.tick(1)==R::Ok);
  CK(l.re[0]==R::Busy&&l.re[1]==R::Busy&&l.re[2]==R::Busy&&p.source()==Source::Cooperative&&l.ev.size()==2);}
 { // N8 exhaustion fails closed before reserved values
  Producer p(M());Log l;up(p,l);p.seed_for_test(kMax-2,1);CK(p.tick(1)==R::Capacity&&l.ev.empty());
  Producer q(M());Log m;up(q,m);q.seed_for_test(kMax-3,1);CK(q.tick(1)==R::Ok&&q.tick(2)==R::Capacity&&q.sequence()==kMax-1);
  Producer r(M());Log n;up(r,n);r.seed_for_test(0,kMax-1);CK(r.restart_notice()==R::Capacity&&r.source()==Source::Autonomous&&r.why()==Why::Capacity);}
 std::printf("%d checks, %d failed\n",checks,fails);if(!fails)std::puts("cooperative host model ok");return fails?1:0;}
