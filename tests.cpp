#define ARMS_TEST
#include "plugin.cpp"
#include <cassert>
#include <map>
#include <vector>
using namespace arms;

namespace fake {
Q native, args[16], result[2];
int poses=0;
int scans=0;
int invIds[]={-1073741821,-1073741822};
int argc=0, transfers=0, draws=0, leadIndex=0;
bool refuse=false, delay=false, loading=false, stranger=false, broken=false, riding=false;
Ped heroes[2]={{5,101},{6,102}};
U hands[2]={emptyHand,emptyHand};
std::map<int,Record> db;
std::map<int,std::vector<int>> children;
bool on[2][256]{};
void node(int key,int parent,U item,U slot=0,bool fitted=false) {
    auto& r=db[key];
    Guid g{Q(key),0}, p{Q(parent),0};
    std::memcpy(r.data,&g,16);
    std::memcpy(r.data+16,&item,4);
    std::memcpy(r.data+20,&p,16);
    std::memcpy(r.data+36,&slot,4);
    r.data[40]=fitted;
    if(parent) {
        auto& v=children[parent];
        v.push_back(key);
        U n=U(v.size());
        std::memcpy(db[parent].data+56,&n,4);
    }
}
alignas(16) unsigned char actor[256],bag[512],mapData[128],item[128],definition[32];
Q manager=12345;
U selected=0;
unsigned char lockerNode[128],characterNode[128];
bool wrongOwner=false,playerField=false;
template<class T> void put(unsigned char* b,int off,T x) { std::memcpy(b+off,&x,sizeof x); }
void transaction(Q w,U* receipt,Q obj,bool take) {
    assert(w==Q(bag)+0x190 && obj==Q(item) && selected>=1 && selected<=2);
    assert(on[1-leadIndex][selected]!=take);
    ++transfers;
    *receipt=123;
    if(!refuse && !delay) on[1-leadIndex][selected]=take;
}
void setup() {
    engine.managerAddress=Q(&manager);
    engine.resolve=[](const Ped* who) -> Q {
        assert(*who==heroes[1-leadIndex]);
        return Q(actor);
    };
    engine.byPed=[](U i)->Q { assert(i==111); return Q(bag); };
    engine.byId=[](Q m,int inv)->Q {
        assert(m==manager && inv==invIds[1-leadIndex]);
        return Q(bag);
    };
    engine.find=[](U size,Q table,const Guid* key)->Q {
        assert(size==32 && table==456);
        auto& rec=db.at(int(key->lo>>32));
        assert(rec.parent().lo==Q(6-leadIndex));
        selected=rec.item();
        put(item,32,*key); put(item,56,Q(definition)); put(definition,8,selected);
        put(item,64,U(0x7A78C04D)); put(item,88,playerField?invIds[leadIndex]:(on[1-leadIndex][selected]?invIds[1-leadIndex]:-1073741800));
        put(item,48,Q(lockerNode)); put(lockerNode,48,Q(characterNode));
        put(lockerNode,32,CarryEngine::internal(rec.parent()));
        auto branch=db.at(int(rec.parent().lo)).parent();
        if(wrongOwner) branch.lo=3+leadIndex;
        put(characterNode,32,CarryEngine::internal(branch));
        return Q(item);
    };
    engine.weaponSlot=[](U x)->unsigned char { return x==0x7A78C04D; };
    engine.take=[](Q w,U* r,Q obj,Q mode,U reason) {
        assert(mode==0x100000001ull && reason==0x7F13EB4A);
        transaction(w,r,obj,true);
    };
    engine.stow=[](Q w,U* r,Q obj){transaction(w,r,obj,false);};
    put(actor,156,U(111)); put(bag,0x198,Q(bag)); put(bag,16,Q(mapData));
    put(mapData,96,U(32)); put(mapData,104,Q(456));
    db.clear(); children.clear();
    node(1,0,1); node(2,1,0x350BCC77,0x3DABBFA7);
    for(int i:{0,1}) {
        node(3+i,1,0x4F31C2D3,slots[i]);
        node(5+i,3+i,0x7A2BBA25);
        for(int j:{1,2,3,4}) node(10+i*10+j,5+i,j,0x7A78C04D);
        node(31+i,10+i*10+1,0x45CB688C,0,false);
        node(33+i,10+i*10+2,0x45CB688C,0,true);
        node(35+i,10+i*10+4,0x7149C682,0,true);
        on[i][3]=on[i][4]=true;
    }
}
void init(Q id) { native=id; argc=0; result[0]=result[1]=0; }
void push(Q word) { assert(argc<16); args[argc++]=word; }
Q* call() {
    auto ent=[](Ped p) { result[0]=p.lo; result[1]=p.hi; };
    auto ped=[]() {
        assert(argc>=2);
        for(int i:{0,1}) if((heroes[i]==Ped{args[0],args[1]})) return i;
        assert(false); return -1;
    };
    switch(native) {
        case clearSecondary: assert(!riding && ped()!=leadIndex); ++poses; break;
        case id::loading: result[0]=loading; break;
        case id::player: ent(heroes[leadIndex]); break;
        case id::secondary: ent(stranger?Ped{}:heroes[1-leadIndex]); break;
        case id::character: ent(heroes[args[0]==lucia]); break;
        case id::ped: ent(heroes[ped()]); break;
        case id::vehicle: result[0]=riding; break;
        case id::exists: case id::valid: result[0]=1; break;
        case id::inventory: ++scans; result[0]=U(invIds[ped()]); break;
        case id::find: *reinterpret_cast<Guid*>(args[4])=Guid{2,0}; result[0]=1; break;
        case id::read: case id::child: {
            assert((args[0]==U(invIds[0]) || args[0]==U(invIds[1])) && argc==4);
            int k=int(reinterpret_cast<Guid*>(args[1])->lo);
            if(native==id::child) k=children.at(k).at(args[2]);
            if(k>=11 && k<=24) assert(args[0]==U(invIds[k/10-1]));
            if(broken && k==6) break;
            std::memcpy(reinterpret_cast<void*>(args[native==id::read?2:3]),db.at(k).data,256);
            result[0]=1;
            break;
        }
        case id::group: result[0]=args[0]==5?joaat("group_sniper"):
            args[0]==6?joaat("group_smg"):args[0]==7?joaat("group_shotgun"):
            args[0]==8?joaat("group_mg"):args[0]<3?joaat("group_rifle"):joaat("group_pistol"); break;
        case id::carrying: result[0]=args[2]<256 && on[ped()][args[2]]; break;
        case id::held: assert(argc==5); *reinterpret_cast<Q*>(args[2])=hands[ped()]; result[0]=1; break;
        case id::equip:
            assert(argc==8 && ped()!=leadIndex);
            assert(args[2]==emptyHand || on[ped()][args[2]]);
            hands[ped()]=U(args[2]); draws++; break;
        default: break;
    }
    return result;
}
}
int main() {
    using namespace fake;
    api.exists=[](Q)->BOOL{return TRUE;};
    api.init=init; api.push=push; api.call=call;
    setup();
    Rack r{};
    assert(r.add({1,{1,0},Kind::longGun,true,false}));
    assert(!r.add({1,{2,0},Kind::longGun,false,false}));
    assert(!r.add({2,{1,0},Kind::longGun,false,true}));
    assert(plan(2,r,true).shortage && !plan(2,r,true).n);
    assert(!plan(3,r,true).n);
    assert(!hand(Kind::pistol,Kind::other,emptyHand,r,true));
    assert(!hand(Kind::other,Kind::pistol,4,r,true));
    assert(!hand(Kind::longGun,Kind::pistol,4,r,true));
    assert(joaat("player_jason")==jason && joaat("player_lucia")==lucia);
    Settings cfg{};
    Session s{};
    Q t=0;
    auto tick=[&](int n){ while(n--) { s.tick(t,cfg); t+=100; } };
    on[0][1]=true;
    hands[1]=3;
    tick(3);
    assert(hands[1]==3 && !transfers && !draws);
    tick(20);
    assert(transfers==1 && on[1][2] && !on[1][1] && !s.pending.n);
    assert(poses==0 && hands[1]==3);
    hands[1]=emptyHand;
    hands[0]=1;
    tick(8); assert(hands[1]==2);
    hands[0]=3;
    tick(8); assert(hands[1]==2);
    hands[0]=emptyHand;
    tick(8); assert(hands[1]==emptyHand && on[1][2]);
    on[0][2]=true;
    tick(30); assert(on[1][1] && on[1][2]);
    on[0][2]=false;
    tick(30); assert(!on[1][1] && on[1][2]);
    on[0][1]=false;
    tick(30); assert(!on[1][1] && !on[1][2] && transfers==4);
    leadIndex=1; on[1][1]=on[1][2]=true;
    tick(30); assert(on[0][1] && on[0][2] && transfers==6);
    on[1][1]=on[1][2]=false;
    loading=true; tick(20); loading=false;
    stranger=true; tick(20); stranger=false;
    assert(transfers==6); // loading and unknown partner remain blocked
    broken=true; tick(20); broken=false;
    assert(transfers==6);
    cfg.observe=true; hands[0]=3;
    tick(60); assert(hands[0]==3 && transfers==6);
    cfg.observe=false; s.reset(); refuse=true;
    tick(190); assert(transfers==8 && on[0][1] && on[0][2]);
    s.reset(); refuse=false; delay=true;
    tick(35); assert(transfers==9 && s.pending.n==1);
    tick(180); assert(transfers==10 && !s.pending.n);
    delay=false; s.reset(); cfg.longs=false;
    tick(30); assert(transfers==10);
    cfg.longs=true; s.reset(); tick(40); assert(transfers==12 && !on[0][1] && !on[0][2]);
    cfg.prefer=false; s.reset(); on[1][1]=true;
    tick(30); assert(on[0][1] != on[0][2]);
    riding=true; broken=true; cfg.prefer=false;
    int before=transfers, base=poses;
    leadIndex=0; hands[0]=emptyHand; hands[1]=4;
    tick(12); assert(hands[1]==4);
    hands[0]=3; tick(8); assert(hands[1]==4);
    hands[0]=4; tick(8); assert(hands[1]==4);
    hands[1]=emptyHand; leadIndex=1;
    tick(12); assert(hands[0]==4);
    hands[0]=emptyHand;
    assert(transfers==before && poses==base);
    broken=false; s.reset(); cfg.prefer=true;
    on[0][1]=on[0][2]=false; on[1][1]=true; on[1][2]=false;
    int saved=invIds[0]; invIds[0]=-1;
    tick(20); assert(transfers==before);
    invIds[0]=saved;
    tick(30); assert(on[0][2] && !on[0][1] && transfers==before+1);
    on[1][2]=true;
    tick(30); assert(on[0][1] && on[0][2] && transfers==before+2);
    on[1][1]=on[1][2]=false;
    tick(30); assert(!on[0][1] && !on[0][2] && transfers==before+4);
    assert(hands[0]==emptyHand && hands[1]==emptyHand);
    Rack sample{};
    for(U i=1;i<=3;++i) sample.add({i,{i,0},i==3?Kind::pistol:Kind::longGun,false,false});
    auto addLong=[&](U id){assert(sample.add({id,{id,0},Kind::longGun,false,true}));};
    addLong(5); addLong(6); addLong(7); addLong(8);
    sample.guns[0].quiet=sample.guns[1].quiet=true;
    int hits[9]{};
    for(Q i=1;i<=10000;++i) {
        auto pick=pickupChoice(sample,true,i*100);
        assert(pick && (pick->id<=2 || pick->id==6 || pick->id==7));
        ++hits[pick->id];
    }
    int rifles=hits[1]+hits[2];
    assert(rifles>5700 && rifles<6300 && hits[1]>2500 && hits[2]>2500);
    assert(hits[6]>1750 && hits[7]>1750);
    std::printf("PASS: 10000 draws rifles=%d SMG=%d shotgun=%d\n",rifles,hits[6],hits[7]);
    sample.guns[0].carried=true;
    for(Q i=0;i<100;++i) {
        auto id=pickupChoice(sample,true,i)->id;
        assert(id==6 || id==7);
    }
    sample.n=4;
    assert(pickupChoice(sample,true,1)->id==2);
    sample.guns[1].carried=true;
    assert(pickupChoice(sample,true,2)->id==5);
    sample.guns[3].carried=true;
    assert(!pickupChoice(sample,true,3));
    std::puts("PASS: different second category, sniper last, no carried duplicates");
    int prior=scans;
    tick(100); assert(scans-prior<=2);
    int prev=transfers;
    on[1][1]=on[1][2]=true;
    tick(60); assert(on[0][1] && on[0][2] && transfers==prev+2 && !s.pending.n);
    on[1][1]=on[1][2]=false;
    tick(65); assert(!on[0][1] && !on[0][2] && transfers==prev+4);
    wrongOwner=true; s.reset(); on[1][1]=true;
    hands[1]=1; hands[0]=3;
    int startDraws=draws;
    tick(230); assert(transfers==prev+4 && s.gate.failures==2 && !s.pending.n);
    assert(draws==startDraws && hands[0]==3);
    hands[1]=emptyHand; tick(30);
    assert(draws==startDraws && hands[0]==3);
    wrongOwner=false; playerField=true; s.reset();
    tick(230); assert(transfers==prev+4 && s.gate.failures==2 && !s.pending.n);
    std::puts("PASS: alternate storage, wrong character and player field guards");
    std::puts("PASS: no holster loop against AI pistol, no new weapons, foreign owner rejected");
    std::puts("PASS: idle scan budget, refused carry, per-owner GUID equipment and verification");
    std::puts("PASS: signed inventory handles, owner isolation, seated 0->1->2->0, invalid -1");
    std::puts("PASS: seated role switch, pistol autonomy with broken inventory, no seated pose clears");
    std::puts("PASS: ViceHook simulation, both protagonists, 0/1/2, suppressors, hand sync, guards and bounded retries");
}
