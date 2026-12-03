#pragma once
// CORE-015: host-only MODEL of the COMPAT-012 cooperative producer + restart-notice contract.
// Spec: vanilla-core-plus docs/COMPAT-012-native-candidate.md @94aa1a4 (blob 3cb3a73). Result codes and event fields mirror
// include/vcp/compat_abi.h @3c9ecfe (not included: that header is Win32 x86 only). Pure state machine: no hook, no memory
// access, no GTA, no ASI. It is NOT an accreditation: the manifest is empty by default and everything fails closed.
#include <array>
#include <cstdint>
#include <thread>
namespace cop {
enum class R : std::uint32_t { Ok=0, Invalid=1, Absent=4, Stale=7, Busy=8, WrongThread=9, Duplicate=10, Capacity=11, Rejected=13 };
enum class Site : std::uint32_t { Tick=0, Restart=3 };
enum class Source { Autonomous, Cooperative, Draining };
enum class Why { None, Announced, Unannounced, Profile, Revision, Duplicate, Operator, Capacity };
constexpr std::uint32_t kBoot=1, kPauseResume=2, kRestart=4, kSaveChange=8, kFailedLoad=16, kAll=31; // COMPAT-012 routes
constexpr std::uint64_t kMax=UINT64_MAX; // reserved, as in the ABI: fail closed before exhaustion
struct Event { Site site; std::uint64_t epoch, sequence; };
// One authorization = one process instance + module profile + Core generation + producer revision (+ chain digest).
struct Grant { std::uint64_t instance=0, profile=0, generation=0, revision=0, chain=0; std::uint32_t coverage=0; };
inline bool operator==(const Grant& a,const Grant& b){return a.instance==b.instance&&a.profile==b.profile&&a.generation==b.generation&&a.revision==b.revision&&a.chain==b.chain&&a.coverage==b.coverage;}
struct Manifest { // records exact reviewed grants; empty by default
 std::array<Grant,8> g{}; unsigned n=0;
 bool add(const Grant& x){if(n>=g.size()||!x.instance||!x.profile||!x.generation||x.generation==kMax||!x.revision||!x.chain)return false;g[n++]=x;return true;}
 bool has(const Grant& x) const {for(unsigned i=0;i<n;++i)if(g[i]==x)return true;return false;} };

class Producer {
public:
 using Sink=void(*)(void*,const Event&);
 explicit Producer(const Manifest& m):man_(m),owner_(std::this_thread::get_id()){}
 void set_sink(Sink s,void* u){sink_=s;user_=u;}
 // Admission. Duplicate producer revokes the active authorization (spec: revoke on duplicate/ambiguous).
 R link(const Grant& g){ if(const R r=gate();r!=R::Ok)return r;
  if(state_!=Source::Autonomous){if(state_==Source::Cooperative)revoke_(Why::Duplicate);return R::Duplicate;}
  if(!g.instance||!g.profile||!g.generation||g.generation==kMax||!g.revision||!g.chain)return R::Invalid;
  if(g.generation<=burned_||!man_.has(g)||g.coverage!=kAll)return R::Rejected; // used/stale generation, unreviewed, partial coverage
  grant_=g;state_=Source::Cooperative;why_=Why::None;epoch_=1;seq_=0;ready_=false;pendingEpoch_=true;inTransition_=false;return R::Ok;}
 R attach(){ if(const R r=gate();r!=R::Ok)return r; if(state_!=Source::Cooperative)return R::Absent; if(consumers_>=8)return R::Capacity;++consumers_;return R::Ok;}
 R detach(){ if(const R r=gate();r!=R::Ok)return r; if(!consumers_)return R::Invalid; --consumers_;
  if(state_==Source::Draining&&!consumers_){state_=Source::Autonomous;}
  return R::Ok;} // autonomous only after confirmed removal
 // Primary restart notice: invalidate BEFORE resume; a second notice in the same transition stays invalid, one epoch bump.
 R restart_notice(){ if(const R r=gate();r!=R::Ok)return r; if(state_!=Source::Cooperative)return R::Absent;
  if(epoch_>=kMax-1){revoke_(Why::Capacity);return R::Capacity;}
  ready_=false;pendingEpoch_=true;if(!inTransition_){inTransition_=true;++epoch_;}return R::Ok;}
 R world_usable(){ if(const R r=gate();r!=R::Ok)return r; if(state_!=Source::Cooperative)return R::Absent; ready_=true;return R::Ok;}
 // One clock sample per call. New epoch is published before the first tick of that epoch.
 R tick(std::uint64_t frame){ if(const R r=gate();r!=R::Ok)return r;
  if(state_==Source::Autonomous)return R::Absent;
  if(state_==Source::Draining)return R::Stale; // no parallel path while draining
  if(!ready_)return R::Rejected;
  if(frame==last_)return R::Duplicate;
  if(frame<last_)return R::Stale;
  const std::uint64_t need=pendingEpoch_?2:1; if(seq_>=kMax-need)return R::Capacity;
  last_=frame; if(pendingEpoch_){emit({Site::Restart,epoch_,++seq_});pendingEpoch_=false;inTransition_=false;}
  emit({Site::Tick,epoch_,++seq_}); return R::Ok;}
 R revoke(Why w){ if(const R r=gate();r!=R::Ok)return r; if(state_!=Source::Cooperative)return R::Absent; revoke_(w);return R::Ok;}
 R announce_chain_change(){return revoke(Why::Announced);}
 // Revalidation against what the producer observes now; any mismatch revokes.
 R observe(std::uint64_t profile,std::uint64_t chain,std::uint64_t revision){ if(const R r=gate();r!=R::Ok)return r; if(state_!=Source::Cooperative)return R::Absent;
  if(profile!=grant_.profile)revoke_(Why::Profile); else if(chain!=grant_.chain)revoke_(Why::Unannounced); else if(revision!=grant_.revision)revoke_(Why::Revision);
  return R::Ok;}
 Source source()const{return state_;} Why why()const{return why_;} std::uint64_t epoch()const{return epoch_;}
 std::uint64_t sequence()const{return seq_;} std::uint64_t last_frame()const{return last_;}
 void seed_for_test(std::uint64_t seq,std::uint64_t epoch){seq_=seq;epoch_=epoch;} // test-only: exercise exhaustion
private:
 R gate()const{ if(std::this_thread::get_id()!=owner_)return R::WrongThread; if(dispatching_)return R::Busy; return R::Ok;} // no reentry from callbacks
 void revoke_(Why w){why_=w;burned_=grant_.generation;ready_=false;state_=consumers_?Source::Draining:Source::Autonomous;} // last_ is kept
 void emit(const Event& e){if(!sink_)return;dispatching_=true;sink_(user_,e);dispatching_=false;}
 Manifest man_; std::thread::id owner_; Sink sink_=nullptr; void* user_=nullptr; Grant grant_{};
 Source state_=Source::Autonomous; Why why_=Why::None;
 std::uint64_t epoch_=0,seq_=0,last_=0,burned_=0; unsigned consumers_=0; bool ready_=false,pendingEpoch_=false,inTransition_=false,dispatching_=false;
};
}
