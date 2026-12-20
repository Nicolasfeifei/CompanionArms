#include <iterator>
#include <cstddef>
#include <cstdio>
#include <cstdarg>
#include <cwchar>
#include "inventory.hpp"

namespace arms {
static HMODULE module;
static wchar_t ini[MAX_PATH]{},logPath[MAX_PATH]{};

static void paths() {
    wchar_t path[MAX_PATH]{};
    DWORD n=GetModuleFileNameW(module,path,MAX_PATH);
    if(!n || n>=MAX_PATH) return;
    auto sep=std::wcsrchr(path,L'\\');
    if(!sep || sep-path>MAX_PATH-30) return;
    sep[1]=0;
    std::swprintf(ini,MAX_PATH,L"%lsCompanionArms.ini",path);
    std::swprintf(logPath,MAX_PATH,L"%lsCompanionArms.log",path);
}
static void note(const char* fmt,...) {
    if(!*logPath) return;
    FILE* f=_wfopen(logPath,L"a");
    if(!f) return;
    SYSTEMTIME t; GetLocalTime(&t);
    std::fprintf(f,"[%02d:%02d:%02d] ",t.wHour,t.wMinute,t.wSecond);
    va_list args;
    va_start(args,fmt);
    std::vfprintf(f,fmt,args);
    va_end(args);
    std::fputc('\n',f);
    std::fclose(f);
}
struct Settings {
    bool enabled=true,observe=false,longs=true,hands=true,prefer=true;
    int range=35;
    void read() {
        auto opt=[](const wchar_t* key,int d) {
            return int(GetPrivateProfileIntW(L"CompanionArms",key,d,ini));
        };
        enabled=opt(L"Enabled",1)==1;
        observe=opt(L"ObserveOnly",0)!=0;
        longs=opt(L"LongGuns",1)==1;
        hands=opt(L"MirrorHands",1)==1;
        prefer=opt(L"PreferSuppressed",1)==1;
        range=std::clamp(opt(L"Range",35),5,80);
    }
    bool operator==(const Settings& b) const {
        return enabled==b.enabled && observe==b.observe && longs==b.longs
            && hands==b.hands && prefer==b.prefer && range==b.range;
    }
};
struct Session {
    Pair pair{};
    Rack mate{};
    Gate gate{};
    Plan pending{};
    Q nextScan=0,nextParts=0,nextHand=0,deadline=0;
    int seen=-1,carried=-1;
    U lastHand=0;
    bool synced=false,bad=false;
    void reset() {
        if(pair.who>=0) note("Paused: pair unavailable or settings changed");
        *this=Session{};
    }
    void update(Q now,const Settings& cfg) {
        Rack self{},other{};
        Inventory tree;
        nextScan=now+450;
        if(!tree.snapshot(pair,self,other,cfg.prefer,now>=nextParts?nullptr:&mate)) {
            if(!bad) note("Rack unavailable or ambiguous; skipping transfers");
            bad=true;
            synced=false;
            gate.last=-1;
            return;
        }
        bad=false;
        if(now>=nextParts) nextParts=now+5000;
        mate=other;
        synced=true;
        int wanted=self.count(),have=other.count();
        bool change=seen!=wanted || carried!=have;
        if(change) note("Long guns: player=%d partner=%d",wanted,have);
        seen=wanted;
        carried=have;
        if(pending.n) {
            bool ok=true;
            for(int i=0;i<pending.n;++i) {
                auto g=other.find(pending.move[i].id);
                if(!g || !(g->key==pending.move[i].key) || g->carried!=pending.take) ok=false;
            }
            if(!ok && now<deadline) return;
            pending={};
            if(!ok) {
                gate.fail(now);
                note("Transfer unconfirmed; cooldown (failures=%d)",gate.failures);
                return;
            }
            note("Transfer confirmed, partner=%d",have);
            gate.failures=0;
            gate.after=now+900;
        }
        if(!cfg.longs || !gate.ready(wanted,now) || wanted==have) return;
        Plan p=plan(wanted,other,cfg.prefer);
        if(p.shortage && (change || now>=nextShortage)) {
            note("Not enough eligible long guns; no items created");
            nextShortage=now+60000;
        }
        if(!p.n) return;
        // No yield between snapshot and submission. Never touch the controlled ped.
        if(!(api.get<Ped>(id::player)==pair.me) || !(api.get<Ped>(id::secondary)==pair.mate)) return;
        for(int i=0;i<p.n;++i) {
            auto& g=p.move[i];
            if(carries(pair.mate,g.id)==p.take) return;
            note("%s%s %08X suppressed=%d",cfg.observe?"Observe: ":"",p.take?"take":"stow",g.id,g.quiet);
        }
        if(cfg.observe) { gate.after=now+5000; return; }
        if(!submit(pair.mate,tree.inv,p)) {
            gate.fail(now);
            note("Storage request refused (failures=%d)",gate.failures);
        } else {
            pending=p;
            deadline=now+3200;
            gate.after=now+1800;
        }
    }
    Q nextShortage=0;
    void tick(Q now,const Settings& cfg) {
        Pair live{};
        if(!cfg.enabled || !live.locate(cfg.range)) { if(pair.who>=0) reset(); return; }
        if(!(pair==live)) {
            reset(); pair=live;
            note("Partner: %s",pair.who?"Jason":"Lucia");
            nextScan=now+450;
            return;
        }
        if(now>=nextScan) update(now,cfg);
        if(!cfg.hands || now<nextHand) return;
        U a=held(pair.me), b=held(pair.mate);
        Kind mine=classify(a), theirs=classify(b);
        // Even if the inventory cannot be read, a visibly drawn sidearm can be holstered.
        if(mine!=Kind::other && (!synced || pending.n)) {
            if(theirs==Kind::other || theirs==mine) return;
            mine=Kind::other; // never leave a mismatched firearm out during a transfer
        }
        U target=hand(mine,theirs,b,mate,cfg.prefer);
        if(!target) { lastHand=0; return; }
        if(target!=emptyHand && !carries(pair.mate,target)) return;
        if(lastHand!=target) note("%shand -> %08X",cfg.observe?"Observe: ":"",target);
        lastHand=target;
        nextHand=now+(target==emptyHand?240:500);
        if(!cfg.observe && api.get<Ped>(id::player)==pair.me && api.get<Ped>(id::secondary)==pair.mate)
            api.get<U>(id::equip,pair.mate,target,1,0,0,0,0);
    }
};
static bool compatible() {
    if(api.version()!=1794606036u) { note("Unsupported game build %u",api.version()); return false; }
    for(Q n:id::required) if(!api.exists(n)) {
        note("Missing native %08X%08X",U(n>>32),U(n)); return false;
    }
    return true;
}
[[maybe_unused]] static void run() {
    paths();
    if(!*ini || !compatible()) return;
    note("CompanionArms 0.1.0 experimental / 1794606036");
    static Session s{};
    Settings cfg{};
    Q refresh=0;
    for(;;) {
        Q now=GetTickCount64();
        if(now>=refresh) {
            Settings newer{};
            newer.read();
            if(!refresh || !(newer==cfg)) {
                s.reset(); cfg=newer;
                note("enabled=%d observe=%d longs=%d hands=%d suppressors=%d range=%d",
                     cfg.enabled,cfg.observe,cfg.longs,cfg.hands,cfg.prefer,cfg.range);
            }
            refresh=now+2000;
        }
        s.tick(now,cfg);
        api.wait(cfg.enabled?100:500);
    }
}
} // namespace arms
#ifndef ARMS_TEST
extern "C" BOOL WINAPI DllMain(HINSTANCE self,DWORD reason,LPVOID reserved) {
    using namespace arms;
    if(reason==DLL_PROCESS_ATTACH) {
        module=self;
        if(!api.load(GetModuleHandleW(L"ViceHook.dll"))) return FALSE;
        api.reg(self,run);
    }
    if(reason==DLL_PROCESS_DETACH && !reserved && api.unreg) api.unreg(self);
    return TRUE;
}
#endif
