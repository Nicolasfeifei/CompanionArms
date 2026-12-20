#pragma once
#include "inventory.hpp"

namespace arms {
// 1.0.2.1 only. The trunk wrapper gets the active inventory from a global.
// Resolve the secondary protagonist's inventory instead and request the same
// one-item operation. No game memory writes, item creation or control changes.
struct CarryEngine {
    Q base=0;
    using Resolve=Q(*)(const Ped*);
    using ByPed=Q(*)(U);
    using ById=Q(*)(Q,int);
    using Find=Q(*)(U,Q,const Guid*);
    using WeaponSlot=unsigned char(*)(U);
    using Take=void(*)(Q,U*,Q,Q,U);
    using Stow=void(*)(Q,U*,Q);
    Resolve resolve=nullptr;
    ByPed byPed=nullptr;
    ById byId=nullptr;
    Find find=nullptr;
    WeaponSlot weaponSlot=nullptr;
    Take take=nullptr;
    Stow stow=nullptr;
    Q managerAddress=0;
    U mismatch=0;

    template<class T> static bool read(Q address,T& out) {
        SIZE_T got=0;
        return address>=65536 && ReadProcessMemory(GetCurrentProcess(),
            reinterpret_cast<const void*>(address),&out,sizeof out,&got) && got==sizeof out;
    }
    static Q ptr(Q address) { Q v=0; return read(address,v)?v:0; }
    static Guid internal(Guid wire) {
        return {(wire.lo<<32)|(wire.lo>>32),(wire.hi<<32)|(wire.hi>>32)};
    }
    static U signature(const unsigned char* bytes) {
        U sum=0;
        for(int i=0;i<32;++i) sum=sum*131u+bytes[i];
        return sum;
    }
    static constexpr U marks[][2]={
        {0xB44D50,0xF9752300},{0xC59A70,0x49AEB763},{0x1794CB0,0xCD695363},
        {0x2EE5710,0x5015B9E3},{0x4E2EE0,0x501C24CB},{0x526E340,0x55208EEE},
        {0x50AB0D0,0x20EE98F2},{0x44EF440,0xE074BFE8}
    };
    bool open() {
        void* (*getBase)()=nullptr;
        if(api.version()!=1794606036 || !api.bind(GetModuleHandleW(L"ViceHook.dll"),getBase,"getGameBase")) return false;
        base=reinterpret_cast<Q>(getBase());
        if(!base) return false;
        for(const auto& mark:marks) {
            unsigned char bytes[32]{};
            MEMORY_BASIC_INFORMATION mem{};
            auto address=reinterpret_cast<const void*>(base+mark[0]);
            if(!VirtualQuery(address,&mem,sizeof mem) || reinterpret_cast<Q>(mem.AllocationBase)!=base
               || !(mem.Protect & (PAGE_EXECUTE_READ|PAGE_EXECUTE_READWRITE|PAGE_EXECUTE_WRITECOPY))
               || !read(base+mark[0],bytes) || signature(bytes)!=mark[1]) {
                mismatch=mark[0]; return false;
            }
        }
        managerAddress=base+0xA922BD8;
        resolve=reinterpret_cast<Resolve>(base+0x526E340);
        byPed=reinterpret_cast<ByPed>(base+0x50AB0D0);
        byId=reinterpret_cast<ById>(base+0xB44D50);
        find=reinterpret_cast<Find>(base+0xC59A70);
        weaponSlot=reinterpret_cast<WeaponSlot>(base+0x4E2EE0);
        take=reinterpret_cast<Take>(base+0x1794CB0);
        stow=reinterpret_cast<Stow>(base+0x2EE5710);
        return true;
    }
    const char* request(Ped mate,const Inventory& tree,const Gun& gun,bool pickup,U& transaction,int& field58) const {
        int inv=tree.inv;
        if(!resolve || inv==-1 || !mate.valid() || gun.kind!=Kind::longGun ||
           !gun.key.valid() || gun.carried==pickup) return "unsupported or stale";
        alignas(16) Ped handle=mate;
        Q actor=resolve(&handle),manager=ptr(managerAddress);
        U index=0;
        if(!actor || !manager || !read(actor+0x9c,index)) return "no actor or manager";
        Q bag=byPed(index);
        if(!bag || bag!=byId(manager,inv) || ptr(bag+0x198)!=bag) return "actor inventory mismatch";
        Q map=ptr(bag+0x10),table=ptr(map+0x68);
        U size=0;
        if(!map || !table || !read(map+0x60,size) || !size) return "no inventory table";
        alignas(16) Guid key=internal(gun.key);
        Q item=find(size,table,&key);
        Guid actual{};
        if(!item || !read(item+0x20,actual) || !(actual==key)) return "original GUID not found";
        Q definition=ptr(item+0x38);
        U model=0,slot=0;
        if(!definition || !read(definition+8,model) || model!=gun.id) return "model mismatch";
        if(!read(item+0x40,slot) || slot!=0x7A78C04D || !weaponSlot(slot)) return "not a weapon slot";
        // A stored item's +58 field need not equal the recipient inventory.
        // Require the live item to belong to the same locker and character
        // that we just enumerated, even if the map is shared by both leads.
        if(!read(item+0x58,field58)) return "missing inventory field";
        if(field58==tree.playerInv) return "player inventory field";
        if(!pickup && field58!=-1 && field58!=inv) return "unexpected carrier";
        Q locker=ptr(item+0x30),actorNode=locker?ptr(locker+0x30):0;
        Guid l{},a{};
        if(!locker || !actorNode || !tree.lockerKey.valid() || !tree.characterKey.valid()
           || !read(locker+0x20,l) || !(l==internal(tree.lockerKey))
           || !read(actorNode+0x20,a) || !(a==internal(tree.characterKey)))
            return "original branch mismatch";
        alignas(16) U receipt[16]{};
        if(pickup) take(bag+0x190,receipt,item,0x100000001ull,0x7F13EB4Au);
        else stow(bag+0x190,receipt,item);
        transaction=receipt[0];
        return nullptr; // not a success indication; check the live carry set
    }
};
inline CarryEngine engine{};
} // namespace arms
