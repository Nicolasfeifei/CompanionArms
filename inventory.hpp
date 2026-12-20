#pragma once
#include "bridge.hpp"

namespace arms {
// Suppressor component IDs (including integral units), from Kerosene 1.0.2.1 data.
// Count a component only if fitted. Owning an unused part does not qualify.
inline bool suppressor(U id) {
    static constexpr U parts[]={
        0x00E351C7,0x047BB728,0x085E77E2,0x0F16CC5E,0x133CF67A,0x153ADEB3,
        0x23EA9F82,0x246E6E8B,0x2CFFE32A,0x2E809D09,0x31C13B2F,0x37B0CC57,
        0x402D509C,0x4038C079,0x42B2465F,0x44FB9C6F,0x45CB688C,0x4CDD20B8,
        0x50C0E27C,0x510E465F,0x5AF60ACD,0x5CAB5062,0x68553697,0x7149C682,
        0x724FB99D,0x7718131B,0x83F1190E,0x91F589DF,0x9633BD93,0x9E421181,
        0xA789560F,0xABE5BE21,0xACC192B1,0xAF9EDAC0,0xB6C0D3D7,0xBD2C032C,
        0xBF1579AD,0xC434F4E4,0xC7EAA549,0xD0517E67,0xD1B184C9,0xD4E0CEAB,
        0xD9554CCD,0xDCC9B6E9,0xE08CC7D5,0xE6F7AF55,0xE781E926,0xEAAFF938,
        0xEE1562E6,0xEEAD0309,0xF70AEB6B,0xF9AC5A7E,0xFAC599CF
    };
    return std::binary_search(std::begin(parts),std::end(parts),id);
}
struct alignas(16) Record {
    unsigned char data[256]{};
    template<typename T> T at(int offset) const {
        T v{};
        std::memcpy(static_cast<void*>(&v),data+offset,sizeof v);
        return v;
    }
    Guid key() const { return at<Guid>(0); }
    Guid parent() const { return at<Guid>(20); }
    U item() const { return at<U>(16); }
    U slot() const { return at<U>(36); }
    U children() const { return at<U>(56); }
};
struct Inventory {
    Guid characterKey{},lockerKey{};
    int inv=-1, playerInv=-1;
    const char* why="inventory";
    U detail=0;
    int budget=0;
    bool read(Guid key,Record& r) {
        alignas(16) Guid g[2]={key,{}};
        r={};
        return key.valid() && api.get<U>(id::read,inv,g,r.data,0) && r.key()==key;
    }
    bool child(const Record& parent,U i,Record& r) {
        alignas(16) Guid g[2]={parent.key(),{}};
        r={};
        return --budget>=0 && api.get<U>(id::child,inv,g,i,r.data) && r.key().valid();
    }
    bool root(Record& r) {
        alignas(16) Guid zero[2]{}, g[2]{};
        why="wardrobe/wallet lookup";
        if(!api.get<U>(id::find,inv,zero,0x350BCC77u,0x3DABBFA7u,g)
           && !api.get<U>(id::find,inv,zero,0x7C407083u,0xF8248DC6u,g)) return false;
        why="inventory parent";
        for(int i=0;i<8;++i) {
            if(!read(g[0],r)) return false;
            g[0]=r.parent();
            if(!g[0].valid()) return true;
        }
        return false;
    }
    bool select(const Record& from,U item,U slot,Record& result) {
        if(from.children()>512) return false;
        for(U i=0;i<from.children();++i) {
            Record x;
            if(!child(from,i,x)) continue;
            if(x.item()==item && (!slot || slot==x.slot())) { result=x; return true; }
        }
        return false;
    }
    bool fitted(const Record& r,int depth,bool& yes) {
        if(r.children()>128) return false;
        for(U i=0;i<r.children() && !yes;++i) {
            Record c;
            if(!child(r,i,c)) return false;
            if(c.data[40] && suppressor(c.item())) yes=true;
            if(!yes && depth<2 && c.children() && !fitted(c,depth+1,yes)) return false;
        }
        return true;
    }
    bool scan(const Record& root,Ped ped,int who,Rack& rack,bool parts,const Rack* cache) {
        Record owner,locker;
        detail=slots[who];
        why="owner";
        if(!select(root,0x4F31C2D3,slots[who],owner)) return false;
        why="locker";
        if(!select(owner,0x7A2BBA25,0,locker) || locker.children()>512) return false;
        if(!(locker.parent()==owner.key()) || !(owner.parent()==root.key())) return false;
        characterKey=owner.key();
        lockerKey=locker.key();
        for(U i=0;i<locker.children();++i) {
            why="weapon record";
            Record w;
            if(!child(locker,i,w) || !(w.parent()==lockerKey)) return false;
            if(w.slot()!=0x7A78C04D) continue; // exclude inaccessible, thrown and special slots
            Kind k=classify(w.item());
            if(k==Kind::other) continue;
            Gun gun{w.item(),w.key(),k,carries(ped,w.item()),false};
            if(parts) {
                auto old=cache?cache->find(gun.id):nullptr;
                if(old && old->key==gun.key) gun.quiet=old->quiet;
                else if(!fitted(w,0,gun.quiet)) gun.quiet=false;
            }
            if(k==Kind::pistol && rack.find(gun.id)) continue;
            if(!rack.add(gun)) { why="duplicate or invalid gun"; detail=gun.id; return false; }
        }
        why="unexpected carry count";
        return rack.count()<=2;
    }
    bool snapshot(const Pair& pair,Rack& self,Rack& other,bool prefer,const Rack* cache) {
        // Opaque 32-bit IDs can have the sign bit set. Only -1 is invalid.
        playerInv=api.get<int>(id::inventory,pair.me);
        inv=api.get<int>(id::inventory,pair.mate);
        why="invalid inventory handle";
        if(playerInv==-1 || inv==-1) return false;
        budget=4096;
        Record r;
        detail=slots[1-pair.who];
        if(!root(r) || !scan(r,pair.mate,1-pair.who,other,prefer,cache)) return false;
        Inventory player;
        player.inv=playerInv;
        player.budget=4096;
        player.detail=slots[pair.who];
        if(!player.root(r) || !player.scan(r,pair.me,pair.who,self,false,nullptr)) {
            detail=player.detail;
            why=player.why;
            return false;
        }
        why="carry mismatch";
        // If a gun is demonstrably carried but the matching character branch
        // has no entry for it, don't let an incomplete snapshot turn into a zero.
        for(int i=0;i<other.n;++i) {
            auto& g=other.guns[i];
            if(g.kind==Kind::longGun && !self.find(g.id) && carries(pair.me,g.id)) return false;
        }
        for(int i=0;i<self.n;++i) {
            auto& g=self.guns[i];
            if(g.kind==Kind::longGun && !other.find(g.id) && carries(pair.mate,g.id)) return false;
            for(int j=0;j<other.n;++j)
                if(self.guns[i].key==other.guns[j].key) return false;
        }
        auto consistent=[](Ped p,const Rack& rack) {
            U h=held(p);
            if(classify(h)!=Kind::longGun) return true;
            auto gun=rack.find(h);
            return gun && gun->carried;
        };
        why="held weapon mismatch";
        if(!consistent(pair.me,self) || !consistent(pair.mate,other)) return false;
        return true;
    }
};
} // namespace arms
