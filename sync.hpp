#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace arms {
using U = std::uint32_t;
using Q = std::uint64_t;
constexpr U emptyHand = 0x5595784F;
constexpr int maxGuns = 96;
struct Guid {
    Q lo{}, hi{};
    bool valid() const { return lo || hi; }
    bool operator==(Guid r) const { return lo == r.lo && hi == r.hi; }
};
enum class Kind { other, pistol, longGun };
struct Gun {
    U id{};
    Guid key{};
    Kind kind{};
    bool carried{}, quiet{};
};
struct Rack {
    std::array<Gun,maxGuns> guns{};
    int n{};
    const Gun* find(U id) const {
        for (int i=0; i<n; ++i) if (guns[i].id==id) return &guns[i];
        return nullptr;
    }
    bool add(Gun g) {
        if (!g.key.valid() || !g.id || n==maxGuns || find(g.id)) return false;
        for (int i=0; i<n; ++i) if (guns[i].key==g.key) return false;
        guns[n++]=g;
        return true;
    }
    int count() const {
        int v=0;
        for(int i=0;i<n;++i) v+=guns[i].carried && guns[i].kind==Kind::longGun;
        return v;
    }
};
struct Plan {
    std::array<Gun,2> move{};
    int n{};
    bool take{};
    int target{};
    bool shortage{};
};
// Only change the difference. Keep an already carried suppressor when stowing.
// No replacement of a gun merely because a better one is available.
inline Plan plan(int wanted,const Rack& other,bool prefer) {
    Plan p{};
    int have=other.count();
    if(wanted<0 || wanted>2 || have>2) return p;
    p.take=wanted>have;
    p.target=wanted;
    int diff=p.take?wanted-have:have-wanted;
    for(int pass=0;pass<2 && p.n<diff;++pass) {
        for(int i=0;i<other.n && p.n<diff;++i) {
            Gun g=other.guns[i];
            if(g.kind!=Kind::longGun || g.carried==p.take) continue;
            if((prefer && g.quiet!=p.take ? 1:0)==pass) p.move[p.n++]=g;
        }
    }
    p.shortage=p.n<diff;
    return p;
}
// Zero means leave the hand alone. A pistol is never a fallback for a rifle.
inline U hand(Kind player,Kind partner,U current,const Rack& rack,bool prefer) {
    if(partner==Kind::pistol || player==Kind::pistol) return 0;
    if(player==Kind::other) return partner==Kind::longGun ? emptyHand : 0;
    const Gun* best=nullptr;
    int score=-1;
    for(int i=0;i<rack.n;++i) {
        const Gun& g=rack.guns[i];
        if(!g.carried || g.kind!=player) continue;
        int rank=(prefer && g.quiet?2:0)+(g.id==current?1:0);
        if(rank>score) { best=&g; score=rank; }
    }
    if(!best) return 0;
    return current==best->id ? 0 : best->id;
}
struct Gate {
    int last=-1, repeats=0, failures=0;
    Q after=0;
    bool ready(int wanted,Q now) {
        if(wanted!=last) { last=wanted; repeats=1; failures=0; return false; }
        if(repeats<2) ++repeats;
        return repeats>=2 && failures<2 && now>=after;
    }
    void fail(Q now) { ++failures; after=now+5000; }
};
} // namespace arms
