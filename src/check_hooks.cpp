// SPDX-License-Identifier: MIT
// Checks not in the pool yet: the hoverbike races, the Megacorp Games' and Joba's arena challenges,
// the crystals and moon crystals, Slim Cognito's weapon mods and ship upgrades, the weapons'
// upgrades and the nanotech levels. Their hooks run the game's own code and only say in the log what
// they saw ("check seen: ..."): none is a location yet, so nothing is checked or given. A hook point
// this OpenRAC lacks is not taken (the race, arena, crystal and Slim Cognito ones are an OpenRAC after
// SDK 1.43's).
//
// The save's words around the bolts are at the same offsets on the three discs: the crystals, which
// the ship upgrades spend, the word after the bolts; the hero's most health (4, one for each nanotech
// level, one for each Nanotech Boost) the next; each weapon's mod bits (two for each of its three
// mods) a byte by item from the bolts + 0x88 (D_001A7A80, NTSC-U v1.01).
#include <cstdio>
#include <cstring>
#include <exception>
#include "runtime.hpp"

namespace rac2ap {
namespace {
constexpr uint32_t kCrystals=4,kHealth=8,kMods=0x88;
constexpr int kItems=56,kBoosts=10,kBaseHealth=4,kBarlow=4,kJoba=11,kGrelbin=19;
Runtime* checks=nullptr;
void(*race_win)(int32_t)=nullptr;
void(*maktar_win)(uint32_t,int32_t)=nullptr;
void(*joba_win)(uint32_t,int32_t)=nullptr;
void(*crystal)(uint32_t)=nullptr;
void(*mod_buy)(uint32_t)=nullptr;
void(*ship_buy)(uint32_t,uint32_t)=nullptr;
int32_t(*mega)(int32_t)=nullptr;
// A check's own work: an exception it throws is the mod's fault, not the game's.
template<class F>void guard(F&& fn){
    try{fn();}catch(const std::exception& e){checks->fault(e.what());}catch(...){checks->fault("Unknown exception in a check hook");}
}
void hook_race(int32_t course){race_win(course);guard([&]{checks->check_race(course);});}
void hook_maktar(uint32_t moby,int32_t challenge){
    maktar_win(moby,challenge);guard([&]{checks->check_arena("Megacorp Games (Maktar)",challenge);});}
void hook_joba(uint32_t moby,int32_t challenge){joba_win(moby,challenge);guard([&]{checks->check_arena("Joba arena",challenge);});}
void hook_crystal(uint32_t moby){
    uint32_t before=0;guard([&]{before=checks->check_crystals();});
    crystal(moby);guard([&]{checks->check_crystal(before);});}
void hook_mod_buy(uint32_t answer){
    uint8_t before[kItems]{};guard([&]{checks->check_mods(before);});
    mod_buy(answer);guard([&]{checks->check_mod_bought(before);});}
void hook_ship_buy(uint32_t answer,uint32_t unused){
    uint32_t before=0;guard([&]{before=checks->check_crystals();});
    ship_buy(answer,unused);guard([&]{checks->check_ship_bought(before);});}
int32_t hook_mega(int32_t item){
    int before=0;guard([&]{before=checks->check_record(item);});
    const int32_t moved=mega(item);
    if(moved)guard([&]{checks->check_upgrade(item,before);});
    return moved;}
}

void Runtime::check_seen(const std::string& what){
    const std::string line="ArchipelagoRAC2: check seen (not in the pool yet): "+what;
    api_->log(mod_,OPENRAC_LOG_INFO,line.c_str());
}
void Runtime::checks_install(){
    checks=this;nanotech_levels_=-1;nanotech_loads_=~0u;
    auto take=[&](const char* name,const char* sig,void* replacement,void** original){
        *original=nullptr;
        if(api_->api_minor>=21&&api_->hook_entry&&!api_->hook_entry(name,sig))return;
        if(api_->hook(mod_,name,sig,replacement,original)!=OPENRAC_HOOK_OK)*original=nullptr;
    };
    take("Race_Win","void(i32)",(void*)hook_race,(void**)&race_win);
    take("Arena_MaktarWin","void(u32,i32)",(void*)hook_maktar,(void**)&maktar_win);
    take("Arena_JobaWin","void(u32,i32)",(void*)hook_joba,(void**)&joba_win);
    take("Moby_CrystalPickup_Update","void(u32)",(void*)hook_crystal,(void**)&crystal);
    take("ModVendor_Buy","void(u32)",(void*)hook_mod_buy,(void**)&mod_buy);
    take("ShipVendor_Buy","void(u32,u32)",(void*)hook_ship_buy,(void**)&ship_buy);
    take("Item_Upgrade","i32(i32)",(void*)hook_mega,(void**)&mega);
}
void Runtime::check_race(int32_t course){
    const int level=read32(address("current_planet"));
    const uint32_t first=level==kBarlow?0x4Du:level==kJoba?0x57u:0u;
    char what[120];
    std::snprintf(what,sizeof what,"%s hoverbike race %d won (%u wins)",level==kBarlow?"Barlow":level==kJoba?"Joba":"a",
                  static_cast<int>(course)+1,first?static_cast<unsigned>(read8(0x1395B8u+first+static_cast<uint32_t>(course))):0u);
    check_seen(what);
}
void Runtime::check_arena(const char* where,int32_t challenge){
    check_seen(std::string(where)+" challenge "+std::to_string(challenge+1)+" won");
}
uint32_t Runtime::check_crystals()const{return static_cast<uint32_t>(read32(address("current_bolts")+kCrystals));}
void Runtime::check_crystal(uint32_t before){
    const uint32_t after=check_crystals();
    if(after<=before)return;
    const bool moon=read32(address("current_planet"))==kGrelbin;
    check_seen(std::string(moon?"a moon crystal":"a crystal")+" picked up ("+std::to_string(after)+" now)");
}
void Runtime::check_mods(uint8_t* out)const{for(int i=0;i<kItems;++i)out[i]=read8(address("current_bolts")+kMods+i);}
void Runtime::check_mod_bought(const uint8_t* before){
    for(int item=0;item<kItems;++item){
        const uint8_t after=read8(address("current_bolts")+kMods+item);
        for(int mod=0;mod<3;++mod){
            const uint8_t bit=static_cast<uint8_t>(1u<<(mod*2));
            if((after&bit)&&!(before[item]&bit))
                check_seen("Slim Cognito's weapon mod "+std::to_string(mod+1)+" for weapon "+std::to_string(item)+" bought");
        }
    }
}
void Runtime::check_ship_bought(uint32_t before){
    const uint32_t after=check_crystals();
    if(after<before)check_seen("Slim Cognito's ship upgrade bought ("+std::to_string(before-after)+" crystals)");
}
int Runtime::check_record(int32_t item)const{
    return item>0&&item<kItems?read8(address("weapon_subid_table")+item):0;
}
void Runtime::check_upgrade(int32_t item,int before){
    if(item<=0||item>=kItems)return;
    const int record=check_record(item);
    if(record!=before)
        check_seen("weapon "+std::to_string(item)+" upgraded (its record "+std::to_string(before)+" to "+std::to_string(record)+")");
}
// Around the game's collection update: the most health, less the base and the Nanotech Boosts the
// update counted, is the nanotech levels had by experience.
void Runtime::check_nanotech(){
    int boosts=0;
    for(int i=0;i<kBoosts;++i)boosts+=read8(address("nanotech_boost_table")+i)!=0;
    const int levels=read32(address("current_bolts")+kHealth)-kBaseHealth-boosts;
    if(nanotech_levels_>=0&&levels>nanotech_levels_)check_seen("nanotech level "+std::to_string(levels)+" reached");
    nanotech_levels_=levels;
}
void Runtime::checks_tick(const openrac_play_status& st){
    if(st.loads!=nanotech_loads_){nanotech_loads_=st.loads;nanotech_levels_=-1;} // a game loaded: its levels are not new
}
}
