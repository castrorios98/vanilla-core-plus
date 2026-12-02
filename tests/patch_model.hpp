#pragma once
// Synthetic owned byte buffer. No arbitrary memory pointers or game addresses.
// This fixture models safety conditions only, not a native patch implementation.
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
namespace vcp::test {
enum class PatchResult { Ok, Invalid, Conflict, Full, Missing, Mismatch, AlreadyApplied, NotApplied, Busy, RecoveredFailure, Indeterminate, Blocked };
struct Site {
    std::size_t offset=0,length=0;
    std::array<std::uint8_t,16> expected{},replacement{};
};
class PatchModel {
public:
    using Token=std::uint64_t;
    static constexpr std::size_t imageSize=256,capacity=16;
    using Image=std::array<std::uint8_t,imageSize>;
    explicit PatchModel(Image image) noexcept: image_(image) {}
    PatchModel(const PatchModel&)=delete;
    PatchModel& operator=(const PatchModel&)=delete;
    const Image& image() const noexcept {return image_;}
    bool blocked() const noexcept {return blocked_;}
    static constexpr std::size_t noFault=std::numeric_limits<std::size_t>::max();
    struct FaultPlan {
        std::size_t failWrite=noFault,failUndo=noFault;
        std::size_t externalOffset=noFault;
        std::uint8_t externalByte=0;
    };
    PatchResult reserve(const Site& site,Token& out) noexcept {
        if(blocked_)return PatchResult::Blocked;
        if(!site.length || site.length>site.expected.size() || site.offset>imageSize ||
           site.length>imageSize-site.offset)return PatchResult::Invalid;
        bool different=false;
        for(std::size_t i=0;i<site.length;++i)different|=site.expected[i]!=site.replacement[i];
        if(!different)return PatchResult::Invalid;
        for(const auto& e:entries_)if(e.token && site.offset<e.site.offset+e.site.length &&
            e.site.offset<site.offset+site.length)return PatchResult::Conflict;
        for(auto& e:entries_)if(!e.token){
            if(next_==std::numeric_limits<Token>::max())return PatchResult::Full;
            e={next_++,site,false};out=e.token;return PatchResult::Ok;
        }
        return PatchResult::Full;
    }
    PatchResult apply(Token token) noexcept {
        if(blocked_)return PatchResult::Blocked;
        auto* e=find(token);if(!e)return PatchResult::Missing;
        if(e->applied)return PatchResult::AlreadyApplied;
        if(!matches(e->site,e->site.expected))return PatchResult::Mismatch;
        copy(e->site,e->site.replacement);e->applied=true;return PatchResult::Ok;
    }
    PatchResult revert(Token token) noexcept {
        if(blocked_)return PatchResult::Blocked;
        auto* e=find(token);if(!e)return PatchResult::Missing;
        if(!e->applied)return PatchResult::NotApplied;
        // Never restore old bytes over foreign or partially modified content.
        if(!matches(e->site,e->site.replacement))return PatchResult::Mismatch;
        copy(e->site,e->site.expected);e->applied=false;return PatchResult::Ok;
    }
    PatchResult release(Token token) noexcept {
        if(blocked_)return PatchResult::Blocked;
        auto* e=find(token);if(!e)return PatchResult::Missing;
        if(e->applied)return PatchResult::Busy;
        *e={};return PatchResult::Ok;
    }
    // Model a batch of disjoint sites. Every byte and claim is preflighted.
    // Fault indices count successful byte writes before an injected failure.
    PatchResult applyBatch(const std::array<Token,capacity>& tokens,std::size_t count,
                           FaultPlan fault) noexcept {
        if(blocked_)return PatchResult::Blocked;
        if(!count || count>capacity)return PatchResult::Invalid;
        std::array<Entry*,capacity> selected{};
        for(std::size_t i=0;i<count;++i){
            auto* e=find(tokens[i]);if(!e)return PatchResult::Missing;
            if(e->applied)return PatchResult::AlreadyApplied;
            for(std::size_t j=0;j<i;++j)if(selected[j]==e)return PatchResult::Invalid;
            if(!matches(e->site,e->site.expected))return PatchResult::Mismatch;
            selected[i]=e;
        }
        struct ByteWrite {std::size_t offset=0;std::uint8_t before=0,after=0;};
        std::array<ByteWrite,capacity*16> touched{};
        std::size_t written=0;
        for(std::size_t i=0;i<count;++i){
            const auto& s=selected[i]->site;
            for(std::size_t j=0;j<s.length;++j){
                if(written==fault.failWrite){
                    if(fault.externalOffset<imageSize)
                        image_[fault.externalOffset]=fault.externalByte;
                    // Inspect all touched bytes before compensating any.
                    for(std::size_t k=0;k<written;++k)
                        if(image_[touched[k].offset]!=touched[k].after){
                            blocked_=true;return PatchResult::Indeterminate;
                        }
                    std::size_t undone=0;
                    while(written){
                        if(undone==fault.failUndo){
                            blocked_=true;return PatchResult::Indeterminate;
                        }
                        const auto& w=touched[--written];
                        image_[w.offset]=w.before;++undone;
                    }
                    return PatchResult::RecoveredFailure;
                }
                const auto p=s.offset+j;
                touched[written++]={p,image_[p],s.replacement[j]};
                image_[p]=s.replacement[j];
            }
        }
        for(std::size_t i=0;i<count;++i)selected[i]->applied=true;
        return PatchResult::Ok;
    }
    // Fixture-only simulation of another mod touching a byte.
    bool externalChange(std::size_t offset,std::uint8_t byte) noexcept {
        if(offset>=imageSize)return false;
        image_[offset]=byte;return true;
    }
private:
    struct Entry {Token token=0;Site site{};bool applied=false;};
    Entry* find(Token token) noexcept {
        if(!token)return nullptr;
        for(auto& e:entries_)if(e.token==token)return &e;
        return nullptr;
    }
    bool matches(const Site& s,const std::array<std::uint8_t,16>& bytes) const noexcept {
        for(std::size_t i=0;i<s.length;++i)if(image_[s.offset+i]!=bytes[i])return false;
        return true;
    }
    void copy(const Site& s,const std::array<std::uint8_t,16>& bytes) noexcept {
        for(std::size_t i=0;i<s.length;++i)image_[s.offset+i]=bytes[i];
    }
    Image image_{};
    std::array<Entry,capacity> entries_{};
    Token next_=1;
    bool blocked_=false;
};
}
