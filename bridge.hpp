#pragma once
#ifndef NOMINMAX
#define NOMINMAX 1
#endif
#if !defined(_WIN32_WINNT) || _WIN32_WINNT < 0x0601
#undef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstring>
#include <type_traits>
#include "sync.hpp"

// The small subset common to ViceHook 0.3.4 and later. See THIRD_PARTY.md.
namespace arms {
using Ped=Guid; // two opaque cells, NOT a GTA V integer handle
struct Vec { float x,y,z,w; };
static_assert(sizeof(void*)==8 && sizeof(Ped)==16 && sizeof(Vec)==16);
struct Bridge {
    void (*reg)(HMODULE,void(*)());
    void (*unreg)(HMODULE);
    void (*wait)(DWORD);
    U (*version)();
    BOOL (*exists)(Q);
    void (*init)(Q);
    void (*push)(Q);
    Q* (*call)();
    template<typename T> bool bind(HMODULE dll,T& fn,const char* name) {
        FARPROC p=GetProcAddress(dll,name);
        std::memcpy(&fn,&p,sizeof fn);
        return fn!=nullptr;
    }
    bool load(HMODULE dll) {
        return dll && bind(dll,reg,"scriptRegister") && bind(dll,unreg,"scriptUnregister")
            && bind(dll,wait,"scriptWait") && bind(dll,version,"getGameVersion")
            && bind(dll,exists,"nativeExists") && bind(dll,init,"nativeInit")
            && bind(dll,push,"nativePush64") && bind(dll,call,"nativeCall");
    }
    template<typename A> void arg(A x) {
        static_assert(sizeof x<=16 && std::is_trivially_copyable_v<A>);
        Q words[2]{};
        std::memcpy(words,&x,sizeof x);
        push(words[0]);
        if constexpr(sizeof x>8) push(words[1]);
    }
    template<typename T, typename... A> T get(Q id,A... args) {
        init(id);
        (arg(args),...);
        Q* cells=call();
        T result{};
        if(cells) std::memcpy(static_cast<void*>(&result),cells,sizeof result);
        return result;
    }
} api{};

namespace id {
constexpr Q player=0x6471F11FF69D8A77, secondary=0xDA47D31E9BE29968,
    character=0xCFF4391AEED220A9, ped=0x9351E011CE38F58E,
    exists=0xD1F0E9882BD42914, dead=0x18AFB44582A4E077,
    vehicle=0xE2DA35F466854298, ragdoll=0xA7E3A4AAB81B1688,
    swim=0xED6A4B3D621CD89C, climb=0xB74019DCAC1734B0,
    coords=0x6C660BB25792A0F9, switching=0xAD6886E212DF34E0,
    loading=0x6F9A64F38E2B40A7, scene=0x5729033625EDA6F2,
    black=0x20D007B80AB8D37F, inventory=0x5C09919CEC2DCB5D,
    find=0xE7A37576779202C1, read=0x3B546F7668FF1710, child=0xD4C7C4BB3265B7A0,
    valid=0xA30CCB4C6C838EE9, group=0xAE6600DA1235EB35,
    carrying=0x2BD74AAD0D65E791, held=0x465FE2ABC5781BB4,
    equip=0xAB6883F352096D4D, storage=0xFC28595CA0088AF6;
constexpr Q required[]={player,secondary,character,ped,exists,dead,vehicle,ragdoll,swim,climb,
    coords,switching,loading,scene,black,inventory,find,read,child,valid,group,carrying,held,equip,storage};
}
constexpr U jason=0x072B3FF4, lucia=0xD058819F;
constexpr U slots[]={0xD07C7F8D,0xDEA71BFA}; // Jason, Lucia
inline Ped lead(U name) {
    auto c=api.get<Ped>(id::character,name);
    return c.valid()?api.get<Ped>(id::ped,c):Ped{};
}
inline bool available(Ped p) {
    return p.valid() && api.get<U>(id::exists,p) && !api.get<U>(id::dead,p)
        && !api.get<U>(id::ragdoll,p)
        && !api.get<U>(id::swim,p) && !api.get<U>(id::climb,p);
}
inline bool ridingIn(Ped p) { return api.get<U>(id::vehicle,p,1,0,0)!=0; }
constexpr Q clearSecondary=0x06DF28F8E8931309;
constexpr Q shooting=0x32F80E5ECB9E97D7;
// Kerosene weapon catalog, categories 0-7. Only used for read-only carry checks.
constexpr U fallbackIds[]={
    0x63701876,0x29EB8AE0,0x362C337E,0xB46F4EFE,0x5875B5DC,0x58A6DAA2,
    0x9FCAD864,0xA0F6D6A7,0x63900E61,0xB0942FB7,0x796A1F2A,0xA96D4140,
    0x40C2BFB8,0x78F78BAD,0x5EA6E528,0x3B209582,0x42A2194A,0x9B877501,
    0xEDDA1BF8,0x241C85A2,0x817F229B,0xD20C3144,0x298D4E30,0x1CDD313E,
    0x01B42DD9,0x5DD5E66D,0xB371B958,0xE685E32F,0xACBF3E81,0xCF339C0D,
    0x77080F3E,0x5694B416,0x73C0E6BD,0xF238661C,0x2E40179C,0xA4C51AAE,
    0x218CBD7D,0x8A47693C,0x62315124,0x6EE185AC,0xDD26FA33,0x3A7F4DE1,
    0xF6A49C8C,0xF6F083A9,0x2F824957,0x13A8DC79,0x3DB03763,0xC4E9D4ED,
    0xD1882243,0xF2FB85F4
};
struct Pair {
    Ped me{}, mate{};
    int who=-1;
    bool operator==(const Pair& b) const { return me==b.me && mate==b.mate && who==b.who; }
    bool locate(int metres) {
        for(Q n:{id::loading,id::black,id::switching,id::scene}) if(api.get<U>(n)) return false;
        me=api.get<Ped>(id::player);
        mate=api.get<Ped>(id::secondary);
        if(me==mate || !available(me) || !available(mate)) return false;
        Ped a=lead(jason), b=lead(lucia);
        if(me==a && mate==b) who=0;
        else if(me==b && mate==a) who=1;
        else return false;
        Vec x=api.get<Vec>(id::coords,me,1), y=api.get<Vec>(id::coords,mate,1);
        float dx=x.x-y.x,dy=x.y-y.y,dz=x.z-y.z;
        return dx*dx+dy*dy+dz*dz<=metres*metres;
    }
};
inline U held(Ped p) {
    alignas(16) Q out[2]{};
    api.get<U>(id::held,p,out,0,0);
    return U(out[0]);
}
inline bool carries(Ped p,U w) { return api.get<U>(id::carrying,p,w)!=0; }
constexpr U joaat(const char* s) {
    U h=0;
    while(*s) { h+=U(*s++); h+=h<<10; h^=h>>6; }
    h+=h<<3; h^=h>>11; return h+(h<<15);
}
inline Kind classify(U w) {
    if(!w || w==emptyHand || !api.get<U>(id::valid,w)) return Kind::other;
    switch(api.get<U>(id::group,w)) {
        case joaat("group_pistol"): case joaat("group_revolver"): return Kind::pistol;
        case joaat("group_smg"): case joaat("group_rifle"): case joaat("group_repeater"):
        case joaat("group_shotgun"): case joaat("group_sniper"): case joaat("group_mg"):
            return Kind::longGun;
        default: return Kind::other;
    }
}
// Binary layout of the game's storage request, build 1794606036.
struct Transfer {
    Q reserved;
    int inv;
    unsigned char guid[16];
    int direction;
    unsigned char draw,padding[15];
};
struct Batch {
    Q reserved;
    U size,capacity,stride,flag;
    Q padding[2];
    Transfer* items[16];
    Transfer pool[16];
    void prepare(int inv,const Plan& p) {
        *this={};
        stride=sizeof(void*); flag=1;
        for(int i=0;i<p.n;++i) {
            auto& e=pool[i];
            e.inv=inv;
            std::memcpy(e.guid,&p.move[i].key,16);
            e.direction=p.take?2:1;
            items[i]=&e;
        }
        size=capacity=p.n;
    }
};
static_assert(sizeof(Transfer)==48 && offsetof(Transfer,guid)==12 && offsetof(Transfer,direction)==28
    && offsetof(Transfer,draw)==32 && offsetof(Batch,items)==40 && offsetof(Batch,pool)==168);
constexpr Q inventoryEquip=0x7AD89F2F8CBCEE1D, currentVehicle=0xE5D157829F6B52FE,
            lastVehicle=0xF4F4E615D069188D;
inline Ped nearbyVehicle(const Pair& pair) {
    Ped v{};
    if(ridingIn(pair.mate) && api.exists(currentVehicle))
        v=api.get<Ped>(currentVehicle,pair.mate,0);
    else if(api.exists(lastVehicle)) v=api.get<Ped>(lastVehicle);
    if(!v.valid() || !api.get<U>(id::exists,v)) return {};
    Vec pos=api.get<Vec>(id::coords,v,1);
    for(auto p:{pair.me,pair.mate}) {
        Vec a=api.get<Vec>(id::coords,p,1);
        float x=a.x-pos.x,y=a.y-pos.y,z=a.z-pos.z;
        if(!(x*x+y*y+z*z<144)) return {};
    }
    return v;
}
inline int setInventoryEquipped(int inv,Guid guid,bool enabled) {
    alignas(16) Guid key[2]={guid,{}};
    return api.get<int>(inventoryEquip,inv,key,int(enabled),0u);
}
inline bool submit(Ped mate,int inv,const Plan& plan,Ped vehicle) {
    // The game can consume the list asynchronously. Never use a stack pointer.
    static Batch pending[16]{};
    static U next=0;
    auto& b=pending[next++%16];
    b.prepare(inv,plan);
    return api.get<U>(id::storage,mate,vehicle,&b)!=0;
}
} // namespace arms
