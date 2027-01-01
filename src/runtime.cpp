// SPDX-License-Identifier: MIT
// Native API adapter. Source facts and reward semantics come from APRac2 (MIT).
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <stdexcept>
#include "runtime.hpp"
#include "session.hpp"
#include "reward_models.h"
#include "native_data.hpp"
#include "disc.hpp"

namespace rac2ap {
namespace {
Runtime* current=nullptr;
// The reward models' callbacks (reward_models.h). A fault there leaves the game's own model.
int reward_model_resolve(void* context,int kind,int level,int key){
    try{return static_cast<Runtime*>(context)->reward_model(kind,level,key);}catch(...){return -1;}
}
// The header's USA v1.01 addresses on this disc, as the item randomizer's discs2.h has them: the
// vendor menu's state, the menu on screen, the weapon records, the weapons' subids and the moby table.
const openrac_api* reward_api=nullptr;
uint32_t reward_model_address(void* context,uint32_t primary){
    (void)context;
    const openrac_api* api=reward_api;
    const std::string v=api->version?api->version:"ntsc";
    const bool pal=v=="pal",ntsc2=v=="ntsc2";
    uint32_t value=primary;
    switch(primary){
        case 0x21F240u:value=ntsc2?0x21F1C0u:primary;break;
        case 0x1A8BB0u:value=pal?0x1A8C60u:primary;break;
        case 0x239BA0u:value=ntsc2?0x239B20u:primary;break;
        case 0x139568u:value=pal?0x1395E8u:primary;break;
        case 0x1B1B5Cu:value=ntsc2?0x1B1ADCu:primary;break;
        default:break;
    }
    return api->relocate_data(value);
}
template<class F>void protect(F&& fn){try{fn();}catch(const std::exception& e){current->fault(e.what());}catch(...){current->fault("Unknown exception in native hook");}}
void hook_give(int32_t id){protect([&]{current->item_give(id);});}
int32_t hook_equip(int32_t id){int32_t result=0;protect([&]{result=current->item_equip(id);});return result;}
void hook_unlock(int32_t level){protect([&]{current->planet_unlock(level);});}
void hook_progress(){protect([]{current->collection_progress();});}
int32_t hook_platinum(){int32_t result=0;protect([&]{result=current->platinum_count();});return result;}
void hook_serialize(uint32_t out){protect([&]{current->serialize(out);});}
void hook_new_game(){protect([]{current->new_game();});}
void hook_trigger(uint32_t moby){protect([&]{current->reward_trigger(moby);});}
void hook_colors(int32_t id,uint32_t first,uint32_t second,uint32_t tint){protect([&]{current->item_colors(id,first,second,tint);});}
void hook_hero(){protect([]{current->hero_update();});}
int32_t hook_text(int32_t id){int32_t result=0;bool done=false;
    protect([&]{result=current->text(id);done=true;});return done?result:current->text_(id);}
void hook_kill(uint32_t moby,int32_t type){protect([&]{current->count_kill(moby,type);});}
void hook_vendor(int32_t hide){protect([&]{current->vendor(hide);});}
int32_t hook_price(){int32_t result=0;protect([&]{result=current->vendor_price();});return result;}
static void(*original_levelup)(int32_t)=nullptr;
void hook_levelup(int32_t item){int before=0;bool due=true;protect([&]{before=current->check_record(item);due=current->upgrade_due(item);});if(!due)return;original_levelup(item);protect([&]{current->check_upgrade(item,before);});}
void pad(void*,int port,uint8_t* report,int size){if(port==0)protect([&]{current->shack_pad(report,size);current->arena_pad(report,size);});}
int32_t hook_arena_prize(int32_t challenge){int32_t result=0;bool done=false;
    protect([&]{result=current->arena_prize(challenge);done=true;});return done?result:current->arena_prize_(challenge);}
void hook_boldan_clock(uint32_t moby){current->boldan_clock_(moby);protect([]{current->boldan_show();});}
void frame(void*){try{current->tick();}catch(const std::exception& e){ /* tick reports its own errors */ (void)e;}}
#ifdef OPENRAC_UI_LIST
void log_page(void*,int page,const openrac_ui_event* event){protect([&]{if(event->kind==OPENRAC_UI_SHOW)current->item_log(page);});}
#endif
void save_changed(void*){current->changed_save();}
void gameplay_query(void*,openrac_play_query* query){if(query)protect([&]{current->play_query(*query);});}
struct Giver {const char* name; std::vector<int> items; bool parts; void(*original)(uint32_t)=nullptr; int mode=0; const char* signature="void(u32)";};
Giver givers[]={
    {"Moby_DynamoPickup_Update",{36},false,nullptr,11}, {"Moby_TractorBeamSeller_Update",{46},false},
    {"Moby_BoxBreakerPickup_Update",{50},false}, {"Moby_ThermanatorSeller_Update",{39},false,nullptr,10},
    {"Moby_ThermanatorArea_Update",{},false}, // the player's own Thermanator, as the elevator has it
    {"Moby_SwingshotArea_Update",{13,20},false}, // Clank's apartment: the Swingshot, the Grindboots
    {"Moby_GliderPickup_Update",{21},false}, {"Moby_LevitatorSeller_Update",{8},false},
    {"Moby_ChargeBootsRider_Update",{54},false}, {"Moby_RaceController_Update",{54},false},
    {"Moby_MapperReturn_Update",{5},false}, {"Moby_HypnomaticMaker_Update",{55},true},
    {"Moby_EndakoRescue_Update",{2,3},false},
    {"Moby_TaboraWrench_Update",{},false,nullptr,2},
    {"Moby_PrisonWrench_Init",{},false,nullptr,3},
    {"Moby_TodanoTrader_Update",{7},false,nullptr,4},
    {"Moby_PrisonPlumber_Update",{49},false,nullptr,5,"void(i32)"},
    {"Moby_PrisonController_Update",{},false,nullptr,6},
    {"Moby_SiberiusThief_Update",{},false,nullptr,7},
    {"Moby_BoldanCutscene_Update",{},false,nullptr,8},
    {"Moby_HypnomaticPart_Update",{},false,nullptr,9},
};
template<int N>void giver_hook(uint32_t moby){protect([&]{auto& g=givers[N];current->giver(g.original,moby,g.items,g.parts,g.mode);});}
void(*giver_callbacks[])(uint32_t)={giver_hook<0>,giver_hook<1>,giver_hook<2>,giver_hook<3>,giver_hook<4>,giver_hook<5>,
    giver_hook<6>,giver_hook<7>,giver_hook<8>,giver_hook<9>,giver_hook<10>,giver_hook<11>,
    giver_hook<12>,giver_hook<13>,giver_hook<14>,giver_hook<15>,giver_hook<16>,giver_hook<17>,giver_hook<18>,giver_hook<19>,giver_hook<20>};
}
Runtime::Runtime(const openrac_api* api,openrac_mod* mod,Bridge& bridge):api_(api),mod_(mod),bridge_(bridge),data_(json::parse(kNativeData)){
    for(auto& item:data_["items"]) items_[item["id"].get<int>()]=item;
    for(auto& row:data_["check_maps"]["INVENTORY_OFFSET_TO_LOCATION_ID"])
        item_locations_[row["game_value"].get<int>()]=row["location_id"].get<int>();
    for(auto& row:data_["direct_checks"]) if(row["vendor"].get<bool>())
        item_locations_[row["address"].get<int>()-0x1A7B30]=row["location"].get<int>();
    for(auto& row:data_["check_maps"]["PLANET_UNLOCK_TO_LOCATION_ID"])
        planet_locations_[row["game_value"].get<int>()]=row["location_id"].get<int>();
}
Runtime::~Runtime()=default;
#ifdef OPENRAC_UI_LIST
// How much of a location's name is the place: up to its " - <the game's item>", when no other
// location's name is the same up to there (else all of it).
static std::string log_place(const json& locations,const std::string& name){
    const auto dash=name.find(" - ");
    if(dash==std::string::npos)return name;
    for(const auto& row:locations){
        const std::string other=row.value("name",std::string());
        if(other!=name&&other.compare(0,dash,name,0,dash)==0&&(other.size()==dash||other.compare(dash,3," - ")==0))return name;
    }
    return name.substr(0,dash);
}
// A ship challenge by its number on its planet ("Feltzin: Challenge 2", its flag's "_challenge_wins
// + 1": the planet's story fight is its first), as its race's Platinum Bolt ("Feltzin: Challenge 4 -
// Platinum Bolt"); "" for another.
static std::string log_challenge(const json& locations,const std::string& name){
    const auto colon=name.find(':');
    if(colon==std::string::npos)return "";
    for(const auto& row:locations){
        const std::string other=row.value("name",std::string());
        const auto flag=row.contains("flag")&&row["flag"].is_string()?row["flag"].get<std::string>():std::string();
        const auto wins=flag.find("_challenge_wins + ");
        if(wins==std::string::npos||name.compare(0,other.size(),other)!=0)continue;
        const std::string rest=name.substr(other.size());
        if(!rest.empty()&&rest!=" - Platinum Bolt")continue;
        return name.substr(0,colon)+": Challenge "+std::to_string(flag[wins+18]-'0'+1)+rest;
    }
    return "";
}
// An extra arena challenge (211 to 239) by its own name: "Maktar: Use Only 200 Lancer Shots", of
// "Maktar: Arena Challenge - Limited Weapon Challenge - Use Only 200 Lancer Shots".
static std::string log_arena(int id,const std::string& name){
    const auto colon=name.find(':'),dash=name.rfind(" - ");
    if(id<211||id>239||colon==std::string::npos||dash==std::string::npos)return "";
    return name.substr(0,colon)+": "+name.substr(dash+3);
}
// The Item Log: each location of this slot checked, the last checked first (the journal's order;
// those checked before it was kept after, in the locations' order), the place on the left and what
// it gave (its scouted item) on the right; put when the page comes up.
void Runtime::item_log(int page){
    std::vector<std::string> places,values;
    std::map<int,std::string> names;
    for(const auto& row:data_["locations"])names[row.value("id",-1)]=row.value("name",std::string());
    std::set<int> shown;
    auto add=[&](int id){
        if(!active_locations_.count(id)||!journal.checks.count(id)||!names.count(id)||!shown.insert(id).second)return;
        if(places.size()>=OPENRAC_UI_LIST_ITEMS_MAX)return;
        const std::string arena=log_arena(id,names[id]);
        const std::string challenge=arena.empty()?log_challenge(data_["locations"],names[id]):arena;
        places.push_back(challenge.empty()?log_place(data_["locations"],names[id]):challenge);
        const std::string got=location_reward(id,false);
        values.push_back(got.empty()?"an item":got);
    };
    for(auto it=journal.order.rbegin();it!=journal.order.rend();++it)add(*it);
    for(const auto& row:data_["locations"])add(row.value("id",-1));
    std::vector<const char*> choice(values.size());
    std::vector<openrac_ui_item> items;
    for(std::size_t i=0;i<places.size();++i){
        choice[i]=values[i].c_str();
        items.push_back({OPENRAC_UI_CHOICE,0,places[i].c_str(),&choice[i],1,0});
    }
    if(items.empty())items.push_back({OPENRAC_UI_TEXT,0,"Nothing collected yet",nullptr,0,0});
    const openrac_ui_content content={sizeof content,"Collected Items",items.data(),static_cast<uint32_t>(items.size()),nullptr,0};
    api_->ui_set(mod_,page,&content);
}
#endif
void Runtime::fault(const std::string& reason){enabled_=false;error_=true;fault_=reason;status("ArchipelagoRAC2 stopped: "+reason);api_->play_travel(mod_,-1);}
uint32_t Runtime::address(const char* key)const{return data_["addresses"].at(key).get<uint32_t>();}
uint32_t Runtime::memory_address(uint32_t primary)const{return api_->relocate_data(disc_address(api_->version?api_->version:"ntsc",primary));}
uint8_t Runtime::read8(uint32_t addr)const{return api_->memory[memory_address(addr)];}
void Runtime::write8(uint32_t addr,uint8_t value){api_->memory[memory_address(addr)]=value;}
int32_t Runtime::read32(uint32_t addr)const{int32_t v;std::memcpy(&v,api_->memory+memory_address(addr),4);return v;}
void Runtime::write32(uint32_t addr,int32_t value){std::memcpy(api_->memory+memory_address(addr),&value,4);}
void Runtime::status(const std::string& text){if(text!=last_status_){api_->log(mod_,OPENRAC_LOG_INFO,text.c_str());last_status_=text;}}
void Runtime::checkpoint(){auto bytes=journal.serialize();if(api_->save_data_set(mod_,bytes.data(),static_cast<uint32_t>(bytes.size()))!=0)
    throw std::runtime_error("ArchipelagoRAC2 save checkpoint was refused");}
void Runtime::install(){
    current=this;
    auto take=[&](const char* name,const char* sig,void* replacement,void** original){
        if(api_->hook(mod_,name,sig,replacement,original)!=OPENRAC_HOOK_OK)
            throw std::runtime_error(std::string("ArchipelagoRAC2 native gameplay requires the gameplay hook: ")+name);
    };
    take("Item_Give","void(i32)",(void*)hook_give,(void**)&give_);
    take("Item_Equip","i32(i32)",(void*)hook_equip,(void**)&equip_);
    take("Planet_Unlock","void(i32)",(void*)hook_unlock,(void**)&unlock_);
    take("PlatinumBolts_CountTotal","i32()",(void*)hook_platinum,(void**)&platinum_);
    take("Hero_UpdateCollectionProgress","void()",(void*)hook_progress,(void**)&progress_);
    take("Save_Serialize","void(u32)",(void*)hook_serialize,(void**)&serialize_);
    take("Save_NewGame","void()",(void*)hook_new_game,(void**)&new_game_);
    // The reward trigger's hook point (an OpenRAC after SDK 1.42.1): without it, coords_hold. OpenRAC
    // fails a mod that asks for a hook point it lacks, so hook_entry (mod API 1.21) is asked first:
    // null there is a hook point this OpenRAC lacks, and it is not asked for.
    trigger_=nullptr;
    const bool trigger_known=api_->api_minor<21||!api_->hook_entry
        ||api_->hook_entry("Moby_ItemRewardTrigger_Update","void(u32)")!=nullptr;
    if(trigger_known&&api_->hook(mod_,"Moby_ItemRewardTrigger_Update","void(u32)",(void*)hook_trigger,(void**)&trigger_)!=OPENRAC_HOOK_OK)
        trigger_=nullptr;
    // Extended Weapon Progression's experience bars (Item_Colors) and upgrade messages, as APRac2 has
    // them: optional, asked of hook_entry first (OpenRAC fails a mod that asks for one it lacks).
    colors_=nullptr;
    if((api_->api_minor<21||!api_->hook_entry||api_->hook_entry("Item_Colors","void(i32,u32,u32,u32)"))
       &&api_->hook(mod_,"Item_Colors","void(i32,u32,u32,u32)",(void*)hook_colors,(void**)&colors_)!=OPENRAC_HOOK_OK)
        colors_=nullptr;
    {   // help_show_message_for_id and value_set_entry_by_index, by each disc's name for them.
        const std::string v=api_->version?api_->version:"ntsc";
        const char* message=v=="pal"?"FUN_00288E20":v=="ntsc2"?"FUN_00288F30":"func_00288508";
        const char* set=v=="pal"?"FUN_002B1588":v=="ntsc2"?"FUN_002B1880":"func_002B0A18";
        upgrade_message_=api_->function?reinterpret_cast<void(*)(int32_t)>(api_->function(message)):nullptr;
        set_message_=api_->function?reinterpret_cast<void(*)(int32_t,int32_t)>(api_->function(set)):nullptr;
    }
    // The Thruster-Pack hovers without the Heli-Pack (Hero_Update): optional, asked of hook_entry first.
    hero_=nullptr;
    if((api_->api_minor<21||!api_->hook_entry||api_->hook_entry("Hero_Update","void()"))
       &&api_->hook(mod_,"Hero_Update","void()",(void*)hook_hero,(void**)&hero_)!=OPENRAC_HOOK_OK)
        hero_=nullptr;
    // Boldan's clock (Moby_BoldanClock_Update), for Boldan Nanotech at any hour: optional, asked of
    // hook_entry first; without it the boost is shown again each tick.
    boldan_clock_=nullptr;
    if(boldan_any_hour&&(api_->api_minor<21||!api_->hook_entry||api_->hook_entry("Moby_BoldanClock_Update","void(u32)"))
       &&api_->hook(mod_,"Moby_BoldanClock_Update","void(u32)",(void*)hook_boldan_clock,(void**)&boldan_clock_)!=OPENRAC_HOOK_OK)
        boldan_clock_=nullptr;
    // The texts of what a location gives, and the Mystics' offer (Text_ById): optional, asked of hook_entry first.
    text_=nullptr;text_game_=nullptr;
    if((api_->api_minor<21||!api_->hook_entry||api_->hook_entry("Text_ById","i32(i32)"))
       &&api_->hook(mod_,"Text_ById","i32(i32)",(void*)hook_text,(void**)&text_)==OPENRAC_HOOK_OK&&api_->function){
        const std::string v=api_->version?api_->version:"ntsc";
        text_game_=reinterpret_cast<int32_t(*)(int32_t)>(api_->function(
            v=="pal"?"func_002898E8":v=="ntsc2"?"func_002899F8":"func_00288FB8"));
    }else text_=nullptr;
    // The arenas' prize (Arena_Prize), for the item in the menu and challenge_mode_bolt_rewards: optional.
    arena_prize_=nullptr;
    if((api_->api_minor<21||!api_->hook_entry||api_->hook_entry("Arena_Prize","i32(i32)"))
       &&api_->hook(mod_,"Arena_Prize","i32(i32)",(void*)hook_arena_prize,(void**)&arena_prize_)!=OPENRAC_HOOK_OK)
        arena_prize_=nullptr;
    // The reward models (reward_models.h): optional; without model rendering or the vendor hooks the
    // game's own models stay.
    reward_api=api_;
    if(reward_models&&aprac2_rm_install(api_,mod_,this,reward_model_resolve,reward_model_address)!=0){
        reward_models=false;
        status("ArchipelagoRAC2: Reward models are off: this OpenRAC lacks model rendering or the vendor hooks");
    }
    take("Moby_CountKill","void(u32,i32)",(void*)hook_kill,(void**)&kill_);
    take("Weapon_LevelUp","void(i32)",(void*)hook_levelup,(void**)&original_levelup);
    take("Vendor_BuildList","void(i32)",(void*)hook_vendor,(void**)&vendor_);
    take("Vendor_Price","i32()",(void*)hook_price,(void**)&price_);
    levelup_=original_levelup;
    checks_install();
    for(std::size_t i=0;i<std::size(givers);++i)
        take(givers[i].name,givers[i].signature,(void*)giver_callbacks[i],(void**)&givers[i].original);
    if(api_->on_save_data(mod_,save_changed,nullptr)!=0||api_->on_frame(mod_,frame,nullptr)!=0)
        throw std::runtime_error("ArchipelagoRAC2 save/frame callbacks could not be installed");
    if(!shack_.parse(ship_shack_buttons))status("ArchipelagoRAC2: the Ship Shack buttons are off: \""+ship_shack_buttons+"\" names no buttons");
    if(api_->on_pad)api_->on_pad(mod_,pad,nullptr);
#ifdef OPENRAC_UI_LIST
    // The Item Log on the pause menu's Specials page (OpenRAC 1.43), where the port has it.
    if(api_->api_minor>=43&&api_->size>=offsetof(openrac_api,ui_specials_item)+sizeof(void*)&&api_->ui_specials_item){
        const int page=api_->ui_page(mod_,OPENRAC_UI_LIST,log_page,nullptr);
        if(page<0||api_->ui_specials_item(mod_,"Item Log",page)!=OPENRAC_HOOK_OK)
            status("ArchipelagoRAC2: the Item Log is off: the Specials page has no room");
    }
#endif
    if(api_->size < offsetof(openrac_api,on_play_query)+sizeof(api_->on_play_query) ||
       api_->api_minor<40 || !api_->on_play_query ||
       api_->on_play_query(mod_,OPENRAC_PLAY_QUERY_ALL,gameplay_query,nullptr)!=OPENRAC_HOOK_OK)
        throw std::runtime_error("ArchipelagoRAC2 requires OpenRAC gameplay queries (API 1.40)");
    changed_save();
}
void Runtime::changed_save(){
    got_items_.clear();got_shown_.clear();announced_.clear();protopet_looked_=false;
    enabled_=false; error_=false; loads_=~0u; views_.clear();
    auto size=api_->save_data_get(mod_,nullptr,0);
    if(size>OPENRAC_SAVE_DATA_MAX){fault("Save metadata too large");return;}
    std::string bytes(size,'\0');
    if(size)api_->save_data_get(mod_,bytes.data(),size);
    try{journal.restore(bytes);}catch(const std::exception& e){fault(e.what());return;}
    // Clock zero comes only from the disc's unsaved New Game defaults (the source randomizer's gate).
    fresh_=!journal.initialized;
    for(int i=0;i<8;++i)if(read8(0x1A7360+i))fresh_=false;
}
// Save_NewGame: Load Game runs it too, before it unpacks the save, so it alone is no new game. An
// unbound game on Aranos (the tutorial, where no save is) is a new one, or New Game's own save (the
// game writes it as the tutorial starts): step() binds it as fresh, the clock buffer stamped or not.
void Runtime::new_game(){new_game_();enabled_=false;error_=false;journal=Journal{};fresh_=false;loads_=~0u;}
void Runtime::play_query(openrac_play_query& query){
    if(query.size<sizeof(openrac_play_query))return;
    if(query.kind==OPENRAC_PLAY_QUERY_REVISIT_BOLTS||query.kind==OPENRAC_PLAY_QUERY_REVISIT_XP){
        // Asked as the level loads: of a save just loaded, before its first tick in play binds it, so
        // the room's own option and slot are looked at then (step keeps them).
        const bool on=enabled_?options_.value("no_revisit_reward_change",0)!=0
            :!error_&&waiting_revisit_&&journal.initialized&&journal.identity==waiting_identity_;
        // The first visit's. An enemy only there on revisits has none (42: Barlow's, Notak's and
        // Todano's), and keeps its own.
        if(on&&query.alternate>0)query.value=query.alternate;
        return;
    }
    if(!enabled_)return;
    switch(query.kind){
    case OPENRAC_PLAY_QUERY_CHALLENGE_AVAILABLE:
        // Free Challenge Selection: every challenge; Extra Arena Challenge Locations: the arenas' (index 0).
        if(options_.value("free_challenge_selection",0)||(query.index==0&&options_.value("extra_arena_challenge_locations",0)))query.value=1;
        break;
    case OPENRAC_PLAY_QUERY_ITEM_RESPAWN:
        query.value=0; // Received equipment cannot trigger a vanilla return/spawn branch.
        break;
    case OPENRAC_PLAY_QUERY_MENU_TEXT:
    case OPENRAC_PLAY_QUERY_MENU_DATA:
        if(query.index>=0&&query.index<2)query.value=query.alternate;
        break;
    case OPENRAC_PLAY_QUERY_MENU_ACTION:
        if(query.index==0){
            if(api_->play_travel(mod_,24)==0)query.value=0;
        }
        break;
    case OPENRAC_PLAY_QUERY_HERO_OVERRIDE:
        if(query.index==50)query.value=read8(address("secondary_inventory")+50)?1:0;
        break;
    default:break;
    }
}

int Runtime::count(int item)const{return static_cast<int>(std::count(journal.applied.begin(),journal.applied.end(),item)
    +std::count(journal.extra.begin(),journal.extra.end(),item));}
void Runtime::view(uint32_t addr,uint8_t shown,int location){views_.push_back({addr,read8(addr),shown,location});write8(addr,shown);}
void Runtime::restore_views(std::size_t base){for(auto i=views_.size();i>base;--i)write8(views_[i-1].address,views_[i-1].real);views_.resize(base);}
// Oozla's Dynamo pickup locks Ratchet (his state 0x6F) as it gives the item, then starts the scene that
// shows how the Dynamo is used, whose end is all that lets him move again. It starts it only while the
// hint controller's (class 3107, the moby its pvars' +0xC names) +0x3C is 0: the controller sets it at
// a level's start when the Dynamo is owned or its hint was seen, since the game has no pickup then.
// Here the pickup is there all the same, and left him unable to move. So it is 0 while the item is
// being given (the pickup's state 2), and the scene plays.
void Runtime::dynamo_scene_ready(uint32_t pickup){
    if(!moby_base_||moby_base_loads_!=loads_||api_->memory[pickup+0x20]!=2)return;
    auto u32=[&](uint32_t a){uint32_t v;std::memcpy(&v,api_->memory+a,4);return v;};
    const uint32_t vars=u32(pickup+0x68);
    const int32_t index=vars?static_cast<int32_t>(u32(vars+0xC)):-1;
    if(index<0||index>=0x1000)return;
    const uint32_t controller=moby_base_+static_cast<uint32_t>(index)*0x100;
    int16_t oclass;std::memcpy(&oclass,api_->memory+controller+0xAA,2);
    const uint32_t shown=u32(controller+0x68);
    if(oclass==3107&&shown)std::memset(api_->memory+shown+0x3C,0,4);
}
void Runtime::giver(void(*original)(uint32_t),uint32_t moby,const std::vector<int>& items,bool parts,int mode){
    if(api_->moby_slot_of){const int slot=api_->moby_slot_of(moby);if(slot>=0){moby_base_=moby-static_cast<uint32_t>(slot)*0x100;moby_base_loads_=loads_;}}
    if(!enabled_){original(moby);return;}
    if(mode==11)dynamo_scene_ready(moby);
    auto base=views_.size();
    for(int item:items){auto found=item_locations_.find(item);if(found!=item_locations_.end())view(address("inventory")+item,journal.checks.count(found->second)?1:0,found->second);}
    if(parts){int n=std::min(3,count(303));for(const char* key:{"hypnomatic_part1","hypnomatic_part2","hypnomatic_part3"})view(address(key),n-->0?1:0);}
    int wrench_location=mode==2?86:143;
    uint32_t wrench=address("weapon_subid_table")+10;
    if(mode==2||mode==3)view(wrench,journal.checks.count(wrench_location)?(mode==2?0x4A:0x4B):(mode==2?0x0A:0x4A),wrench_location);
    if(mode==5)view(address("inventory")+7,1); // Plumber is a check even without Armor Magnetizer.
    if(mode==6){view(address("inventory")+2,read8(address("inventory")+2));view(address("inventory")+3,read8(address("inventory")+3));}
    if(mode==9)view(address("inventory")+55,0); // A received Hypnomatic cannot hide its part pickup.
    int old_exit=read32(0x1A8B84);
    const auto* giving=text_giving_;text_giving_=&items; // the texts of its sale name these items' rewards
    Elevator before{};const bool elevator=mode==10&&elevator_of(moby,before);
    const std::vector<uint8_t> triggers=elevator?triggers_take(before.base,before.count):std::vector<uint8_t>{};
    const bool starting=mode==10&&api_->memory[moby+0x20]==0; // the inventor's first update of the level
    try{
        original(moby);
        for(auto i=base;i<views_.size();++i){const auto& v=views_[i];
            if(v.location>=0&&read8(v.address)>v.shown)check(v.location);
        }
        if((mode==2||mode==3)&&read8(wrench)!=(mode==2?0x0A:0x4A)&&!journal.checks.count(wrench_location))check(wrench_location);
        if(mode==4)write8(address("inventory")+49,count(14)?1:0); // Trading cannot consume AP progression.
        if(!old_exit&&read32(0x1A8B84)){
            if(mode==7&&read32(0x1B1680)==8)write32(0x1B1680,24);
            if(mode==8&&read32(0x1B1680)==14)write32(0x1A8B84,0);
        }
    }catch(...){text_giving_=giving;restore_views(base);throw;}
    text_giving_=giving;
    restore_views(base);
    // Barlow's elevator, as the player's own Thermanator has it: up while it is owned (the game's
    // own: until its challenge is done), down while it is not, though the inventor's location was
    // checked. The inventor raises it at a level's start when the Thermanator shows owned (here:
    // its location checked), and after a purchase whatever it gave. Any of the elevator's fields
    // changed is a raise (its resting state may be 2 already, its +0x9C what holds it); the purchase
    // also sets its group's mobys' trigger bytes (+0xBC, moby_set_byte_on_group), put back with it.
    // The elevator found before the update: the update deletes the inventor (moby_mark_spawned,
    // state 0xFD) after a purchase and at that level start, and OpenRAC knows no slot of it then.
    if(elevator){
        Elevator after=before;elevator_read(after);
        const bool thermanator=read8(address("inventory")+39)!=0;
        const auto found=item_locations_.find(39);
        const bool checked=found!=item_locations_.end()&&journal.checks.count(found->second);
        Elevator up=after;up.state=2;up.x9c=0;up.a=0;up.b=0;up.nibble&=(up.uid&1)?0x8F:0xF8;
        if(!thermanator&&!after.same(before)){
            elevator_put(before);
            for(std::size_t k=0;k<triggers.size();++k)api_->memory[before.base+k*0x100+0xBC]=triggers[k];
        }
        else if(thermanator&&starting&&api_->memory[moby+0x20]!=0&&!checked&&!after.same(up))elevator_put(up);
    }
}
// The elevator's moby (the inventor's vars +0x124, a slot of the level's mobys) and what the
// inventor's raise changes: its state, its vars +0x9C, its collected flags (+0x464 by spawn id, in
// g_bolt_collection_table and its checkpoint, which a level moves) and its nibble.
// The level's moby array (the game's pool), from the disc's moby table.
bool Runtime::moby_pool(uint32_t& first,uint32_t& count)const{
    constexpr uint32_t kRam=0x2000000,kSize=0x100;
    if(!api_->relocate_data)return false;
    const std::string v=api_->version?api_->version:"ntsc";
    const uint32_t table=api_->relocate_data(v=="ntsc2"?0x1B1ADCu:0x1B1B5Cu);
    if(table==0||table>kRam-12)return false;
    uint32_t a,end;std::memcpy(&a,api_->memory+table,4);std::memcpy(&end,api_->memory+table+8,4);
    if(a==0||a>kRam-kSize||end<=a||end>kRam||(end-a)%kSize)return false;
    first=a;count=(end-a)/kSize;
    return true;
}
// Taken while the inventor is live (before its update): the array from the moby table, or else from
// the inventor's slot, its count then the slots the host knows from 0 and at least every slot the
// inventor names (itself, the elevator, its vars +0x128's moby).
bool Runtime::elevator_of(uint32_t inventor,Elevator& e)const{
    uint32_t vars;std::memcpy(&vars,api_->memory+inventor+0x68,4);
    int32_t index=-1;if(vars)std::memcpy(&index,api_->memory+vars+0x124,4);
    if(index<0||index>0x1000)return false;
    uint32_t first=0,count=0;
    if(moby_pool(first,count)&&inventor>=first&&inventor<first+count*0x100&&(inventor-first)%0x100==0){
        if(static_cast<uint32_t>(index)>=count)return false;
        e.base=first;e.count=count;
    }else{
        const int self=api_->moby_slot_of?api_->moby_slot_of(inventor):-1;
        if(self<0)return false;
        e.base=inventor-static_cast<uint32_t>(self)*0x100;
        int32_t other=-1;std::memcpy(&other,api_->memory+vars+0x128,4);
        uint32_t n=0;while(n<0x1000&&api_->moby_slot_of(e.base+n*0x100)==static_cast<int>(n))++n;
        n=std::max({n,static_cast<uint32_t>(self)+1,static_cast<uint32_t>(index)+1,
                    other>=0&&other<0x1000?static_cast<uint32_t>(other)+1:0u});
        e.count=n;
    }
    e.moby=e.base+static_cast<uint32_t>(index)*0x100;
    std::memcpy(&e.vars,api_->memory+e.moby+0x68,4);
    int16_t uid;std::memcpy(&uid,api_->memory+e.moby+0xB2,2);e.uid=uid;
    elevator_read(e);
    return true;
}
// The elevator's fields as they are now.
void Runtime::elevator_read(Elevator& e)const{
    e.state=api_->memory[e.moby+0x20];
    if(e.vars)std::memcpy(&e.x9c,api_->memory+e.vars+0x9C,4);
    if(e.uid>=0){
        e.a=api_->memory[memory_address(0x210D40u)+0x464+e.uid];
        e.b=api_->memory[memory_address(0x2119B0u)+0x464+e.uid];
        e.nibble=api_->memory[memory_address(address("enemy_kill_count_table"))+(e.uid>>1)+(read32(address("current_planet"))<<10)];
    }
}
// The level's mobys' trigger bytes (+0xBC), in the array's first `count` slots (a deleted moby's too).
std::vector<uint8_t> Runtime::triggers_take(uint32_t base,uint32_t count)const{
    std::vector<uint8_t> out;
    for(uint32_t k=0;k<count&&k<0x1000;++k)out.push_back(api_->memory[base+k*0x100+0xBC]);
    return out;
}
void Runtime::elevator_put(const Elevator& e){
    api_->memory[e.moby+0x20]=e.state;
    if(e.vars)std::memcpy(api_->memory+e.vars+0x9C,&e.x9c,4);
    if(e.uid>=0){
        api_->memory[memory_address(0x210D40u)+0x464+e.uid]=e.a;
        api_->memory[memory_address(0x2119B0u)+0x464+e.uid]=e.b;
        api_->memory[memory_address(address("enemy_kill_count_table"))+(e.uid>>1)+(read32(address("current_planet"))<<10)]=e.nibble;
    }
}
// ---- the texts of what a location gives ----
// Where the game names the item it sells or pays, it names the location's scouted item there: the
// vendor's row under the cursor (its name, a weapon record's +0x08, and its description, +0x46),
// a giver's update (its texts that hold the item's name, as the NPCs' prompts do) and a spaceship
// challenge's reward line after its title. An item of this game is named in the game's words (its
// record's text); another player's as the room names it, with its player. A text of the mod's goes
// in one of the port's eight slots (ids 0x7F10 to 0x7F17, 96 bytes), in turn.
namespace{
// Per disc: the spaceship menus' reward line and titles; the hoverbike race menus' "Prize:" and
// g_selected_race_index (Barlow's, and Joba's own copy); the Giant Clank pads' notices (Dobbo's,
// Damosel's, the help one) and Maktar's portal to the Jamming Array's two; each planet's first
// challenge's description (its menu draws no reward line before the first win, so the reward goes after it).
// The notice bar is one line that does not wrap, and holds some 54 letters: "Sabotage the
// Thugs-4-Less Jamming Array: A Platinum Bolt" ran off its edge. "notice: reward" in at most kTextBar
// letters: the notice without its "Thugs-4-Less " when that is too long ("Sabotage the Jamming
// Array: ..."), else cut at a word to fit; the reward is never cut but to the bar.
constexpr std::size_t kTextBar=48;
// The letters of a text that take room: 8 to 15 change the colour.
std::size_t letters(const std::string& text){
    return static_cast<std::size_t>(std::count_if(text.begin(),text.end(),[](char c){return c<8||c>15;}));
}
// `name` (painted) in at most `most` letters, its colour closed.
std::string shorten(const std::string& name,std::size_t most){
    if(letters(name)<=most)return name;
    std::string out;std::size_t n=0;
    for(char c:name){if(c<8||c>15){if(n==most)break;++n;}out+=c;}
    return out+"\x08";
}
std::string notice_reward(std::string notice,const std::string& name){
    auto fits=[&]{return letters(notice)+2+letters(name)<=kTextBar;};
    if(!fits())for(std::size_t at;(at=notice.find("Thugs-4-Less "))!=std::string::npos;)notice.erase(at,13);
    if(!fits()){
        const std::size_t room=letters(name)+2<kTextBar?kTextBar-2-letters(name):0;
        std::size_t cut=0;
        for(std::size_t k=1;k<room&&k<notice.size();++k)if(notice[k]==' ')cut=k;
        while(cut>0&&std::strchr(" ,.:;-",notice[cut-1]))--cut;
        if(cut<8)return shorten(name,kTextBar); // no room for a notice worth reading: the reward alone
        notice.resize(cut);
    }
    return notice+": "+name;
}
struct TextDisc{const char* version;int reward_line;int titles[3][4];int race_reward;uint32_t race_index;int clank[3];int portal[2];int terminal[2];int bots[2];
    int shady[2];int hypnotist[3];int plumber[2];int trader[2];int arena_footer;int won_line;
    int story_text[3];int arena_won[3];int telescreen[2];int mystic[2];uint32_t race_index_joba;
    // The arena menus' "%s %d" (the times won) and medium font (each glyph's advance: its 4th byte),
    // Maktar's and Joba's.
    uint32_t arena_times[2];uint32_t arena_glyphs[2];};
const TextDisc kTextDiscs[]={
    {"ntsc",0x2FE0,{{0x2FD6,0x2FD8,0x2FD7,0x2FDA},{0x2FE2,0x2FE3,0x2FE5,0x2FE6},{0x2FF4,0x2FF5,0x2FF6,0x2FF7}},
     0x2F7D,0x1B0904u,{0x27C6,0x27ED,0x27B4},{0x27B0,0x27CD},{0x27D1,0x27D2},{0x27CE,0x27CF},
     {0x27BB,0x27BC},{0x27D9,0x27DA,0x27DB},{0x27D5,0x27D6},{0x27D3,0x27D4},0x2F3F,0x2FC6,{0x2FDB,0x2FE7,0x2FEF},{0x2F46,0x2F96,0x2F97},{0x27D7,0x27D8},{0x27DE,0x27DF},0x1B0894u,{0x1B1328u,0x1B16E8u},{0x28ED30u,0x2A3E70u}},
    {"pal",0xF04,{{0xEFA,0xEFC,0xEFB,0xEFE},{0xF06,0xF07,0xF09,0xF0A},{0xF18,0xF19,0xF1A,0xF1B}},
     0xEA2,0x1B0934u,{0x1318,0x133F,0x1306},{0x1302,0x131F},{0x1323,0x1324},{0x1320,0x1321},
     {0x130D,0x130E},{0x132B,0x132C,0x132D},{0x1327,0x1328},{0x1325,0x1326},0xE64,0xEEB,{0xEFF,0xF0B,0xF13},{0xE6B,0xEBB,0xEBC},{0x1329,0x132A},{0x1330,0x1331},0x1B08C4u,{0x1B1398u,0x1B1788u},{0x28EB30u,0x2A3CF0u}},
    {"ntsc2",0x2E76,{{0x2E6C,0x2E6E,0x2E6D,0x2E70},{0x2E78,0x2E79,0x2E7B,0x2E7C},{0x2E8A,0x2E8B,0x2E8C,0x2E8D}},
     0x2E13,0x1B08B4u,{0x1318,0x133F,0x1306},{0x1302,0x131F},{0x1323,0x1324},{0x1320,0x1321},
     {0x130D,0x130E},{0x132B,0x132C,0x132D},{0x1327,0x1328},{0x1325,0x1326},0x2DD5,0x2E5C,{0x2E71,0x2E7D,0x2E85},{0x2DDC,0x2E2C,0x2E2D},{0x1329,0x132A},{0x1330,0x1331},0x1B0844u,{0x1B1328u,0x1B1708u},{0x28EDB0u,0x2A3F70u}},
};
// Each planet's three spaceship challenge locations: the menu's cases 1 to 3 (its first is the story's).
const int kChallengeLocations[3][3]={{53,54,55},{102,103,104},{152,153,154}};
const int kStoryChallengeLocations[3]={50,100,150};
const int kRacePlatinumLocations[3]={51,101,151}; // each race's platinum bolt
// The coordinates each story challenge gives in the game (Notak, Todano, Snivelak): its results say so
// with "Downloaded coordinates for:", text 0x11EF + the level on the three discs.
const int kStoryCoordinates[3]={6,12,16};
constexpr int kCoordinatesDownloaded=0x11EF;
// The armors' names (Tetrafiber to Carbonox) and "You got the <armor>!" once bought, + 0 to 3.
constexpr int kArmorNames=0xAAD,kArmorGot=0x129B;
}
static bool scene_on(int location,int level);
const char* Runtime::text_of(int32_t id){
    const int32_t at=text_?text_(id):0;
    // The port's text slots are above 0x80000000: negative as an i32, so any address but 0 is one.
    return at!=0?reinterpret_cast<const char*>(api_->memory+static_cast<uint32_t>(at)):nullptr;
}
int32_t Runtime::text_put(const std::string& text){
    if(!text_game_)return 0;
    const int32_t at=text_game_(0x7F10+text_slot_);text_slot_=(text_slot_+1)%8;
    if(at==0)return 0;
    std::snprintf(reinterpret_cast<char*>(api_->memory+static_cast<uint32_t>(at)),96,"%s",text.c_str());
    return at;
}
// A text longer than a slot, in two side by side: the port keeps its slots in one block
// (host/options.c), which this checks by their addresses; where they are not, one slot's.
// A text longer than a slot, in `slots` side by side: the port keeps its slots in one block
// (host/options.c), which this checks by their addresses; where they are not, one slot's.
int32_t Runtime::text_put_wide(const std::string& text,int slots){
    if(!text_game_)return 0;
    if(text_slot_+slots>8)text_slot_=0;
    const int32_t at=text_game_(0x7F10+text_slot_);
    for(int k=1;k<slots;++k)
        if(at==0||static_cast<uint32_t>(text_game_(0x7F10+text_slot_+k))!=static_cast<uint32_t>(at)+96u*static_cast<uint32_t>(k))return text_put(text);
    text_slot_=(text_slot_+slots)%8;
    std::snprintf(reinterpret_cast<char*>(api_->memory+static_cast<uint32_t>(at)),96u*static_cast<size_t>(slots),"%s",text.c_str());
    return at;
}
int32_t Runtime::text_put_long(const std::string& text){return text_put_wide(text,2);}
// The spaceship challenges' menus draw their texts in a box with the level's own word wrap
// (FontPrintWrapped: Feltzin's func_L05_00302CE8, Hrugis Cloud's 0x3051E8, Gorn's 0x3032E8), 280 wide
// from x 117. It has no line break: a word that does not fit goes to the next line, and a space or
// control byte met past the box's right edge breaks the line (the control byte dropped, the space
// drawn on the new one). So a line of its own is the one before it filled with spaces, then 0x01.
// The advances are the level's glyph table's (each glyph's 4th byte), known on NTSC; elsewhere the
// line follows a space.
namespace{
constexpr int kBoxLeft=117,kBoxRight=117+280;
int glyph_advance(const uint8_t* glyphs,uint8_t c){return static_cast<int>(static_cast<int8_t>(glyphs[c*4+3]));}
// The x after `text` in the box, as the wrap lays it out, and its line (from 0) in `line`.
int box_end(const uint8_t* glyphs,const std::string& text,int& line){
    int x=kBoxLeft;line=0;
    for(size_t i=0;i<text.size();){
        const uint8_t c=static_cast<uint8_t>(text[i]);
        if(c==0x20||c<0x10){
            // past the edge: a control byte is dropped, a space drawn on the new line
            if(x>kBoxRight){x=kBoxLeft;++line;i+=c<0x10;continue;}
        }else{
            int end=x;
            for(size_t j=i;j<text.size();++j){
                const uint8_t d=static_cast<uint8_t>(text[j]);
                if(j>i&&(d==0x20||d<0x10))break;
                end+=glyph_advance(glyphs,d);
            }
            if(end>kBoxRight&&x!=kBoxLeft){x=kBoxLeft;++line;continue;} // the word goes to the next line
        }
        if(c<8||c>=16)x+=glyph_advance(glyphs,c); // 8 to 15 change the colour
        ++i;
    }
    return x;
}
// The spaces that take the box's line from `x` past its right edge (a space past it would break the
// line itself, and be drawn on the next).
size_t box_pad(const uint8_t* glyphs,int x){
    size_t pad=0;
    while(x+static_cast<int>(pad)*glyph_advance(glyphs,0x20)<=kBoxRight)++pad;
    return pad;
}
// The race's menu (NTSC): its description's ids (Feltzin's, Hrugis Cloud's, Gorn's). The reward line
// is drawn 111 below the description's top, its 7th line (16 each), at the box's bottom: a second
// line ("All Rings: X") fell out of the box. So both go in the description, ending on its line 7
// (from 0), and the reward line is empty. The race won and its platinum bolt not, the reward line is the
// game's own (its bolts), and "All Rings: X" ends the description on the line above it.
constexpr int kRaceText[3]={0x2FDF,0x2FEB,0x2FF2};
// Five of the port's eight slots: a space is 4 wide there, so an empty line is 71 bytes, and the longest of
// the three races' takes 395 with this game's names (four slots' 383 cut Feltzin's off with a planet's
// coordinates: "All Rings: X" fell out of the box again).
constexpr int kRaceSlots=5,kRaceLastLine=7;
// `next` after `out` (its x and line) from the box's line `target`, a line of its own.
bool race_add(const uint8_t* glyphs,std::string& out,int& x,int& line,const std::string& next,int target){
    while(line<target){out+=std::string(box_pad(glyphs,x),' ')+'\x01';x=kBoxLeft;++line;}
    if(line!=target)return false;
    out+=next;x=box_end(glyphs,out,line);
    return true;
}
// `text` (the race's description), then `reward` and `rings` each from a line of its own, the last
// ending on the box's line 7: the reward from line 6, or higher when a name takes two lines; false
// when they do not fit (a longer description, or more than the slots hold). `reward` empty: `rings`
// alone, ending on line 6 (the game's reward line is drawn as line 7).
bool race_lines(const uint8_t* glyphs,const std::string& text,const std::string& reward,const std::string& rings,std::string& out){
    const int last=reward.empty()?kRaceLastLine-1:kRaceLastLine;
    for(int first=kRaceLastLine-1;first>0;--first){
        out=text;int line;int x=box_end(glyphs,out,line);
        if(line>=first)return false;
        if(!reward.empty()&&!race_add(glyphs,out,x,line,reward,first))return false;
        if(!race_add(glyphs,out,x,line,rings,reward.empty()?first:line+1))return false;
        if(line<=last)return line==last&&out.size()<96u*static_cast<size_t>(kRaceSlots);
    }
    return false;
}
}
// The level's glyph table for the spaceship challenges' box (NTSC), or null.
const uint8_t* Runtime::box_glyphs()const{
    const std::string v=api_->version?api_->version:"ntsc";
    const uint32_t table=level_==5?0x002A2DB0u:level_==10?0x002A5230u:level_==15?0x002A1330u:0;
    if(v!="ntsc"||!table||!api_->relocate_level_data)return nullptr;
    const uint8_t* glyphs=api_->memory+api_->relocate_level_data(level_,table);
    const int space=glyph_advance(glyphs,0x20);
    return space>0&&space<=40&&glyph_advance(glyphs,'R')>0?glyphs:nullptr;
}
std::string Runtime::box_lines(const std::string& text,const std::string& next)const{
    if(const uint8_t* glyphs=box_glyphs()){
        int line;
        const size_t pad=box_pad(glyphs,box_end(glyphs,text,line));
        if(text.size()+pad+1+next.size()<192)return text+std::string(pad,' ')+'\x01'+next;
    }
    return text+" "+next;
}
int32_t Runtime::item_text_id(int item,int field)const{
    if(item<0||item>=56)return 0;
    const uint32_t at=memory_address(0x239BA0u)+read8(address("weapon_subid_table")+item)*0xE0;
    if(field==8){int32_t id;std::memcpy(&id,api_->memory+at+8,4);return id;}
    int16_t id;std::memcpy(&id,api_->memory+at+0x46,2);return id;
}
// An arena challenge's location (extra_arena_challenge_locations), by its index in its level's menu:
// Maktar's 1 to 11 (211 to 221), Joba's 2 to 10 (231 to 239); else -1 (the story's, New Game+'s).
int Runtime::arena_location(int challenge)const{
    if(level_==2&&challenge>=1&&challenge<=11)return 210+challenge;
    if(level_==11&&challenge>=2&&challenge<=10)return 229+challenge;
    return -1;
}
namespace {
// "<word> <item>" for a menu's "Prize:" line, at most 38 characters: the space it has beside the word,
// and the menus make it in 64 bytes of their own. A longer one loses its player's name, then its end.
std::string prize_line(const std::string& word,std::string name){
    const size_t most=38;
    if(word.size()+1+letters(name)>most&&!name.empty()&&name.back()==')'){
        const size_t who=name.rfind(" (");if(who!=std::string::npos&&who>0)name.resize(who);
    }
    const std::string line=word+" "+name;
    return letters(line)>most?shorten(line,most-3)+"...":line;
}
}
// The menu's formats (cut while its prize line is made) back, as the game has them.
void Runtime::prize_uncut(){
    arena_cut_=false;
    for(uint32_t& cut:race_cut_){if(cut&&level_==race_cut_level_&&std::memcmp(api_->memory+cut,"%s",3)==0)api_->memory[cut+2]=' ';cut=0;}
}
// Two formats of the menu cut after their "%s": the bolts are not drawn after the item.
void Runtime::prize_cut(uint32_t first,uint32_t second){
    prize_uncut();race_cut_level_=level_;
    for(int k=0;k<2;++k){
        const uint32_t fmt=api_->relocate_level_data(level_,k?second:first);
        char* f=reinterpret_cast<char*>(api_->memory+fmt);
        if(std::memcmp(f,"%s ",3)==0){f[2]='\0';race_cut_[k]=fmt;}
    }
}
// The arenas' menus (extra_arena_challenge_locations): a challenge whose location is to be checked names
// its item in the box of the times won, which the menu draws only for a challenge won. On every disc the
// menu fetches "Prize:" (the footer's id + 5) and the bolts' word, asks the challenge's prize
// (Arena_Prize), makes and draws that line, reads the win count, then, unless it is 0, fetches "Times
// won" (the footer's id - 1), reads the count again and makes "%s %d" of the two. So a count of 0 is 1
// from the prize's asking to that fetch, and the format is cut to the word, the item, for the line. The
// prize is asked at a win too, where the count is the game's to add to: only one asked right after those
// two texts is the menu's.
int32_t Runtime::arena_prize(int32_t challenge){
    const int32_t bolts=arena_prize_(challenge)*(prizes_raised()?10:1);
    const bool menu=arena_words_==2;arena_words_=0;
    const int location=arena_location(challenge);
    if(!menu||!enabled_||!api_->relocate_level_data||!options_.value("extra_arena_challenge_locations",0)
       ||!location_open(location)||location_reward(location).empty())return bolts;
    for(auto& row:data_["direct_checks"])if(row["location"].get<int>()==location){
        const uint32_t count=row["address"].get<uint32_t>();
        arena_box_=location;
        if(read8(count)==0){write8(count,1);arena_win_=count;}
        break;
    }
    return bolts;
}
// The win count made 1 for the menu, back at 0.
void Runtime::arena_win_back(){
    if(arena_win_&&read8(arena_win_)==1)write8(arena_win_,0);
    arena_win_=0;
}
// As much of a name as the times won's box has room for (its text begins at x 275), some ticks after it
// came up. A longer one scrolls: it waits, goes a letter at a time, waits at its end and begins again.
std::string Runtime::box_scroll(const std::string& name,uint32_t font,unsigned ticks)const{
    const int width=150;const unsigned hold=75,step=10;
    const uint8_t* glyphs=api_->memory+api_->relocate_level_data(level_,font);
    const auto entry=[&](char c){return static_cast<int>(static_cast<int8_t>(glyphs[static_cast<uint8_t>(c)*4+3]));};
    const bool known=entry(' ')>0&&entry('R')>0;
    const auto advance=[&](char c){return known?entry(c):9;};
    size_t last=name.size(); // the first letter shown at the end
    for(int w=0;last>0&&(w+=advance(name[last-1]))<=width;)--last;
    size_t from=0;
    if(last>0){
        const unsigned t=ticks%(2*hold+static_cast<unsigned>(last)*step);
        from=t<hold?0:std::min<size_t>((t-hold)/step+1,last);
    }
    size_t n=0;
    for(int w=0;from+n<name.size()&&(w+=advance(name[from+n]))<=width;)++n;
    return name.substr(from,n);
}
bool Runtime::location_open(int location)const{
    return location>=0&&active_locations_.count(location)&&!journal.checks.count(location);
}
// A location's scouted item, as the game shows it: an item of this game in the game's words, another
// player's as the room names it ("Hookshot (Friend)"); empty when it is not scouted.
// Its item is in its colour, as APRac2 has them: orange for progression, blue for useful, green for the
// rest; the player's name after it is not.
std::string Runtime::location_reward(int location,bool painted){
    if(painted){
        const std::string plain=location_reward(location,false);
        if(plain.empty())return plain;
        const json& row=scouts_.at(std::to_string(location));
        const bool own=row.value("player",0)==(identity_.is_object()?identity_.value("slot",0):0);
        const std::string who=own?"":row.value("player_name",std::string());
        const std::size_t end=who.empty()?plain.size():plain.size()-who.size()-3;
        return item_color(row.value("item",0),row.value("flags",0),own)+plain.substr(0,end)+"\x08"+plain.substr(end);
    }
    const auto it=scouts_.find(std::to_string(location));
    if(it==scouts_.end()||!it->is_object())return "";
    const json& row=*it;
    const int player=row.value("player",0),item=row.value("item",0);
    const int self=identity_.is_object()?identity_.value("slot",0):0;
    if(player==self){
        const auto own=items_.find(item);
        if(own!=items_.end()){
            const std::string kind=own->second.value("kind","");
            const int game_value=own->second.value("game_value",-1);
            if((kind=="WeaponData"||kind=="EquipmentData")&&game_value>0){
                const int32_t id=item_text_id(game_value,8);
                const char* name=id>0?text_of(id):nullptr;
                if(name&&*name)return name;
            }
            return own->second.value("name",row.value("item_name",std::string()));
        }
        return row.value("item_name",std::string());
    }
    std::string name=row.value("item_name",std::string("an item"));
    const std::string who=row.value("player_name",std::string());
    return who.empty()?name:name+" ("+who+")";
}
// An item's colour byte, by the room's flags. The items a slot starts with come without: this game's own
// are then what APRac2 makes of them (ItemPool.py).
char Runtime::item_color(int id,int flags,bool own)const{
    const auto found=items_.find(id);
    if(!(flags&7)&&own&&found!=items_.end()){
        static const std::set<std::string> key={"HELI_PACK","THRUSTER_PACK","LEVITATOR","SWINGSHOT","GRAVITY_BOOTS","GRIND_BOOTS",
            "GLIDER","DYNAMO","ELECTROLYZER","THERMANATOR","TRACTOR_BEAM","QWARK_STATUETTE","INFILTRATOR","HYPNOMATIC",
            "SPIDERBOT_GLOVE","HYPNOMATIC_PART"};
        const std::string kind=found->second.value("kind",""),symbol=found->second.value("symbol","");
        if(kind=="CoordData"||key.count(symbol))flags=1;
        else if(symbol!="BOLT_PACK")flags=2;
    }
    return flags&1?'\x0c':flags&2?'\x09':'\x0a';
}
// A location's "You got" line: "You got <item>!" in the item's colour, for this game's own
// coordinates the game's "Downloading coordinates to <planet>" (text 0x11EF + the planet), for its
// own OmniWrench Upgrade "Your wrench has been upgraded!". 0: none.
int32_t Runtime::got_text(int location){
    announced_.insert(location);
    const auto it=scouts_.find(std::to_string(location));
    const int self=identity_.is_object()?identity_.value("slot",0):0;
    if(it!=scouts_.end()&&it->is_object()&&it->value("player",0)==self){
        const auto own=items_.find(it->value("item",0));
        const int planet=own!=items_.end()&&own->second.value("kind","")=="CoordData"?own->second.value("game_value",-1):-1;
        if(planet>=1&&planet<=20)return text_(kCoordinatesDownloaded+planet);
        // This player's OmniWrench Upgrade: the wrench sellers' own words for it (Tabora's).
        if(it->value("item",0)==401)return text_put("Your wrench has been upgraded!");
    }
    const std::string name=location_reward(location);
    return name.empty()?0:text_put("You got "+name+"!");
}
// An armor's name in blue, the colour of a useful item: in the armor vendor's menu (mode 3), where the
// game has it plain, and in "You got the <armor>!", where the game has it in progression's orange.
// 0: another text.
int32_t Runtime::armor_text(int32_t id){
    if(id>=kArmorNames&&id<kArmorNames+4&&read32(0x1A8BB0)==5){
        int32_t kind;std::memcpy(&kind,api_->memory+memory_address(0x21F240u)+0x50,4);
        const char* name=kind==3?text_of(id):nullptr;
        return name&&*name?text_put(std::string("\x09")+name+"\x08"):0;
    }
    if(id>=kArmorGot&&id<kArmorGot+4){
        const char* got=text_of(id);
        const char* open=got?std::strchr(got,'\x0c'):nullptr;
        if(!open)return 0;
        std::string line=got;line[static_cast<size_t>(open-got)]='\x09';
        return text_put(line);
    }
    return 0;
}
int32_t Runtime::text(int32_t id){
    if(!message_text_.empty()){const std::string line=std::move(message_text_);message_text_.clear();return text_put_wide(line,3);} // message_put's
    // The arena's box is made. The race menu fetches its bolts' word before it makes its line, so its
    // cut stays until the next tick.
    if(arena_cut_)prize_uncut();
    const int box=arena_box_;arena_box_=-1;arena_win_back();
    if(!enabled_||(id>=0x7F10&&id<0x7F18))return text_(id);
    if(const int32_t offer=crystal_offer(id))return offer;
    if(const int32_t armor=armor_text(id))return armor;
    if(!show_rewards)return text_(id);
    const std::string v=api_->version?api_->version:"ntsc";
    const TextDisc* disc=nullptr;for(const auto& d:kTextDiscs)if(v==d.version)disc=&d;
    arena_words_=disc&&id==disc->arena_footer+5?1:arena_words_==1?2:0;
    // The spaceship challenges' menus: a title, then its reward line.
    const int planet=level_==5?0:level_==10?1:level_==15?2:-1;
    if(disc&&planet>=0){
        for(int k=0;k<4;++k)if(disc->titles[planet][k]==id){
            challenge_case_=k;
            // Its location, when it is still to be checked: its results name what it gives.
            const int location=k==0?kStoryChallengeLocations[planet]:kChallengeLocations[planet][k-1];
            won_location_=location_open(location)?location:-1;won_level_=level_;
        }
        // Its results after the first win: "You won X." for the bolts (or the story's coordinates).
        if(won_location_>=0&&won_level_==level_&&((challenge_case_>=1&&id==disc->won_line)
            ||(challenge_case_==0&&id==kCoordinatesDownloaded+kStoryCoordinates[planet]))){
            const char* line=text_of(disc->won_line);
            const char* number=line?std::strchr(line,'%'):nullptr;
            const std::string name=location_reward(won_location_);
            if(number&&!name.empty()){
                announced_.insert(won_location_);
                if(const int32_t at=text_put(std::string(line,static_cast<size_t>(number-line))+name+"."))return at;
            }
        }
        // The first challenge's menu draws a reward line only for a replay's bolts, so before its first
        // win its description says the reward, with the game's own "Reward: " in front, on a line of
        // its own (box_lines).
        if(id==disc->story_text[planet]){
            const char* text=text_of(id);
            const char* line=text_of(disc->reward_line);
            const int location=kStoryChallengeLocations[planet];
            const std::string name=location_open(location)?location_reward(location):"";
            if(text&&line&&!name.empty()){
                const char* number=std::strchr(line,'%');
                const std::string out=box_lines(text,std::string(line,number?static_cast<size_t>(number-line):0)+name);
                if(const int32_t at=text_put_long(out))return at;
            }
        }
        // The race (NTSC), its platinum bolt's location still to be checked: its description ends with
        // both reward lines, and its reward line is empty; its own location checked (or not in the
        // pool), with "All Rings: X" alone, over the game's reward line (race_lines).
        if(challenge_case_==3&&v=="ntsc"&&(id==kRaceText[planet]||id==disc->reward_line)){
            const char* text=text_of(kRaceText[planet]);
            const char* line=text_of(disc->reward_line);
            const int location=kChallengeLocations[planet][2],bolt=kRacePlatinumLocations[planet];
            const uint8_t* glyphs=box_glyphs();
            const bool open=location_open(location);
            const std::string name=open?location_reward(location):"";
            const std::string bolt_name=location_open(bolt)?location_reward(bolt):"";
            if(glyphs&&text&&line&&(!open||!name.empty())&&!bolt_name.empty()){
                const char* number=std::strchr(line,'%');
                const std::string reward=open?std::string(line,number?static_cast<size_t>(number-line):0)+name:"";
                std::string race;
                if(race_lines(glyphs,text,reward,"All Rings: "+bolt_name,race)){
                    if(id!=kRaceText[planet]&&!open)return text_(id);
                    if(const int32_t at=id==kRaceText[planet]?text_put_wide(race,kRaceSlots):text_put(""))return at;
                }
            }
        }
        if(id==disc->reward_line&&challenge_case_>=0&&challenge_case_<=3){
            // The first is the story's mission (Defeat Thug Ships, Destroy Defenses, Defeat Thug Fleet).
            const int location=challenge_case_==0?kStoryChallengeLocations[planet]:kChallengeLocations[planet][challenge_case_-1];
            const char* line=text_of(id);
            const std::string name=location_open(location)?location_reward(location):"";
            // The last challenge, the race, has the planet's platinum bolt on its course: its line
            // names that location's item too, on a line of its own ("All Rings: X", box_lines).
            const int bolt=challenge_case_==3?kRacePlatinumLocations[planet]:-1;
            const std::string rings=bolt>=0&&location_open(bolt)?location_reward(bolt):"";
            if(line&&(!name.empty()||!rings.empty())){
                const char* number=std::strchr(line,'%');
                // the race already won: the game's own line (its bolts)
                const std::string reward=name.empty()?std::string(line)
                    :std::string(line,number?static_cast<size_t>(number-line):0)+name;
                const std::string after=rings.empty()?"":"All Rings: "+rings;
                const std::string out=after.empty()?reward:box_lines(reward,after);
                if(const int32_t at=after.empty()?text_put(out):text_put_long(out))return at;
            }
        }
    }
    // The Giant Clank pads (Dobbo's to its orbit's Thug Leader, Damosel's to the Mothership) and
    // Maktar's portal to the Jamming Array: their notice, then ": X" (the bar is one line and does not
    // wrap: " - Reward: X" ran a long notice off its edge).
    if(disc){
        int location=-1;
        auto planet_location=[&](int p){auto it=planet_locations_.find(p);return it!=planet_locations_.end()?it->second:-1;};
        auto item_location=[&](int i){auto it=item_locations_.find(i);return it!=item_locations_.end()?it->second:-1;};
        if((id==disc->clank[0]||id==disc->clank[2])&&level_==9)location=planet_location(11);
        else if((id==disc->clank[1]||id==disc->clank[2])&&level_==18)location=item_location(5);
        else if((id==disc->portal[0]||id==disc->portal[1])&&level_==2)location=planet_location(4);
        // Dobbo's Facility Terminal: its prompts (too few bolts, enough), with the price in them.
        else if((id==disc->terminal[0]||id==disc->terminal[1])&&level_==9)location=planet_location(10);
        // Notak's worker bots' door: pay them, they open it, and their scene gives Siberius's coordinates.
        else if((id==disc->bots[0]||id==disc->bots[1])&&level_==6)location=planet_location(7);
        // Smolg's telescreen transmission seller: the purchase gives Damosel's coordinates (Smolg: Mutant Crab).
        else if((id==disc->telescreen[0]||id==disc->telescreen[1])&&level_==17)location=planet_location(18);
        // Grelbin's Mystic: 16 moonstones for his Hypnomatic Part (Grelbin: Mystic More Moonstones).
        else if((id==disc->mystic[0]||id==disc->mystic[1])&&level_==19)location=191;
        // The NPCs who sell or trade an item: Joba's Shady Salesman (the Levitator), Damosel's
        // Hypnotist (the Hypnomatic), Aranos Prison's plumber, Todano's Qwark Statuette trader.
        else if((id==disc->shady[0]||id==disc->shady[1])&&level_==11)location=item_location(8);
        else if((id==disc->hypnotist[0]||id==disc->hypnotist[1]||id==disc->hypnotist[2])&&level_==18)location=item_location(55);
        else if((id==disc->plumber[0]||id==disc->plumber[1])&&level_==14)location=item_location(49);
        else if((id==disc->trader[0]||id==disc->trader[1])&&level_==12)location=item_location(7);
        if(location_open(location)){
            const std::string name=location_reward(location);
            const char* notice=text_of(id);
            if(!name.empty()&&notice){
                // Grelbin's Mystic trades moonstones "for the \x0cHypnomatic\x08 part": the location's item
                // in its place, in colour ("You need 16 \x0cMoonstones\x08 for \x0cSheepinator\x08.").
                if(id==disc->mystic[0]||id==disc->mystic[1]){
                    std::string text=notice;
                    for(const char* word:{"the \x0cHypnomatic\x08 part","\x0cHypnomatic\x08 part"}){
                        const std::size_t at=text.find(word);
                        if(at==std::string::npos)continue;
                        if(const int32_t put=text_put(text.replace(at,std::strlen(word),name)))return put;
                        break;
                    }
                }
                // A prompt that names its item in colour ("Buy \x0cLevitator\x08 for %d bolts") names
                // the reward there instead: the prompt's bar is one line, and the reward after it ran
                // off its edge. The Hypnotist's count of parts ("You need %d more \x0cHypnomatic\x08 parts.")
                // says what the parts are for: "You need %d more parts for \x0cSheepinator\x08.", which fits.
                const char* open=std::strchr(notice,'\x0c');
                const char* close=open?std::strchr(open,'\x08'):nullptr;
                if(close&&id==disc->hypnotist[0]){
                    if(const int32_t at=text_put(std::string(notice,static_cast<size_t>(open-notice))+"parts for "+name+"."))return at;
                }
                else if(close){
                    if(const int32_t at=text_put(std::string(notice,static_cast<size_t>(open-notice))+name+(close+1)))return at;
                }
                // Notak's worker bots sell "transmission", Smolg's seller "telescreen transmission" (the
                // coordinates) and Aranos Prison's plumber the "Captain Qwark action figure": the
                // location's item in its place ("Buy Sheepinator for %d bolts.").
                else if(id==disc->bots[0]||id==disc->bots[1]||id==disc->telescreen[0]||id==disc->telescreen[1]
                        ||id==disc->plumber[0]||id==disc->plumber[1]){
                    std::string text=notice;
                    std::size_t at=std::string::npos;size_t n=0;
                    for(const char* word:{"\x01 the Captain Qwark action figure","Captain Qwark action figure","telescreen transmission","the transmission"})
                        if(at==std::string::npos&&(at=text.find(word))!=std::string::npos)n=std::strlen(word);
                    if(at==std::string::npos){at=text.find("transmission");n=12;}
                    if(at!=std::string::npos){if(const int32_t put=text_put(text.replace(at,n,name)))return put;}
                    else if(const int32_t put=text_put(notice_reward(text,name)))return put;
                }
                // Else the reward after it (the bar is one line: the game's \x01 there is no line break).
                else if(const int32_t at=text_put(notice_reward(notice,name)))return at;
            }
        }
        // The OmniWrench upgrade's message at Tabora's and Aranos Prison's sellers (its help: the title
        // "Wrench Upgrade", then "Your wrench has been upgraded!" or "Your wrench now does more
        // damage!"), their location checked: the location's item, when it is no OmniWrench Upgrade of
        // this player's.
        if(level_==8||level_==14){
            const int location=level_==8?86:143;
            const auto scout=scouts_.find(std::to_string(location));
            const int self=identity_.is_object()?identity_.value("slot",0):0;
            const bool upgrade=scout!=scouts_.end()&&scout->is_object()&&scout->value("player",0)==self&&scout->value("item",0)==401;
            const char* text=journal.checks.count(location)&&!upgrade?text_of(id):nullptr;
            if(text&&std::strcmp(text,"Wrench Upgrade")==0){
                const std::string name=location_reward(location);
                if(!name.empty())if(const int32_t at=text_put(name))return at;
            }
            else if(text&&(std::strncmp(text,"Your wrench has been upgraded",29)==0||std::strcmp(text,"Your wrench now does more damage!")==0)){
                if(const int32_t at=got_text(location))return at;
            }
        }
        // The game's "You got the <Dynamo>!" (an item, a part, a platinum bolt, a boost got): the item
        // of the location it was got at, in the item's colour.
        if(const char* got=text_of(id)){
            const int location=got_location(got);
            if(location>=0){if(const int32_t at=got_text(location))return at;}
        }
        // A coordinates location's "Downloading coordinates to <planet>" (its scene's, as it is
        // checked): the location's item instead, in the "You got" words.
        if(id>kCoordinatesDownloaded&&id<=kCoordinatesDownloaded+20){
            const auto found=planet_locations_.find(id-kCoordinatesDownloaded);
            const int location=found!=planet_locations_.end()?found->second:-1;
            if(location>=0&&got_here_.count(location)&&scene_on(location,level_)){
                if(const int32_t at=got_text(location))return at;
            }
        }
        // The arenas' "You have earned the <Gravity Boots>" screens, in the item's colour, at the win
        // (the location checked by then): the location's item there (Maktar's Electrolyzer, Joba's
        // Gravity Boots and Infiltrator).
        if(level_==2||level_==11){
            static const int kWonItems[3]={38,19,51};
            for(int k=0;k<3;++k){
                if(id!=disc->arena_won[k]||(k==0)!=(level_==2))continue;
                const int location=item_location(kWonItems[k]);
                const char* text=text_of(id);
                const char* open=text?std::strchr(text,'\x0c'):nullptr;
                const char* close=open?std::strchr(open,'\x08'):nullptr;
                const std::string name=location>=0&&active_locations_.count(location)?location_reward(location):"";
                if(close&&!name.empty()){
                    announced_.insert(location);
                    if(const int32_t at=text_put(std::string(text,static_cast<size_t>(open-text))+name+(close+1)))return at;
                }
                break;
            }
        }
        // The arenas' challenge menus: while one is on screen (its footer asked), a title naming
        // its location's item names the location's item instead (Maktar's Electrolyzer, Joba's
        // Gravity Boots and Infiltrator).
        if((level_==2||level_==11)){
            if(id==disc->arena_footer)arena_seen_=frames_;
            else if(frames_-arena_seen_<=1){
                const std::vector<int> items=level_==2?std::vector<int>{38}:std::vector<int>{19,51};
                for(int item:items){
                    const int location=item_location(item);
                    const int32_t own=item_text_id(item,8);
                    const char* own_name=own>0?text_of(own):nullptr;
                    const char* text=text_of(id);
                    if(!location_open(location)||!own_name||!*own_name||!text)continue;
                    const std::string from=own_name,name=location_reward(location);
                    std::string s=text;
                    if(name.empty()||s.find(from)==std::string::npos)continue;
                    for(size_t at=0;(at=s.find(from,at))!=std::string::npos;at+=name.size())s.replace(at,from.size(),name);
                    if(const int32_t at=text_put(s))return at;
                }
            }
        }
        // The arenas' menus: a challenge's item in the times won's box (arena_prize).
        if(box>=0&&id==disc->arena_footer-1&&(level_==2||level_==11)){
            if(box!=box_location_||frames_-box_seen_>2){box_location_=box;box_since_=frames_;}
            box_seen_=frames_;
            const int arena=level_==2?0:1;
            if(const int32_t at=text_put(location_reward(box).substr(0,1)+box_scroll(location_reward(box,false),disc->arena_glyphs[arena],frames_-box_since_)+"\x08")){
                prize_cut(disc->arena_times[arena],disc->arena_times[arena]);arena_cut_=true;return at;
            }
        }
        // The hoverbike races' menus: a race's "Prize:", then its location's item alone: the game's two
        // formats, the word with the bolts ("%s %d %s", the race index + 0x3C on every disc) and with a
        // prize of no bolts ("%s ?", + 0x4C), are cut after the "%s" while the line is drawn, back the
        // next tick. The first race's location is its story reward; races 2 to
        // 5 are locations 251 to 254 (Barlow's) and 261 to 264 (Joba's) with
        // extra_hoverbike_race_locations. Joba's copy of the race code reads its own index.
        if(id==disc->race_reward&&(level_==4||level_==11)&&api_->relocate_level_data){
            const bool joba=level_==11;
            const uint32_t index=joba?disc->race_index_joba:disc->race_index;
            int32_t race;std::memcpy(&race,api_->memory+api_->relocate_level_data(level_,index),4);
            const int race_location=race==0?(joba?item_location(54):planet_location(5))
                :race>=1&&race<=4?(joba?261:251)+race-1:-1;
            const char* word=text_of(id);
            if(location_open(race_location)&&word){
                const std::string name=location_reward(race_location);
                if(!name.empty()){if(const int32_t at=text_put(prize_line(word,name))){prize_cut(index+0x3C,index+0x4C);return at;}}
            }
        }
    }
    // The vendor's row under the cursor, a randomized slot not bought: its reward's name, its description.
    if(read32(0x1A8BB0)==5){
        const uint32_t root=memory_address(0x21F240u);int32_t kind,gadgetron,cursor,count;
        std::memcpy(&kind,api_->memory+root+0x50,4);std::memcpy(&gadgetron,api_->memory+root+0x744,4);
        std::memcpy(&cursor,api_->memory+root+0x80,4);std::memcpy(&count,api_->memory+root+0x740,4);
        const bool randomized=options_.value(gadgetron?"randomize_gadgetron_vendor":"randomize_megacorp_vendor",0)!=0;
        if(kind==0&&randomized&&cursor>=0&&cursor<count&&count<=64){
            int32_t row[6];std::memcpy(row,api_->memory+root+0x140+cursor*0x18,sizeof row);
            int location=-1;
            for(auto& r:data_["vendors"][gadgetron?"gadgetron":"megacorp"])
                if(r["item"].get<int>()==row[0])location=r["location"].get<int>();
            if(row[1]==0&&row[5]==0&&location_open(location)){
                const std::string name=location_reward(location);
                if(!name.empty()&&id==item_text_id(row[0],8)){if(const int32_t at=text_put(name))return at;}
                if(!name.empty()&&id==item_text_id(row[0],0x46)){
                    const auto it=scouts_.find(std::to_string(location));
                    const int self=identity_.is_object()?identity_.value("slot",0):0;
                    if(it!=scouts_.end()&&it->value("player",0)==self){
                        const auto own=items_.find(it->value("item",0));
                        const int game_value=own!=items_.end()?own->second.value("game_value",-1):-1;
                        const int32_t desc=own!=items_.end()&&own->second.value("kind","")=="WeaponData"?item_text_id(game_value,0x46):0;
                        if(desc>0)return text_(desc);
                    }
                    if(const int32_t at=text_put(name))return at;
                }
            }
        }
    }
    // A giver's update (an NPC's sale, a prize): the item it gives named as its location's item.
    if(text_giving_)for(int item:*text_giving_){
        const auto found=item_locations_.find(item);
        if(found==item_locations_.end()||!location_open(found->second))continue;
        const std::string name=location_reward(found->second);
        const int32_t own=item_text_id(item,8);
        const char* own_name=own>0?text_of(own):nullptr;
        if(name.empty()||!own_name||!*own_name)continue;
        const std::string from=own_name;
        const char* text=text_of(id);
        if(!text||name==from)continue;
        std::string s=text;
        if(s.find(from)==std::string::npos)continue;
        for(size_t at=0;(at=s.find(from,at))!=std::string::npos;at+=name.size())s.replace(at,from.size(),name);
        if(const int32_t at=text_put(s))return at;
    }
    return text_(id);
}
void Runtime::count_kill(uint32_t moby,int32_t type){
    if(!enabled_||!options_.value("enable_bolt_multiplier",0)){kill_(moby,type);return;}
    auto base=views_.size();view(0x1A7A0A,1);kill_(moby,type);restore_views(base);
}
void Runtime::serialize(uint32_t out){
    // Serializers nested in NPC updates must see the real AP inventory, then the NPC view resumes.
    // Direct-write pickups may save before their update returns. Capture their checks first.
    if(enabled_)for(const auto& v:views_)if(v.location>=0&&read8(v.address)>v.shown)check(v.location);
    for(auto i=views_.rbegin();i!=views_.rend();++i)write8(i->address,i->real);
    if(enabled_)try{checkpoint();}catch(const std::exception& e){fault(e.what());}
    serialize_(out);
    for(auto& v:views_)write8(v.address,v.shown);
}
void Runtime::check(int location){
    if(!active_locations_.count(location))return;
    got_here_.insert(location); // its "You got ..." names its item (got_location)
    if(journal.check(location,active_locations_)){checkpoint();publish();sent_item(location);status("ArchipelagoRAC2 location checked: "+std::to_string(location));}
    for(const auto& item:item_locations_)if(item.second==location)write8(address("secondary_inventory")+item.first,1);
}
void Runtime::item_give(int id){
    if(giving_){give_(id);return;}
    if(!enabled_)return; // Opted-in campaigns cannot receive vanilla rewards before binding.
    // The tutorial's Lancer and Gravity Bomb are the player's only as received items (a starting
    // weapon, or the pool's): the game gives them at a new game's start and may again on any level.
    if(id==30||id==42)return;
    auto location=item_locations_.find(id);
    if(location!=item_locations_.end()&&active_locations_.count(location->second)){check(location->second);return;}
    give_(id);
}
int Runtime::item_equip(int id){
    // A randomized vendor's purchase is not put in his hand (APRac2 patches the vendor's confirm menu
    // to equip nothing): menu 5 on screen, a weapons vendor (+0x50 0), Megacorp's or Gadgetron's.
    if(enabled_&&read32(0x1A8BB0)==5){
        const uint32_t root=memory_address(0x21F240u);int32_t kind,gadgetron;
        std::memcpy(&kind,api_->memory+root+0x50,4);std::memcpy(&gadgetron,api_->memory+root+0x744,4);
        if(kind==0&&options_.value(gadgetron?"randomize_gadgetron_vendor":"randomize_megacorp_vendor",0))return 0;
    }
    if(enabled_&&!giving_&&id>0&&id<56&&id!=10){
        bool owned=read8(address("inventory")+id)!=0;
        for(auto& v:views_)if(v.address==address("inventory")+id)owned=v.real!=0;
        if(!owned)return 0;
    }
    return equip_(id);
}
// A coordinates location's scene (item_reward_trigger_update) deletes itself, unplayed, when its
// planet is on the ship's map already: a starting planet's, or one received. So on the level of a
// location not checked, its planet's byte of the map (unlocked_planets) is off, and the scene's
// unlock is that check; elsewhere a planet whose coordinates were received is on the map again.
// The map's list of planets (the menu's order) is the game's own, never touched. A location's
// level is its id's tens (APRac2's numbering; every PLANET_UNLOCK_TO_LOCATION_ID row has it so).
// A location's level, its id's tens; -1 for the extra challenges' and the vendors' (210 and up).
static int location_level(int location){return location>=0&&location<210?location/10:-1;}
// Whether a location's scene runs on this level: its id's tens, and for Maktar: Deactivate Jamming
// Array (22, Barlow's coordinates) the Jamming Array (26), a level of its own the challenge is flown to.
static bool scene_on(int location,int level){
    return location_level(location)==level||(location==22&&level==26);
}
void Runtime::coords_hold(int level){
    for(const auto& [planet,location]:planet_locations_){
        if(planet<0||planet>=32||!active_locations_.count(location))continue;
        const uint32_t on=address("unlocked_planets")+planet;
        int coords=0;
        for(const auto& entry:items_)
            if(entry.second.value("kind","")=="CoordData"&&entry.second.value("game_value",-1)==planet){coords=entry.first;break;}
        if(scene_on(location,level)&&!journal.checks.count(location)){if(read8(on))write8(on,0);}
        else if(!read8(on)&&coords&&count(coords))write8(on,1);
    }
}
// Dobbo's Facility Terminal (UpdateDobboPaidOfferNpc, class 3600) is no reward trigger: at its first
// update, as the level loads, it is done (state 9: its sale, the robot and the glide pad after it
// skipped) when Hrugis Cloud's byte of the map is on. Its room is reached only by the teleporter by
// the ship (it lands the hero at (316, 586, 394), the terminal at (315.6, 595.2, 393.9)). So, the
// terminal's location not checked, Hrugis Cloud is off the map only while the hero is in that room:
// the teleporter taken, the byte is off and a terminal done is put back to state 0, to start its sale
// now; out of the room (the teleporter back, the Ship Shack's shortcut, another level), Hrugis
// Cloud's coordinates received, the byte is on again.
bool Runtime::in_terminal_room(){
    constexpr uint32_t kRam=0x2000000,kSize=0x100;constexpr float kRoom=40.0f;
    if(!api_->hero_pose||!api_->relocate_data)return false;
    openrac_pose pose{};pose.size=sizeof pose;
    if(api_->hero_pose(&pose)!=OPENRAC_HOOK_OK)return false;
    const std::string v=api_->version?api_->version:"ntsc";
    const uint32_t table=api_->relocate_data(v=="ntsc2"?0x1B1ADCu:0x1B1B5Cu);
    auto u32=[&](uint32_t a){uint32_t x;std::memcpy(&x,api_->memory+a,4);return x;};
    if(table==0||table>kRam-12)return false;
    const uint32_t first=u32(table),end=u32(table+8);
    if(first==0||first>kRam-kSize||end<=first||end>kRam||(end-first)%kSize)return false;
    for(uint32_t m=first;m<end;m+=kSize){
        int16_t c;std::memcpy(&c,api_->memory+m+0xAA,2);
        uint8_t& state=api_->memory[m+0x20];
        if(c!=3600||state>=0x7F)continue;
        float at[3];std::memcpy(at,api_->memory+m+0x10,sizeof at);
        const float dx=at[0]-pose.position[0],dy=at[1]-pose.position[1],dz=at[2]-pose.position[2];
        if(dx*dx+dy*dy+dz*dz>kRoom*kRoom)return false;
        if(state==9){state=0;status("ArchipelagoRAC2: Dobbo's Facility Terminal, its location not checked: its sale started again");}
        return true;
    }
    return false;
}
void Runtime::terminal_hold(int level){
    constexpr int kHrugis=10;
    const auto found=planet_locations_.find(kHrugis);
    if(found==planet_locations_.end()||!active_locations_.count(found->second))return;
    const uint32_t on=address("unlocked_planets")+kHrugis;
    int coords=0;
    for(const auto& entry:items_)
        if(entry.second.value("kind","")=="CoordData"&&entry.second.value("game_value",-1)==kHrugis){coords=entry.first;break;}
    const bool room=scene_on(found->second,level)&&!journal.checks.count(found->second)&&in_terminal_room();
    if(room){if(read8(on))write8(on,0);}
    else if(!read8(on)&&coords&&count(coords))write8(on,1);
    if(room!=terminal_room_){terminal_room_=room;
        status(room?"ArchipelagoRAC2: in Dobbo's Facility Terminal's room: Hrugis Cloud off the map":"ArchipelagoRAC2: out of Dobbo's Facility Terminal's room");}
}
// Maktar's Photo Booth (message_sequence_update, class 3153) is no reward trigger: each tick it waits
// for the hero in its booth, and plays its scene (then unlocks Endako: Maktar: Photo Booth) only while
// Endako's byte of the map is off and its story byte is not set. So, location 21 not checked, Endako
// is off the map only while the hero is by the booth (40 of its controller): the ship's map is the
// player's anywhere else on Maktar.
bool Runtime::by_booth(){
    constexpr uint32_t kRam=0x2000000,kSize=0x100;constexpr float kNear=40.0f;
    if(!api_->hero_pose||!api_->relocate_data)return false;
    openrac_pose pose{};pose.size=sizeof pose;
    if(api_->hero_pose(&pose)!=OPENRAC_HOOK_OK)return false;
    const std::string v=api_->version?api_->version:"ntsc";
    const uint32_t table=api_->relocate_data(v=="ntsc2"?0x1B1ADCu:0x1B1B5Cu);
    auto u32=[&](uint32_t a){uint32_t x;std::memcpy(&x,api_->memory+a,4);return x;};
    if(table==0||table>kRam-12)return false;
    const uint32_t first=u32(table),end=u32(table+8);
    if(first==0||first>kRam-kSize||end<=first||end>kRam||(end-first)%kSize)return false;
    for(uint32_t m=first;m<end;m+=kSize){
        int16_t c;std::memcpy(&c,api_->memory+m+0xAA,2);
        if(c!=3153||api_->memory[m+0x20]>=0x7F)continue;
        float at[3];std::memcpy(at,api_->memory+m+0x10,sizeof at);
        const float dx=at[0]-pose.position[0],dy=at[1]-pose.position[1],dz=at[2]-pose.position[2];
        return dx*dx+dy*dy+dz*dz<=kNear*kNear;
    }
    return false;
}
void Runtime::booth_hold(int level){
    constexpr int kEndako=3;
    const auto found=planet_locations_.find(kEndako);
    if(found==planet_locations_.end()||!active_locations_.count(found->second))return;
    const uint32_t on=address("unlocked_planets")+kEndako;
    int coords=0;
    for(const auto& entry:items_)
        if(entry.second.value("kind","")=="CoordData"&&entry.second.value("game_value",-1)==kEndako){coords=entry.first;break;}
    const bool near=scene_on(found->second,level)&&!journal.checks.count(found->second)&&by_booth();
    if(near){if(read8(on))write8(on,0);}
    else if(!read8(on)&&coords&&count(coords))write8(on,1);
}
// Todano's Rocket Silo scene (Todano: Search Rocket Silo, Boldan's coordinates) is Todano's own copy
// of the reward trigger (requirement_trigger_update, class 3950), which the trigger hook does not see:
// at its first update, as the level loads, it deletes itself when Boldan is on the map. So, location
// 120 not checked, Boldan is off the map while Todano loads and for 30 ticks of play after; then the
// ship's map is the player's.
void Runtime::silo_hold(const openrac_play_status& st){
    // Todano's Rocket Silo (Boldan's coordinates), Oozla's scene at the Megacorp store's end
    // (Maktar Nebula's, func_L01_00410AD0), Boldan's at Fizzwidget, the path's end (Aranos
    // Prison's, func_L13_0041CD20) and, as far as play shows, Barlow's after the first hoverbike race
    // (Feltzin's; scan too): all are their level's copy of the reward trigger.
    constexpr int kPlanets[4]={13,2,14,5};
    const int from=silo_from_;silo_from_=st.level;
    for(int k=0;k<4;++k){
        const int planet=kPlanets[k];
        const auto found=planet_locations_.find(planet);
        if(found==planet_locations_.end()||!active_locations_.count(found->second))continue;
        bool held=false;
        if(scene_on(found->second,st.level)&&!journal.checks.count(found->second)){
            if(from!=st.level||st.loads!=silo_loads_)silo_ticks_[k]=0;
            held=silo_ticks_[k]<30;
            if(st.phase==OPENRAC_PLAY_PLAYING)++silo_ticks_[k];
        }
        const uint32_t on=address("unlocked_planets")+planet;
        int coords=0;
        for(const auto& entry:items_)
            if(entry.second.value("kind","")=="CoordData"&&entry.second.value("game_value",-1)==planet){coords=entry.first;break;}
        if(held){if(read8(on))write8(on,0);}
        else if(!read8(on)&&coords&&count(coords))write8(on,1);
    }
    silo_loads_=st.loads;
}
// Levels that turn their scene off by a planet's byte, not by a reward trigger the trigger hook sees:
// while the player is on the level, its location not checked, the planet is off the map's bytes;
// elsewhere, its coordinates received, it is on again. The map's list (the menu) keeps it.
// - The Jamming Array (level 26, Maktar Nebula's challenge): its towers destroyed, the scene that
//   ends it and puts Barlow on the map (Maktar: Deactivate Jamming Array) did not play when Barlow
//   was on the map already.
// - Siberius (7): with Tabora (8) on the map, the level is as after the Thief (func_L07_003F7BF0,
//   func_L07_003FF618, func_L07_0040E198 read Tabora's byte), and the truck's back door to the
//   Thief (Siberius: Defeat Thief) is shut.
void Runtime::jamming_hold(int level){
    constexpr struct{int planet,level;}kHolds[]={{4,26},{8,7}};
    for(const auto& hold:kHolds){
        const auto found=planet_locations_.find(hold.planet);
        if(found==planet_locations_.end()||!active_locations_.count(found->second))continue;
        const uint32_t on=address("unlocked_planets")+hold.planet;
        int coords=0;
        for(const auto& entry:items_)
            if(entry.second.value("kind","")=="CoordData"&&entry.second.value("game_value",-1)==hold.planet){coords=entry.first;break;}
        const bool held=level==hold.level&&!journal.checks.count(found->second);
        if(held){if(read8(on))write8(on,0);}
        else if(!read8(on)&&coords&&count(coords))write8(on,1);
    }
}
// With the hook point: the planet bytes of this level's locations not checked are off only while a
// reward trigger's update runs (it deletes itself, unplayed, when its planet is on the map), then
// the player's again: the ship's map is never short of a planet.
void Runtime::reward_trigger(uint32_t moby){
    if(!enabled_){trigger_(moby);return;}
    auto base=views_.size();
    for(const auto& [planet,location]:planet_locations_)
        if(planet>=0&&planet<32&&active_locations_.count(location)&&scene_on(location,level_)&&!journal.checks.count(location))
            view(address("unlocked_planets")+planet,0,location);
    try{trigger_(moby);}catch(...){restore_views(base);throw;}
    restore_views(base);
}
// Joba's Infiltrator locks (class 0xB29, infiltrator_lock_update), as the item randomizer's: the one by
// the arena's way out raises its force field after the Cage Match, and the Infiltrator may be anywhere.
// Each lock's byte of the nibble table (by its spawn id / 2 + the map << 10, as the lock reads it) is
// marked solved, as the lock marks it when its puzzle is won: from its first update (state 0) the lock
// is open (state 8) and its children (the field) off. A lock that took its first update unsolved and
// waits for the player (state 1) is put back to state 0, to open now.
void Runtime::joba_locks(const openrac_play_status& st){
    static openrac_moby mobys[2048];
    if(!enabled_||st.level!=11||st.phase!=OPENRAC_PLAY_PLAYING||!api_->moby_list)return;
    const bool base_known=moby_base_!=0&&moby_base_loads_==st.loads&&api_->moby_slot_of;
    const int n=std::min(api_->moby_list(mobys,2048),2048);
    for(int k=0;k<n;++k){
        if(mobys[k].oclass!=0xB29||(mobys[k].flags&OPENRAC_MOBY_DEAD))continue;
        const uint32_t lock=moby_base_+static_cast<uint32_t>(mobys[k].slot)*0x100;
        const bool at_lock=base_known&&api_->moby_slot_of(lock)==mobys[k].slot;
        int uid=-1;
        if(at_lock){int16_t id;std::memcpy(&id,api_->memory+lock+0xB2,2);uid=id;}
        else if(api_->api_minor>=35&&api_->moby_uid)uid=api_->moby_uid(mobys[k].slot);
        if(uid<0)continue;
        uint8_t& nibble=api_->memory[memory_address(address("enemy_kill_count_table"))+(uid>>1)+(read32(address("current_planet"))<<10)];
        const unsigned solved=(uid&1)?(nibble>>4)&7u:nibble&7u;
        if(!solved){nibble=static_cast<uint8_t>(nibble+((uid&1)?0x10:0x01));status("ArchipelagoRAC2: Joba's Infiltrator lock "+std::to_string(uid)+" marked open");}
        if(at_lock&&api_->memory[lock+0x20]==1)api_->memory[lock+0x20]=0;
    }
}
// Item puzzles (item_puzzles, as the item randomizer's): an Electrolyzer or Infiltrator puzzle the
// player starts (Triangle at it) is won at once, by the game's own win; nothing is solved before.
// The Electrolyzer board (class 2198) plays in its state 6 and its win is state 8 (it counts itself,
// sets off its linked mobys, gives the camera and the hero back and rests in state 5). The Infiltrator
// lock's puzzle is the Infiltrator Ball (class 2856): in its state 2 it waits for the next node, and
// its win is state 5 (after 120 ticks it tells the lock, ends the Infiltrator's mode and removes
// itself; the lock opens and saves it). So a board in state 6 goes to 8, a ball in state 2 to 5.
// Raritanium Multiplier: the Raritanium counter (the word after the bolts, on the three discs; the
// "crystals" of check_hooks.cpp) risen since the last frame, in the same level, is multiplied. The
// counter is read again after a load, so a save loaded or a level changed is not multiplied, and
// spending it (Slim Cognito's ship upgrades) is left as it is. The mod gives no Raritanium itself.
void Runtime::raritanium_tick(const openrac_play_status& st){
    const int mult=std::clamp(raritanium_multiplier,1,30);
    if(mult<=1)return;
    const uint32_t at=address("current_bolts")+4;
    int32_t now=read32(at);
    if(st.loads==raritanium_loads_&&raritanium_last_>=0&&now>raritanium_last_){
        now=static_cast<int32_t>(std::min<int64_t>(raritanium_last_+int64_t(now-raritanium_last_)*mult,0x7FFFFFFF));
        write32(at,now);
    }
    raritanium_loads_=st.loads;raritanium_last_=now;
}

void Runtime::item_puzzles(const openrac_play_status& st){
    static openrac_moby mobys[2048];
    // Any phase of a level: the port tells an Electrolyzer board's play as a menu (OPENRAC_PLAY_MENU).
    if(!enabled_||!item_puzzles_on||st.level<0||!api_->moby_list)return;
    const std::string v=api_->version?api_->version:"ntsc";
    constexpr uint32_t kRam=0x2000000;
    const uint32_t table=api_->relocate_data(v=="ntsc2"?0x1B1ADCu:0x1B1B5Cu);
    if(table==0||table>kRam-4)return;
    uint32_t base;std::memcpy(&base,api_->memory+table,4);
    if(base==0||base>=kRam)return;
    const int n=std::min(api_->moby_list(mobys,2048),2048);
    for(int k=0;k<n;++k){
        const bool board=mobys[k].oclass==2198&&mobys[k].state==6,ball=mobys[k].oclass==2856&&mobys[k].state==2;
        if((!board&&!ball)||(mobys[k].flags&OPENRAC_MOBY_DEAD)||mobys[k].slot<0)continue;
        const uint32_t at=base+static_cast<uint32_t>(mobys[k].slot)*0x100;
        if(at>kRam-0x100)continue;
        int16_t oclass;std::memcpy(&oclass,api_->memory+at+0xAA,2);
        if(oclass!=mobys[k].oclass||api_->memory[at+0x20]!=mobys[k].state)continue; // not the slot's moby
        // moby_set_state(moby, won, -1): its last state, the new, the state timer, +0xBE bit 0.
        api_->memory[at+0x94]=api_->memory[at+0x20];api_->memory[at+0x20]=board?8:5;
        api_->memory[at+0x96]=0;api_->memory[at+0x97]=0;api_->memory[at+0xBE]&=static_cast<uint8_t>(~1u);
        status(board?"ArchipelagoRAC2: an Electrolyzer puzzle started: won":"ArchipelagoRAC2: an Infiltrator puzzle started: won");
    }
}
// Maktar's two bridges: each one's Electrolyzer board (spawn ids 40 and 593) solved, by its count in
// the nibble table (its spawn id / 2 + the map << 10; an odd one the high half).
bool Runtime::maktar_bridges_solved(){
    for(const int uid:{40,593}){
        const uint8_t count=api_->memory[memory_address(address("enemy_kill_count_table"))+(uid>>1)+(2<<10)];
        if(!(((uid&1)?count>>4:count)&7))return false;
    }
    return true;
}
// Maktar's taxi from the ship to the arena (class 3215, spawn id 642). The game hides it until the
// arena is reached (state 4) and removes it once mission 1 (its vars' +0x78) is done and the
// Electrolyzer is owned, as the arena gives it there, for the bridges. Received from another location,
// that took the taxi with the bridges still down. So with a bridge's puzzle unsolved the taxi that
// came has no mission (-1, as the level's other taxi), and stays; both solved, it has its own again.
void Runtime::maktar_taxi(const openrac_play_status& st){
    static openrac_moby mobys[2048];
    if(!enabled_||st.level!=2||!api_->moby_list)return;
    const std::string v=api_->version?api_->version:"ntsc";
    constexpr uint32_t kRam=0x2000000;
    const uint32_t table=api_->relocate_data(v=="ntsc2"?0x1B1ADCu:0x1B1B5Cu);
    if(table==0||table>kRam-4)return;
    uint32_t base;std::memcpy(&base,api_->memory+table,4);
    if(base==0||base>=kRam)return;
    const int n=std::min(api_->moby_list(mobys,2048),2048);
    for(int k=0;k<n;++k){
        if(mobys[k].oclass!=3215||mobys[k].state!=1||(mobys[k].flags&OPENRAC_MOBY_DEAD)||mobys[k].slot<0)continue;
        const uint32_t at=base+static_cast<uint32_t>(mobys[k].slot)*0x100;
        if(at>kRam-0x100)continue;
        int16_t oclass,uid;uint32_t vars;
        std::memcpy(&oclass,api_->memory+at+0xAA,2);std::memcpy(&uid,api_->memory+at+0xB2,2);std::memcpy(&vars,api_->memory+at+0x68,4);
        if(oclass!=3215||uid!=642||vars==0||vars>kRam-0x100)continue;
        const int32_t mission=maktar_bridges_solved()?1:-1;
        int32_t now;std::memcpy(&now,api_->memory+vars+0x78,4);
        if(now==mission)continue;
        std::memcpy(api_->memory+vars+0x78,&mission,4);
        status(mission<0?"ArchipelagoRAC2: Maktar's arena taxi stays until the bridges are solved":"ArchipelagoRAC2: Maktar's bridges solved: the arena taxi is the game's");
    }
}
// The hero on his way to come back: no health, or a state of a death that leaves him it (drowning,
// falls, sinking, burning, freezing, electricity).
bool Runtime::hero_dying(){
    openrac_pose pose{};pose.size=sizeof pose;
    if(!api_->hero_pose||api_->hero_pose(&pose)!=OPENRAC_HOOK_OK)return false;
    for(const int state:{0x67,0x74,0x78,0x79,0x7A,0x7C,0x7D,0x7F})if(pose.state==state)return true;
    return pose.health<=0;
}
// The Ship Shack buttons: pad 1's report, while a level other than the Ship Shack plays (as the last
// step saw it); the travel is asked in the next step.
void Runtime::shack_pad(uint8_t* report,int size){
    const bool allowed=enabled_&&phase_==OPENRAC_PLAY_PLAYING&&level_>=0&&level_!=24;
    if(shack_.report(report,size,allowed))shack_pending_=true;
}
// Skip Clank sections (skip_clank_sections, as the item randomizer's): the hero as Clank (his states
// 63 to 95; 97 is a scene's) on Endako or Aranos Prison, playing, is put where his section ends, by
// g_hero_position (0x189EA0), for 3 ticks, once each time he becomes Clank; the game's own end does
// the rest. Endako's (after Clank's rescue) ends on the button past the two-bot door, its scene giving
// Ratchet back (the story's byte 0x1395C0 then on: no skip). Aranos Prison's first (the cell) ends on
// the swap pad by the lift (0x1395E1 then on); its second (from that pad) on the pad at its far end.
void Runtime::clank_skip(const openrac_play_status& st){
    if(!enabled_||!skip_clank_on||(st.level!=3&&st.level!=14)||!api_->hero_pose){clank_skip_ticks_=0;return;}
    if(st.level!=clank_skip_level_){clank_skip_level_=st.level;clank_skip_ticks_=0;}
    openrac_pose pose{};pose.size=sizeof pose;
    if(api_->hero_pose(&pose)!=OPENRAC_HOOK_OK)return;
    if(pose.state<63||pose.state>95){if(pose.state!=97)clank_skip_ticks_=0;return;}
    if(clank_skip_ticks_>=3||st.phase!=OPENRAC_PLAY_PLAYING)return;
    float to[3];
    if(st.level==3){
        if(read8(0x1395C0u)!=0)return;
        to[0]=212.3f;to[1]=318.0f;to[2]=134.1f;
    }else if(read8(0x1395E1u)==0){to[0]=344.7f;to[1]=202.4f;to[2]=119.2f;}
    else{to[0]=344.8f;to[1]=296.4f;to[2]=143.3f;}
    std::memcpy(api_->memory+memory_address(0x189EA0u),to,sizeof to);
    if(clank_skip_ticks_++==0)status("ArchipelagoRAC2: Clank's section skipped");
}
// The hero onto a pad: ticks from 0 (-1 none), counted once he is Ratchet and playing; at 30, with the
// real inventory's item a or b (0 none) he stays, else he is put there for 3 ticks.
void Runtime::pad_tick(const openrac_play_status& st,int& ticks,int a,int b,const float* pad,const char* line){
    if(ticks<0||!api_->hero_pose)return;
    openrac_pose pose{};pose.size=sizeof pose;
    if(api_->hero_pose(&pose)!=OPENRAC_HOOK_OK)return;
    if(st.phase!=OPENRAC_PLAY_PLAYING||pose.state==97||(pose.state>=63&&pose.state<=95)){if(ticks<30)ticks=0;return;}
    if(ticks<30){ticks++;return;}
    if(ticks==30){
        const auto owned=[&](int id){if(!id)return false;bool own=read8(address("inventory")+id)!=0;
            for(auto& v:views_)if(v.address==address("inventory")+id)own=v.real!=0;return own;};
        if(owned(a)||owned(b)){ticks=-1;return;}
        status(line);
    }
    std::memcpy(api_->memory+memory_address(0x189EA0u),pad,3*sizeof(float));
    if(++ticks>=33)ticks=-1;
}
// Clank's part of Endako (the story's byte 0x1395C0 as Ratchet is back) gives the Heli-Pack's and the
// Thruster-Pack's locations, and the way on is over the cranes to Slim Cognito's ship and the
// teleporter by it (class 2437, at 295.79, 485.20, 135.46). A player with neither pack (2, 3), once it
// is newly done this visit, is put on that pad; its Triangle opens the one by the ship too, as the
// game has it.
void Runtime::endako_clank_end(const openrac_play_status& st){
    if(st.loads!=clank_end_loads_||st.level!=3||!enabled_){clank_end_loads_=st.loads;clank_end_done_=clank_end_ticks_=-1;}
    if(st.level!=3||!enabled_||(st.phase!=OPENRAC_PLAY_PLAYING&&st.phase!=OPENRAC_PLAY_SCENE))return;
    const int done=read8(0x1395C0u)!=0;
    if(clank_end_done_==0&&done)clank_end_ticks_=0;
    clank_end_done_=done;
    static constexpr float kPad[3]={295.79f,485.2f,135.9f};
    pad_tick(st,clank_end_ticks_,2,3,kPad,"ArchipelagoRAC2: no Heli-Pack or Thruster-Pack: put on the teleporter (Triangle to use it)");
}
// Endako's apartment: Clank's apartment gives its two locations (30, 31: the Swingshot's and the
// Grind Boots'), and the way back to the ship is the Swingshot's course to its end pad (class 2437,
// at 356.66, 184.89, 162.76), whose Triangle takes the hero to the ship. A player without the
// Swingshot (the real inventory byte, 13) once those of them that are locations are newly checked
// there (got_here_), out of the scene and playing for 30 ticks, is put on that pad, by
// g_hero_position for 3 ticks. With the Swingshot, the course is the game's.
void Runtime::endako_apartment(const openrac_play_status& st){
    // Each of the two that is a location checked here, by the game, this visit (neither: the game's own).
    const bool a=active_locations_.count(30)!=0,b=active_locations_.count(31)!=0;
    const bool done=(a||b)&&(!a||got_here_.count(30))&&(!b||got_here_.count(31));
    if(st.level!=3||!enabled_){endako_done_=done;endako_ticks_=-1;return;}
    if(done&&!endako_done_)endako_ticks_=0;
    endako_done_=done;
    static constexpr float kPad[3]={356.66f,184.89f,163.2f};
    pad_tick(st,endako_ticks_,13,0,kPad,"ArchipelagoRAC2: no Swingshot: put on the teleporter (Triangle to use it)");
}
// Maktar's arena (as the item randomizer's): the controller (class 2905) puts the player who leaves
// its challenge menu (Triangle, its states 6 and 7, the list) on the bridges' side once the Electrolyzer's challenge
// is won (the story's byte 0x31, 0x1395E9), else by the taxi; the bridges need the Electrolyzer.
// With that challenge won and no Electrolyzer, the byte reads 0 while the menu is open and can take
// a Triangle (pressed within its 60 ticks), from that press until the player is out: by the taxi. A
// Cross, Left or Right puts it back before the game reads it (the list's pick and moves read it too).
static constexpr uint32_t kArenaWon=0x1395B8u+0x31u;
int Runtime::arena_state(){
    static openrac_moby mobys[2048];
    if(!api_->moby_list)return -1;
    const int n=std::min(api_->moby_list(mobys,2048),2048);
    for(int k=0;k<n;++k)if(mobys[k].oclass==2905&&!(mobys[k].flags&OPENRAC_MOBY_DEAD))return static_cast<int>(mobys[k].state);
    return -1;
}
void Runtime::arena_release(){
    if(arena_held_>=0){if(!read8(kArenaWon))write8(kArenaWon,static_cast<uint8_t>(arena_held_));arena_held_=-1;}
}
void Runtime::arena_check(){
    if(!enabled_||level_!=2||arena_ticks_-arena_triangle_>60||arena_ticks_-arena_cross_<=60){arena_release();return;}
    const int state=arena_state();
    if(state!=6&&state!=7){
        arena_release();
        if(arena_told_!=arena_triangle_&&state>1){status("ArchipelagoRAC2: Maktar's arena: Triangle, its controller in state "+std::to_string(state));arena_told_=arena_triangle_;}
        return;
    }
    if(arena_held_>=0)return;
    const uint8_t won=read8(kArenaWon);
    bool owned=read8(address("inventory")+38)!=0;
    for(auto& v:views_)if(v.address==address("inventory")+38)owned=v.real!=0;
    if(landing_hidden_&&landing_item_==38)owned=landing_real_!=0;
    if(!won||owned)return;
    arena_held_=won;write8(kArenaWon,0);
    if(arena_told_!=arena_triangle_){status("ArchipelagoRAC2: Maktar's arena: no Electrolyzer, out by the taxi");arena_told_=arena_triangle_;}
}
void Runtime::arena_pad(const uint8_t* report,int size){
    if(size<2)return;
    const uint8_t buttons=report[1];
    if(!(buttons&0x40)&&(arena_buttons_&0x40)){arena_cross_=arena_ticks_;arena_release();}
    const bool moved=(~report[0]&0xA0&arena_moves_)!=0;
    arena_moves_=report[0];
    if(!(buttons&0x10)&&(arena_buttons_&0x10))arena_triangle_=arena_ticks_;
    arena_buttons_=buttons;
    if(moved)arena_release(); else arena_check(); // Left or Right, this tick: the list's moves
}
void Runtime::arena_restore(){++arena_ticks_;arena_check();}
bool Runtime::planet_open(int planet)const{
    if(planet==level_)return true;
    for(int i=0;i<25;++i)if(read32(address("selectable_planets")+i*4)==planet)return true;
    return false;
}
// Whether the ship's map lists the planet (its menu's list, selectable_planets).
bool Runtime::planet_listed(int planet)const{
    for(int i=0;i<25;++i)if(read32(address("selectable_planets")+i*4)==planet)return true;
    return false;
}
// The game's unlock (moby_mark_flag_and_append_to_list) appends the planet to the map's list unless
// its byte of the map (unlocked_planets) is on, and this mod keeps that byte off for a planet whose
// coordinates location is not checked (coords_hold, reward_trigger), and received coordinates list a
// planet without it: so the game's unlock of a planet already listed would list it twice. It is not
// passed on then; the byte is put on instead, as the game's unlock leaves it, where the mod is off.
void Runtime::planet_unlock(int planet){
    if(!enabled_||giving_){
        if(planet_listed(planet)){if(!enabled_)write8(address("unlocked_planets")+planet,1);return;}
        unlock_(planet);return;}
    // Level setup's automatic unlock is not a coordinate transmission.
    if(planet==level_)return;
    auto loc=planet_locations_.find(planet);if(loc!=planet_locations_.end()){check(loc->second);return;}
    if(!planet_listed(planet))unlock_(planet);
}
// The map's list with each planet once, in its order (a save whose list has one twice is mended).
void Runtime::map_unique(){
    int seen[25],n=0;bool changed=false;
    for(int i=0;i<25;++i){
        const int v=read32(address("selectable_planets")+i*4);
        if(v<=0)continue;
        if(std::find(seen,seen+n,v)!=seen+n){changed=true;continue;}
        seen[n++]=v;
    }
    if(!changed)return;
    for(int i=0;i<25;++i)write32(address("selectable_planets")+i*4,i<n?seen[i]:0);
    status("ArchipelagoRAC2: the ship's map listed a planet twice; listed once now");
}
int Runtime::platinum_count(){return enabled_?std::min(40,count(301)):platinum_();}
void Runtime::collection_progress(){
    if(!enabled_){progress_();check_nanotech();return;}
    auto base=views_.size();int n=std::min(10,count(302));
    for(int i=0;i<10;++i)view(address("nanotech_boost_table")+i,i<n?1:0);
    // Extended Weapon Progression: the held weapon's version due shows the game ungated (its flag 0;
    // the chained versions are flagged as challenge mode's), so the game plays its upgrade animation
    // and levels it up as the animation ends, as for a first playthrough's own; its flag back after.
    // One weapon at a time: the game has one animation.
    uint8_t* lifted=nullptr;uint8_t kept=0;
    for(int item:{held_upgrade(),31,45,9}){
        if(lifted||!game_upgrade(item))continue;
        const int record=read8(address("weapon_subid_table")+item);
        uint8_t* flag=api_->memory+memory_address(0x239BA0u)+record*0xE0+0x04;
        if(*flag&&record_due(item,record)){lifted=flag;kept=*flag;*flag=0;}}
    try{progress_();}catch(...){if(lifted)*lifted=kept;throw;}
    if(lifted)*lifted=kept;
    check_nanotech(); // the boosts it counted still shown
    restore_views(base);
}
void Runtime::give(int id){
    auto found=items_.find(id);if(found==items_.end())throw std::runtime_error("Unknown APRac2 item "+std::to_string(id));
    const auto& row=found->second;std::string kind=row["kind"];
    if(kind=="EquipmentData"||kind=="WeaponData"){
        int item=row["game_value"],base=item;
        if(row.contains("base_weapon_offset")&&!row["base_weapon_offset"].is_null())base=row["base_weapon_offset"];
        giving_=true;give_(base);giving_=false;
        if(base!=item&&read8(address("weapon_subid_table")+base)<item)write8(address("weapon_subid_table")+base,static_cast<uint8_t>(item));
        int ammo=row.value("max_ammo",0);if(ammo>0)write32(address("current_ammo_table")+base*4,ammo);
    }else if(kind=="CoordData"){
        int planet=row["game_value"];
        std::vector<int> planets{24};for(int i=0;i<25;++i){int v=read32(address("selectable_planets")+i*4);
            if(v>0&&v!=24&&v!=planet&&std::find(planets.begin(),planets.end(),v)==planets.end())planets.push_back(v);}
        planets.push_back(planet);if(planets.size()>25)throw std::runtime_error("Ship map exceeds capacity");
        for(int i=0;i<25;++i)write32(address("selectable_planets")+i*4,i<static_cast<int>(planets.size())?planets[i]:0);
        write8(address("highlighted_planets")+planet,10);
    }else if(id==304){
        if(count(id)<127){int64_t bolts=read32(address("current_bolts"));bolts+=std::max<int64_t>(bolts/5,10000);write32(address("current_bolts"),static_cast<int32_t>(std::min<int64_t>(bolts,0x7FFFFFFF)));}
    }else if(id==401){int n=std::min(2,count(id)+1);write8(address("weapon_subid_table")+10,n==1?0x4A:0x4B);
    }else if(id==402){wear_armor(next_armor());
    }
    // 301/302/303 are derived from the durable receipt history, never from location flags.
    // OpenRAC keeps a notice up until the mod clears it: three seconds, as the item randomizer does.
    {std::string line=row["name"].get<std::string>();
        if(id==402){ // which armor it made
            static const char* const kArmors[5]={"","Tetrafiber","Duraplate","Electrosteel","Carbonox"};
            const int worn=armor_worn();if(worn>0&&worn<=4)line+=std::string(": ")+kArmors[worn]+" Armor";
        }
        got_item(line,id);}
}
// A line at the top of the screen, for three seconds (connection_notice puts the one that stays back).
void Runtime::notice(const std::string& line){
    if(!api_->play_notice)return;
    api_->play_notice(mod_,line.c_str());
    notice_frames_=std::string(api_->version?api_->version:"ntsc")=="pal"?150:180;
}
void Runtime::add_note(const Note& note){
    for(auto& have:got_items_)
        if(have.verb==note.verb&&have.name==note.name&&have.who==note.who&&have.color==note.color){++have.count;return;}
    got_items_.push_back(note);
}
// An item given: found by this player, or received from another or (its start's) from the room.
void Runtime::got_item(const std::string& name,int id){
    const bool row=receiving_.is_object();
    const int self=identity_.is_object()?identity_.value("slot",0):0;
    const int player=row?receiving_.value("player",0):0,location=row?receiving_.value("location",0):0;
    const bool found=player==self&&location>0;
    Note note{found?"Found":"Received",name,"",item_color(id,row?receiving_.value("flags",0):0,true),1,found?location:-1,frames_};
    if(player>0&&player!=self)note.who=receiving_.value("player_name",std::string());
    add_note(note);
}
// A location checked whose item is another player's. The game's text for it ("You got ...") may come some
// ticks later, so it waits half a second for that one.
void Runtime::sent_item(int location){
    const auto it=scouts_.find(std::to_string(location));
    const int self=identity_.is_object()?identity_.value("slot",0):0;
    if(it==scouts_.end()||!it->is_object()||it->value("player",0)==self)return;
    const std::string name=it->value("item_name",std::string("an item")),who=it->value("player_name",std::string());
    add_note({"Sent",name,who,item_color(it->value("item",0),it->value("flags",0),false),1,location,frames_+30});
}
// The first notes in one line, those that say the same of the same player together ("Received RYNO II,
// Lava Gun from Friend"): as many as `most` letters hold, one at least.
std::string Runtime::note_line(std::size_t& taken,std::size_t most,bool painted)const{
    const Note& first=got_items_.front();
    const std::string end=first.who.empty()?"":(first.verb=="Sent"?" to ":" from ")+first.who;
    std::string line=first.verb+" ";
    for(taken=0;taken<got_items_.size();++taken){
        const Note& note=got_items_[taken];
        if(note.verb!=first.verb||note.who!=first.who||(taken&&note.from>frames_))break;
        const std::string next=(taken?", ":"")+(painted?note.color+note.name+"\x08":note.name)+(note.count>1?" x"+std::to_string(note.count):"");
        if(taken&&letters(line+next+end)>most)break;
        line+=next;
    }
    return line+end;
}
namespace{
// A text in lines of some 35 letters, as APRac2's messages: broken at spaces with the message box's 0x01,
// its colour begun again on the new line.
std::string box_wrap(const std::string& text){
    std::string out;char color=0;std::size_t column=0;
    for(std::size_t at=0;at<text.size();){
        std::size_t end=text.find(' ',at);if(end==std::string::npos)end=text.size();
        const std::string word=text.substr(at,end-at);
        if(column&&column+1+letters(word)>35){out+='\x01';if(color>8)out+=color;column=0;}
        else if(column){out+=' ';++column;}
        out+=word;column+=letters(word);
        for(char c:word)if(c>=8&&c<=15)color=c;
        at=end+1;
    }
    return out;
}
}
// The game's message box, of g_resident_data_base (each disc's address), or 0.
uint32_t Runtime::message_box()const{
    const std::string v=api_->version?api_->version:"ntsc";
    const uint32_t at=api_->relocate_data?api_->relocate_data(v=="pal"?0x1A8DACu:v=="ntsc2"?0x1A8D04u:0x1A8CFCu):0;
    uint32_t base=0;if(at)std::memcpy(&base,api_->memory+at,4);
    if(base<0x100000||base>0x2000000-0x40000)return 0;
    return base+0x36F28+(v=="ntsc"?0x1D6C:0x1D8C);
}
// `text` in the game's own box (value_set_entry_by_index, which asks for its text by id: text() hands it
// this one). False where this OpenRAC or disc has no such box.
bool Runtime::message_put(const std::string& text,int frames){
    if(!set_message_||!text_||!text_game_)return false;
    message_text_=text;set_message_(0x1235,frames);
    const bool shown=message_text_.empty();message_text_.clear();
    return shown;
}
// The items received, found and sent, in the game's message box, those that came together (a seed's
// starting ones) in one, the rest in the next once it is over; a message of the game's own is waited for,
// and ours comes again when it was cut short. Without the box, the line at the top.
void Runtime::show_received(int phase){
    // Its time runs in play alone, a tick once. The box has a count of its own, whose pace is not the ticks'
    // (two a tick on OpenRAC 1.42): kept from running out before that time. Gone early all the same, a level
    // loaded or a scene played over it, or another message took the box: said again, six times at most.
    const uint32_t box=message_box();
    int32_t left=0;if(box)std::memcpy(&left,api_->memory+box+0x1B8,4);
    if(!message_now_.empty()&&phase==OPENRAC_PLAY_PLAYING&&message_tick_!=frames_){
        if(message_frames_>0)--message_frames_;
        const char* now=box?reinterpret_cast<const char*>(api_->memory+box+0xA8):nullptr;
        const bool ours=now&&left>0&&std::strncmp(now,message_now_.c_str(),std::min<std::size_t>(message_now_.find('\x01'),32))==0;
        if(ours&&message_frames_>0&&left<16){left=16;std::memcpy(api_->memory+box+0x1B8,&left,4);}
        if(box?!ours:message_frames_==0){
            if(message_frames_>30&&message_again_<6){got_items_.insert(got_items_.begin(),got_shown_.begin(),got_shown_.end());++message_again_;}
            else message_again_=0;
            message_now_.clear();got_shown_.clear();message_frames_=0;
        }
    }
    message_tick_=frames_;
    got_items_.erase(std::remove_if(got_items_.begin(),got_items_.end(),[&](const Note& note){return note.location>=0&&announced_.count(note.location);}),got_items_.end());
    if(error_||got_items_.empty()||got_items_.front().from>frames_||(phase!=OPENRAC_PLAY_PLAYING&&phase!=OPENRAC_PLAY_MENU))return;
    const auto take=[&](std::size_t n){
        got_shown_.assign(got_items_.begin(),got_items_.begin()+static_cast<std::ptrdiff_t>(n));
        got_items_.erase(got_items_.begin(),got_items_.begin()+static_cast<std::ptrdiff_t>(n));
    };
    const int three=std::string(api_->version?api_->version:"ntsc")=="pal"?150:180;
    const auto time=[&](std::size_t n){return three+three/3*static_cast<int>(std::min<std::size_t>(n-1,3));}; // a second more for each, six at most
    std::size_t n=0;
    if(set_message_&&text_&&text_game_){
        if(phase!=OPENRAC_PLAY_PLAYING||left>0||!message_now_.empty())return;
        const std::string line=box_wrap(note_line(n,120,true));
        if(message_put(line,time(n))){take(n);message_now_=line;message_frames_=time(n);return;}
    }
    if(!api_->play_notice||notice_frames_>0)return;
    const std::string line=note_line(n,90,false);
    take(n);notice(line);notice_frames_=time(n);
}
// Each tick, the title's too. A new line shows at once. With no campaign on, one that keeps it from
// starting (not connected yet, refused, or the mod stopped) stays until it is over.
void Runtime::connection_notice(const json& state){
    if(!api_->play_notice)return;
    std::string line=connection_line_;bool ready=false;
    if(error_)line="Archipelago stopped: "+fault_;
    else if(state.is_object()&&state.value("connected",false)){
        ready=state.value("synced",false);
        if(ready)line="Archipelago: connected as "+slot_name;
    }else{
        const std::string why=state.is_object()&&state.value("error",json()).is_string()?state["error"].get<std::string>():"";
        line="Archipelago: "+(why.empty()?"connecting to "+server_name:why);
    }
    const bool hold=!ready&&!enabled_,held=notice_held_;notice_held_=hold;
    if(line!=connection_line_){
        if(notice_frames_>0&&message_now_.empty())got_items_.insert(got_items_.begin(),got_shown_.begin(),got_shown_.end()); // named again after it
        if(message_now_.empty())got_shown_.clear();
        connection_line_=line;notice(line);return;
    }
    const bool over=notice_frames_>0&&--notice_frames_==0;
    if(notice_frames_==0&&(over||hold!=held))api_->play_notice(mod_,hold?line.c_str():nullptr);
}
void Runtime::initialize(){
    std::fill(api_->memory+memory_address(address("inventory")),api_->memory+memory_address(address("inventory"))+56,0);
    std::fill(api_->memory+memory_address(address("secondary_inventory")),api_->memory+memory_address(address("secondary_inventory"))+56,0);
    for(int i=0;i<25;++i)write32(address("selectable_planets")+i*4,i==0?24:0);
    for(int i=0;i<8;++i)write32(address("quickselect")+i*4,0);
    write8(address("inventory")+4,1); // APRac2 always restores the Hydro-Pack/Clank support byte.
    write8(address("inventory")+10,1); // The base wrench is permanent, not a randomized receipt.
    checkpoint();
    if(level_!=24)api_->play_travel(mod_,24);
}
// challenge_bolts (Challenge Mode Bolt Rewards): the game pays an arena challenge, a hoverbike race and a spaceship
// challenge ten times its prize while its challenge mode flag (0x1A7A0A) is on, and shows that in their
// menus. The flag does more than that, so the prizes themselves are raised, while it is off.
bool Runtime::prizes_raised()const{
    return enabled_&&challenge_bolts&&read8(0x1A7A0Au)==0;
}
// The races' and ships' prizes are tables in their levels' data, on USA v1.01, PAL and USA v2.00: the
// first win's, the second's and the later ones' for each challenge, the challenges `stride` bytes apart.
// The game's values are known, so a level begun again is not raised twice, and any other table is left.
void Runtime::raise_prizes(){
    struct Table{int level;std::array<uint32_t,3> at;uint32_t stride;std::vector<std::array<int32_t,3>> prizes;};
    static const std::vector<Table> tables={
        {4,{0x2C63C8,0x2C6248,0x2C64C8},64,{{0,250,250},{2000,750,250},{3000,1000,350},{4000,1200,400},{6000,2000,750}}},
        {11,{0x2B6D48,0x2B6BC8,0x2B6E48},64,{{0,400,400},{4000,1200,400},{5000,1750,600},{6000,2000,750},{8000,2750,900}}},
        {5,{0x1B13F8,0x1B1408,0x1B1398},12,{{0,1675,550},{5500,1825,600},{6500,2150,700},{8000,2650,875}}},
        {10,{0x1B1448,0x1B1458,0x1B13E8},12,{{0,2900,900},{9000,3000,1000},{10000,3250,1100},{11000,3650,1200}}},
        {15,{0x1B15D8,0x1B15E8,0x1B1588},12,{{0,6500,2250},{25000,8250,2750},{30000,10000,3250},{35000,11750,3750}}}};
    if(!challenge_bolts||!api_->relocate_level_data)return;
    const std::string v=api_->version?api_->version:"ntsc";
    for(const auto& table:tables){
        if(table.level!=level_)continue;
        uint8_t* base=api_->memory+api_->relocate_level_data(level_,table.at[v=="pal"?1:v=="ntsc2"?2:0]);
        for(std::size_t i=0;i<table.prizes.size();++i){
            std::array<int32_t,3> now;std::memcpy(now.data(),base+i*table.stride,12);
            for(int n=0;n<3;++n)if(now[n]!=table.prizes[i][n]&&now[n]!=table.prizes[i][n]*10){
                status("ArchipelagoRAC2: Challenge Mode Bolt Rewards: this level's prizes are not the game's, and are left as they are");
                return;}
        }
        for(std::size_t i=0;i<table.prizes.size();++i){
            auto prize=table.prizes[i];
            if(prizes_raised())for(auto& bolts:prize)bolts*=10;
            std::memcpy(base+i*table.stride,prize.data(),12);
        }
    }
}
// Tabora's Mystic (class 0xE3E) buys every crystal had for 1,000 bolts each, Grelbin's (0x1313) every
// moonstone for 3,000, ten times that in challenge mode. Their updates have no hook of their own: a sale is
// the count (past the bolts on the three discs: the crystals 16 bits at 0x22, the moonstones 32 at 0x24)
// gone to 0 as the bolts rise by its price, between two frames of play, and the rest is paid then.
void Runtime::crystal_sale(const openrac_play_status& st){
    const bool here=prizes_raised()&&(st.level==8||st.level==19);
    const uint32_t at=address("current_bolts");
    const bool moon=st.level==19;
    const int crystals=moon?read32(at+0x24):static_cast<int16_t>(read8(at+0x22)|read8(at+0x23)<<8);
    int32_t bolts=read32(at);
    const int64_t price=int64_t(sale_crystals_)*(moon?3000:1000);
    if(here&&sale_crystals_>0&&crystals==0&&st.loads==sale_loads_&&int64_t(bolts)-sale_bolts_>=price){
        bolts=static_cast<int32_t>(std::min<int64_t>(bolts+price*9,0x7FFFFFFF));
        write32(at,bolts);
    }
    sale_crystals_=here&&st.phase==OPENRAC_PLAY_PLAYING?crystals:0;sale_bolts_=bolts;sale_loads_=st.loads;
}
// Their offers ("Trade %d crystals for %d bolts." on Tabora, "Trade %d Moonstones for %d bolts." on Grelbin,
// the bolts last in every language) with a 0 after the bolts; 0 for any other text.
int32_t Runtime::crystal_offer(int32_t id){
    const std::string v=api_->version?api_->version:"ntsc";
    if(id!=(level_==19?0x27E1:0x2797)-(v=="ntsc"?0:0x14AE)||(level_!=8&&level_!=19)||!prizes_raised())return 0;
    const int32_t at=text_(id);
    if(!at)return 0;
    std::string line=reinterpret_cast<const char*>(api_->memory+static_cast<uint32_t>(at));
    const std::size_t number=line.rfind("%d");
    if(number==std::string::npos)return 0;
    return text_put(line.insert(number+2,"0"));
}
void Runtime::apply_options(){
    raise_prizes();
    if(options_.value("skip_wupash_nebula",0))write8(address("wupash_complete_flag"),1);
    write8(address("easy_cutscene_skip"),1);
    for(auto& row:data_["addresses"]["cutscene_flags"]){uint32_t a=row[0];write8(a,read8(a)|row[1].get<int>());}
    uint32_t table=memory_address(0x239BA0u);
    // Each kill's reward in percent, by its count: the bolts' two tables, then the experience's
    // (g_bolt_scale_table_a..g_reward_scale_table_b, 0x1A8678: 100, 50, 40, ... in the executable).
    // APRac2's KILL_COUNT_MULT_TABLES is a disc offset; made a RAM address it is 0x1A8858, text.
    constexpr uint32_t kKillScale=0x1A8678u;
    if(options_.value("no_kill_reward_degradation",0)){
        uint32_t scale=memory_address(kKillScale);
        std::fill(api_->memory+scale,api_->memory+scale+32,100);
    }else if(options_.value("no_revisit_reward_change",0)){
        const uint8_t base[]={100,50,40,30,25,20,15,10};
        uint32_t scale=memory_address(kKillScale);
        for(int i=0;i<32;++i)api_->memory[scale+i]=base[i%8];
    }
    // An arena challenge's kill's experience is its base until its kills times two pass its cap
    // (g_reward_cap_table, the 20 shorts after the kill scale tables: SetDeathBits), then shrinks.
    // Remove Arena Rewards Degradation: a cap no count passes, so it stays the base. The base itself
    // (g_base_reward_table, the 19 shorts after the caps) is 27 or 81 in 32nds of a point, under a point
    // a kill on Maktar, and none in two of Joba's challenges. So it is raised to what the planet's own
    // enemies give: a Thugs-4-Less Brute's 143 on Maktar, a Joba Tribesman's 386 on Joba. Their bolts are a fixed amount either way. Maktar's and Joba's overlays have their
    // own copy (relocated).
    if(arena_rewards_full){
        uint32_t cap=memory_address(kKillScale+32);
        for(int i=0;i<20;++i){api_->memory[cap+2*i]=0xFF;api_->memory[cap+2*i+1]=0x7F;}
        // Maktar's 10, then Joba's 9: its three timed swarms (90 in 90 seconds, worth 36 of the others'
        // 81 in the game; the Lancer's; 100 in 100 seconds) are worth that part.
        for(int i=0;i<19;++i){const int xp=i<10?143:i==14||i>=17?172:386;
            api_->memory[cap+40+2*i]=static_cast<uint8_t>(xp);api_->memory[cap+41+2*i]=static_cast<uint8_t>(xp>>8);}
    }
    // These are relocated native addresses already; do not relocate the individual record again.
    int percentage=options_.value("weapon_xp_multiplier",100);
    double factor=1.0/(percentage*0.01);
    std::map<int,std::pair<int,int>> upgrades;
    for(auto it=data_["weapon_xp"]["0"].begin();it!=data_["weapon_xp"]["0"].end();++it)
        upgrades[std::stoi(it.key())]={static_cast<int>(it.value()[0].get<int>()*factor),it.value()[1].get<int>()};
    if(options_.value("extend_weapon_progression",0))for(auto it=data_["extended_pairs"].begin();it!=data_["extended_pairs"].end();++it){
        int tier2=std::stoi(it.key()),base=it.value()[0],tier3=it.value()[1];
        int required=static_cast<int>(0x600*factor);
        if(upgrades.count(base)&&upgrades.count(tier3)){
            required=upgrades[base].first+static_cast<int>(upgrades[tier3].first*0.5);
            upgrades[tier3].first+=required;
        }
        upgrades[tier2]={required,tier3};
    }
    for(auto& row:upgrades){
        int record=row.first,required=row.second.first,next=row.second.second;
        if(required>65535)throw std::runtime_error("Weapon XP requirement exceeds APRac2's 16-bit table");
        uint16_t xp=static_cast<uint16_t>(required);
        std::memcpy(api_->memory+table+record*0xE0+0x6C,&xp,2);api_->memory[table+record*0xE0+0x4A]=static_cast<uint8_t>(next);
    }
    percentage=options_.value("nanotech_xp_multiplier",100);
    factor=1.0/(percentage*0.01);
    for(std::size_t i=0;i<data_["nanotech_xp"].size();++i){uint16_t xp=static_cast<uint16_t>(data_["nanotech_xp"][i].get<int>()*factor);
        std::memcpy(api_->memory+table-0x310+4+4*i,&xp,2);}
}
void Runtime::vendor(int32_t hide){
    if(!enabled_){vendor_(hide);return;}
    const uint32_t root=memory_address(0x21F240u),list=root+0x140;
    auto get=[&](uint32_t a){int32_t v;std::memcpy(&v,api_->memory+a,4);return v;};
    auto put=[&](uint32_t a,int32_t v){std::memcpy(api_->memory+a,&v,4);};
    vendor_(hide);
    if(get(root+0x50)!=0)return; // Weapon vendors only; armor/mod/ship menus retain their code.
    bool megacorp=get(root+0x744)==0;
    std::string group=megacorp?"megacorp":"gadgetron";
    bool randomized=options_.value(megacorp?"randomize_megacorp_vendor":"randomize_gadgetron_vendor",0)!=0;
    using Entry=std::array<int32_t,6>;
    std::vector<Entry> ammo,weapons;
    auto read_entries=[&](bool want_ammo,std::vector<Entry>& into){
        int n=std::clamp(get(root+0x740),0,64);
        for(int i=0;i<n;++i){Entry entry;std::memcpy(entry.data(),api_->memory+list+i*0x18,0x18);
            if((entry[1]==1)==want_ammo)into.push_back(entry);}
    };
    read_entries(true,ammo);
    auto base=views_.size();
    for(auto& row:data_["vendors"][group])view(address("inventory")+row["item"].get<int>(),journal.checks.count(row["location"].get<int>())?1:0);
    vendor_(hide);read_entries(false,weapons);restore_views(base);
    if(randomized){
        std::map<int,int> game_model; // the models the game's own list gives its weapons
        for(const auto& entry:weapons)game_model[entry[0]]=entry[2];
        weapons.clear();
        for(auto& row:data_["vendors"][group]){
            int location=row["location"],item=row["item"];
            if(journal.checks.count(location)||!active_locations_.count(location))continue;
            // Only a planet the player can go to: the level loaded, or one on the ship's map (its
            // coordinates received, or a start). The game sells a weapon from the level it is first
            // sold on onwards, in the planets' order, which a seed's coordinates do not follow (on
            // Boldan, Joba's Spiderbot Glove though Joba is not on the map); its location needs
            // its planet's coordinates in the logic too.
            if(!planet_open(row["planet"].get<int>()))continue;
            // The slot weapon's own model, as the game draws it (the reward is named when bought).
            int model=game_model.count(item)?game_model[item]:0x47;
            if(!game_model.count(item))for(const auto& entry:items_)
                if(entry.second.value("kind","")=="WeaponData"&&entry.second.value("game_value",-1)==item){
                    model=entry.second.value("oclass_id",0x47);break;}
            weapons.push_back({item,0,model,0,0,0});
        }
    }
    // The items for sale, then the ammo, in one list as the game's own vendor has them (a separate
    // ammo list behind Down was easy to miss: nothing on screen told it).
    std::vector<Entry> entries=weapons;entries.insert(entries.end(),ammo.begin(),ammo.end());
    if(entries.size()>64)throw std::runtime_error("ArchipelagoRAC2 vendor list exceeds native capacity");
    for(std::size_t i=0;i<entries.size();++i)std::memcpy(api_->memory+list+i*0x18,entries[i].data(),0x18);
    put(root+0x740,static_cast<int32_t>(entries.size()));
    put(root+0x80,std::clamp(get(root+0x80),0,std::max(0,static_cast<int>(entries.size())-1)));
    vendor_planets_=open_planets();
}
uint32_t Runtime::open_planets()const{
    uint32_t mask=0;for(int p=0;p<32;++p)if(planet_open(p))mask|=1u<<p;return mask;
}
// A vendor on screen when a planet opens (its coordinates received): listed again at once, its
// slots with it, on whatever planet the player is.
void Runtime::vendor_refresh(){
    if(!vendor_||read32(0x1A8BB0)!=5)return;
    int32_t kind;std::memcpy(&kind,api_->memory+memory_address(0x21F240u)+0x50,4);
    if(kind==0&&open_planets()!=vendor_planets_)vendor(0);
}
// The player's own armor, 0 to 4: the one saved while the armor vendor's menu shows another on him.
int Runtime::armor_worn()const{
    int32_t kind;std::memcpy(&kind,api_->memory+memory_address(0x21F240u)+0x50,4);
    return read8(read32(0x1A8BB0)==5&&kind==3?0x1AD1C0u:address("current_armor_level"));
}
// The armor an Armor Upgrade (item 402) gives now: the one after his, 4 at most.
int Runtime::next_armor()const{return std::min(4,std::max(armor_worn(),count(402))+1);}
// The best armor received is worn: its protection at once, its look when the game next loads his
// textures (a level, or the armor vendor closing, which puts back the armor it opened with).
void Runtime::wear_armor(int armor){
    if(armor>4||armor<=armor_worn())return;
    int32_t kind;std::memcpy(&kind,api_->memory+memory_address(0x21F240u)+0x50,4);
    const bool menu=read32(0x1A8BB0)==5&&kind==3;
    write8(address("current_armor_level"),static_cast<uint8_t>(armor));
    if(menu)write8(0x1AD1C0u,static_cast<uint8_t>(armor));
}
int Runtime::vendor_price(){
    if(!enabled_)return price_();
    const uint32_t root=memory_address(0x21F240u);
    int cursor;std::memcpy(&cursor,api_->memory+root+0x80,4);
    int size;std::memcpy(&size,api_->memory+root+0x740,4);
    if(cursor<0||cursor>=size||size>64)return price_();
    std::array<int32_t,6> row;std::memcpy(row.data(),api_->memory+root+0x140+cursor*24,24);
    int item=row[0];
    if(row[1]!=0||row[4]!=0||row[5]!=0||!item_locations_.count(item)||!active_locations_.count(item_locations_.at(item)))return price_();
    auto base=views_.size();view(address("weapon_subid_table")+item,static_cast<uint8_t>(item));
    int result=price_();restore_views(base);return result;
}
// Extended Weapon Progression's experience bar: red while the weapon's version has experience to
// reach (its record's goal above 0), blue else, in and out of challenge mode (APRac2's rule).
void Runtime::item_colors(int32_t id,uint32_t first,uint32_t second,uint32_t tint){
    colors_(id,first,second,tint);
    if(!enabled_||!options_.value("extend_weapon_progression",0)||id<0||id>=56||!first||!second)return;
    const uint32_t table=memory_address(0x239BA0u);
    const int record=read8(address("weapon_subid_table")+id);
    int32_t on,goal;std::memcpy(&on,api_->memory+table+record*0xE0,4);std::memcpy(&goal,api_->memory+table+record*0xE0+0x6C,4);
    const bool red=on!=0&&goal>0;
    const uint32_t a=red?0x6049C1FFu:0x55F0C070u,b=red?0x60001EFFu:0x55F0C070u;
    std::memcpy(api_->memory+first,&a,4);std::memcpy(api_->memory+second,&b,4);
}
// The game's message of an upgrade, as its own level-ups show it; a RaC1 weapon's third version
// (records 0x72..0x76) its own text, 0x268C plus the record, as APRac2 has it.
void Runtime::upgrade_message(int item){
    if(!upgrade_message_)return;
    upgrade_message_(item);
    const int record=read8(address("weapon_subid_table")+item);
    if(set_message_&&record>=0x72&&record<=0x76)set_message_(0x268C+record,-1);
}
// The hero's update: his state machine lets him hover and glide with a pack on his back (any but the
// Hydro-Pack) only while the Heli-Pack is owned, so the Thruster-Pack received without it would not
// hover. While it runs, the Heli-Pack shows owned then, and is the player's again after.
void Runtime::hero_update(){
    const uint32_t heli=address("inventory")+2;
    const bool borrow=enabled_&&read8(address("inventory")+3)&&!read8(heli);
    if(borrow){thruster_worn();write8(heli,1);}
    try{hero_();}catch(...){if(borrow)write8(heli,0);throw;}
    if(borrow)write8(heli,0);
}
// Clank's pack is the hero's equipment slot 3: the menu's choice (g_menu_choice_table[3], the weapon
// in hand's table + 12) is what a level's start puts on his back, or with none the Thruster-Pack
// when g_player_stats[9] is set and the Heli-Pack else. A Thruster-Pack received without the
// Heli-Pack left him with the Heli-Pack on his back, and with it shown owned while the hero's update
// runs its own moves worked. So while the Thruster-Pack is had without the Heli-Pack, the Heli-Pack
// is his pack nowhere: not the choice, not the one the Hydro-Pack gives back (previous[3]), and worn
// now it is swapped as the game swaps it (request[3]). The pack worn is the slot's own item (+0x1338),
// not current[3]: a level begun with no pack chosen makes the slot with the Heli-Pack and leaves
// current[3] 0. The game may also take a request (current[3] the Thruster-Pack) and drop its swap while
// the slot is busy, and then ignores every request for that pack: current[3] is the pack worn again and
// the request made again. Not while the slot swaps (its mode at +0x1334 3, not 2). g_hero_state is
// clank_disabled - 0x24FC; its request[3], current[3] and previous[3] at +0x22D4, +0x22F0 and +0x230C.
void Runtime::thruster_worn(){
    constexpr int32_t kHeli=2,kThruster=3;
    const uint32_t hero=address("clank_disabled")-0x24FC,choice=address("equipped_weapon")+12;
    if(read32(choice)==kHeli)write32(choice,kThruster);
    if(read32(hero+0x230C)==kHeli)write32(hero+0x230C,kThruster);
    if(!read8(address("clank_disabled"))&&read32(hero+0x1338)==kHeli&&read32(hero+0x1334)==2&&read32(hero+0x22D4)==0){
        if(read32(hero+0x22F0)==kThruster)write32(hero+0x22F0,kHeli);
        write32(hero+0x22D4,kThruster);
    }
    write8(0x1A7A09,1); // g_player_stats[9]
}
void Runtime::progression(){
    if(!options_.value("extend_weapon_progression",0))return;
    int decoy=read32(address("current_ammo_table")+0x11*4);
    if(decoy_ammo_>=0&&decoy<decoy_ammo_)write32(address("current_weapon_xp_table")+0x11*4,read32(address("current_weapon_xp_table")+0x11*4)+0x180);
    decoy_ammo_=decoy;
    int pending=read32(address("current_weapon_xp_table")+0x31*4);
    if(pending>0){write32(address("current_weapon_xp_table")+0x31*4,0);
        if(read32(address("equipped_weapon"))==0x35)write32(address("current_weapon_xp_table")+0x35*4,read32(address("current_weapon_xp_table")+0x35*4)+pending);}
    std::set<int> weapons;
    for(const auto& entry:items_)if(entry.second["kind"]=="WeaponData"){
        const auto& row=entry.second;
        int item=row["game_value"];
        if(row.contains("base_weapon_offset")&&!row["base_weapon_offset"].is_null())item=row["base_weapon_offset"];
        weapons.insert(item);
    }
    // The held weapon's level-up the game's, with its animation (collection_progress); a RaC1
    // weapon's third version got so, its own text.
    const int held=held_upgrade();const int held_record=held>=0?read8(address("weapon_subid_table")+held):-1;
    if(held>=0&&held==held_item_&&held_record!=held_record_&&set_message_&&held_record>=0x72&&held_record<=0x76)
        set_message_(0x268C+held_record,-1);
    held_item_=held;held_record_=held_record;
    for(int item:weapons)if(item<56&&!game_upgrade(item)&&read8(address("inventory")+item))for(int step=0;step<4;++step){
        int record=read8(address("weapon_subid_table")+item);
        if(!record_due(item,record))break;
        levelup_(item);if(read8(address("weapon_subid_table")+item)==record)break;
        check_upgrade(item,record);
        upgrade_message(item);
    }
}
// Whether a weapon's version (its record) has the experience to level up to a next one.
bool Runtime::record_due(int item,int record){
    if(record<=0||record>0xFF)return false;
    const uint32_t table=memory_address(0x239BA0u);
    uint16_t threshold;std::memcpy(&threshold,api_->memory+table+record*0xE0+0x6C,2);
    uint16_t next;std::memcpy(&next,api_->memory+table+record*0xE0+0x4A,2);
    return next&&threshold>0&&read32(address("current_weapon_xp_table")+item*4)/32>=threshold;
}
// The weapon held, owned, when its version is the game's to level up with its upgrade animation
// (Hero_UpdateCollectionProgress: the held weapon waits for the hero to be ready, then plays it and
// levels up as it ends); a version flagged 3 the game never levels, and a goal past 16 bits (the game
// reads a word, the tables put its low half) the mod's. Else -1.
int Runtime::held_upgrade(){
    const int item=options_.value("extend_weapon_progression",0)?read32(address("equipped_weapon")):-1;
    return game_upgrade(item)?item:-1;
}
// The Synthenoid (31), the Shield Charger (45) and the Clank Zapper (9) play it held or not: levelled up
// by the mod too, they went two versions at once, past their orange one.
bool Runtime::game_upgrade(int item){
    if(!options_.value("extend_weapon_progression",0)||!levelup_||!progress_)return false;
    if(item<=0||item>=56||!read8(address("inventory")+item))return false;
    if(item!=31&&item!=45&&item!=9&&item!=read32(address("equipped_weapon")))return false;
    const int record=read8(address("weapon_subid_table")+item);if(record<=0)return false;
    const uint8_t* at=api_->memory+memory_address(0x239BA0u)+record*0xE0;
    int32_t goal;std::memcpy(&goal,at+0x6C,4);
    return at[0x04]!=3&&(goal>>16)==0;
}
// Whether the game may level a weapon up now. Its animation levels it up as it ends, some seconds after
// it was due: one levelled up meanwhile (put away, so by the mod) is not again.
bool Runtime::upgrade_due(int item){
    if(!enabled_||!options_.value("extend_weapon_progression",0)||item<=0||item>=56)return true;
    return record_due(item,read8(address("weapon_subid_table")+item));
}
void Runtime::deaths(const json& state,const openrac_play_status& st){
    if(!options_.value("death_link",0))return;
    bool alive=read32(address("current_nanotech"))>0;
    if(alive&&remote_death_)remote_death_=false;
    if(alive&&st.phase==OPENRAC_PLAY_PLAYING&&state.contains("death_events"))for(auto& event:state["death_events"]){
        double stamp=event.at("time");if(journal.deaths.insert(stamp).second){checkpoint();write32(address("current_nanotech"),0);remote_death_=true;alive=false;break;}
    }
    if(was_alive_&&!alive&&!remote_death_)bridge_.send(json{{"type","death"},{"identity",identity_},{"event_id",std::to_string(std::chrono::system_clock::now().time_since_epoch().count())+":"+std::to_string(++death_id_)}});
    was_alive_=alive;
}
void Runtime::receive(const json& state){
    std::vector<int> items;for(auto& row:state.at("items"))items.push_back(row.at("item"));
    journal.receive(items,[&](int id){receiving_=state.at("items").at(journal.cursor);give(id);receiving_=json();},[&](const std::string&){checkpoint();});
}
// The item the seed has on the Mutated Protopet, which the server never sends (protopet_item), once he is
// beaten: in this visit, or before in this save. Kept in the save, so it is given once.
void Runtime::protopet_gives(const json& state){
    if(protopet_looked_||!journal.protopet||!journal.extra.empty())return;
    const int item=protopet_item(state);
    if(item<0)return; // the locations are not scouted yet
    protopet_looked_=true;
    if(item==0)return;
    give(item);journal.extra.push_back(item);checkpoint();
    status("ArchipelagoRAC2: the Mutated Protopet's item, which the room does not send: "+items_.at(item)["name"].get<std::string>());
    victory();
}
void Runtime::scan(){
    for(const auto& pair:std::vector<std::pair<const char*,const char*>>{{"PLAT_BOLT_OFFSET_TO_LOCATION_ID","platinum_bolt_table"},{"NANOTECH_OFFSET_TO_LOCATION_ID","nanotech_boost_table"}})
        for(auto& row:data_["check_maps"][pair.first])if(read8(address(pair.second)+row["game_value"].get<int>())){
            const int location=row["location_id"].get<int>();
            if(!journal.checks.count(location))(std::string(pair.second)=="platinum_bolt_table"?got_bolt_:got_boost_)=location;
            check(location);
        }
    for(auto& row:data_["direct_checks"]){if(row["vendor"].get<bool>())continue;
        const int location=row["location"].get<int>();if(location==171||location==181||location==191)continue; // parts_tick
        // Barlow's first hoverbike race won (the byte before the second's win count) is its Transmission's
        // location: the scene after it did not play with Feltzin on the map already.
        if(location==251&&read8(row["address"].get<uint32_t>()-1)){const auto first=planet_locations_.find(5);if(first!=planet_locations_.end()&&!journal.checks.count(first->second))check(first->second);}
        if(read8(row["address"]))check(location);}
    if(level_==3){for(int item:{2,3,20}){
        if(read8(address("inventory")+item)){
            int apid=0;for(auto& entry:items_)if(entry.second.value("game_value",-1)==item&&entry.second["kind"]=="EquipmentData")apid=entry.first;
            if(apid&&!count(apid)){write8(address("inventory")+item,0);write8(address("secondary_inventory")+item,0);check(item_locations_.at(item));}
        }
    }}
    // Native moby state and key use the same UID/state facts as APRac2's goal detector.
    if(level_==20&&!journal.protopet){openrac_moby mobys[2048]{};for(auto& moby:mobys)moby.size=sizeof moby;
        int n=api_->moby_list(mobys,2048);for(int i=0;i<std::min(n,2048);++i)if(mobys[i].key==197&&mobys[i].state==0x11){journal.protopet=true;checkpoint();}}
    victory();
}
// The seed's victory conditions (APRac2's), all of them met: the Protopet beaten in this save, the rest
// by the items received.
void Runtime::victory(){
    if(journal.goal)return;
    std::string left;
    for(const auto& row:options_.value("victory_conditions",json::array({"Defeat the Mutated Protopet"}))){
        const std::string goal=row;bool met;
        if(goal=="Get all Platinum Bolts")met=count(301)>=40;
        else if(data_["goals"].contains(goal)){met=true;for(const auto& id:data_["goals"][goal])met=met&&count(id.get<int>())>0;}
        else met=journal.protopet;
        if(!met)left+=(left.empty()?"":", ")+goal;
    }
    if(left.empty()){journal.goal=true;checkpoint();publish();status("ArchipelagoRAC2: every victory condition is met");}
    else if(journal.protopet)status("ArchipelagoRAC2: the Mutated Protopet is beaten; still to do: "+left);
}
void Runtime::publish(){
    if(!enabled_)return;
    bridge_.send(json{{"type","checks"},{"identity",identity_},{"locations",journal.checks},
        {"received",journal.cursor},{"bolts",read32(address("current_bolts"))},
        {"platinum",std::min(40,count(301))},{"nanotech_boosts",std::min(10,count(302))},
        {"native_flags",enabled_?(1|(options_.value("free_challenge_selection",0)?2:0)|(options_.value("no_revisit_reward_change",0)?4:0)):0},{"level",level_}});
    if(journal.goal)bridge_.send(json{{"type","goal"},{"identity",identity_}});
}
// Boldan's clock tower (UpdateBoldanClock) shows the Nanotech Boost by it on an even hour of its
// own time (the console's clock, its pvars +0) and hides it on an odd one: the boost is the moby
// its pvars +0x28 indexes (class 0x11C4), its pvars +0x10 and +0x14 its hands (0xE9F, 0xEA0).
// Shown is flags (+0x34) 0x41 and 0x2 cleared and 0x1000 set, and the class's collision (its
// header +0x24, then +0x10) at +0x98. While the hour is odd, the boost not collected (state at most
// 1) is shown so, as the clock shows it on an even hour.
void Runtime::boldan_show(){
    if(!boldan_any_hour||level_!=13)return;
    const std::string v=api_->version?api_->version:"ntsc";
    constexpr uint32_t kRam=0x2000000,kSize=0x100;
    const uint32_t table=api_->relocate_data(v=="ntsc2"?0x1B1ADCu:0x1B1B5Cu);
    auto u32=[&](uint32_t a){uint32_t x;std::memcpy(&x,api_->memory+a,4);return x;};
    auto oclass=[&](uint32_t m){int16_t c;std::memcpy(&c,api_->memory+m+0xAA,2);return static_cast<int>(c);};
    auto fits=[&](uint32_t m){return m!=0&&m<=kRam-kSize;};
    if(table==0||table>kRam-12)return;
    const uint32_t first=u32(table),end=u32(table+8);
    if(!fits(first)||end<=first||end>kRam||(end-first)%kSize)return;
    const uint32_t count=(end-first)/kSize;
    for(uint32_t i=0;i<count;++i){
        const uint32_t vars=u32(first+i*kSize+0x68);
        if(vars==0||vars>kRam-0x30)continue;
        const uint32_t minute=u32(vars+0x10),hour=u32(vars+0x14),index=u32(vars+0x28);
        if(!fits(minute)||!fits(hour)||index>=count||oclass(minute)!=0xE9F||oclass(hour)!=0xEA0)continue;
        const uint32_t boost=first+index*kSize;
        if(oclass(boost)!=0x11C4)continue;
        int32_t at;std::memcpy(&at,api_->memory+vars,4);if(at>12)at-=12;
        const uint32_t class_data=u32(boost+0x24);
        if(at<0||at>12||!(at&1)||api_->memory[boost+0x20]>1||class_data==0||class_data>kRam-0x14)return;
        uint16_t flags;std::memcpy(&flags,api_->memory+boost+0x34,2);
        const uint16_t shown=static_cast<uint16_t>(((flags&0xFFBE)|0x1000)&0xFFFD);
        const uint32_t collision=u32(class_data+0x10);
        std::memcpy(api_->memory+boost+0x34,&shown,2);std::memcpy(api_->memory+boost+0x98,&collision,4);
        return;
    }
}
void Runtime::tick(){arena_restore();openrac_play_status st{};st.size=sizeof st;if(api_->play_status(&st)==0){aprac2_rm_enable(reward_models&&enabled_);checks_tick(st);step(bridge_.snapshot(),st);landing_hide(st);platinum_quick(st.level);}}
// A platinum bolt (platinum_bolt_update, class 0x46E, each level's own copy) touched plays its pickup
// scene (teleporter_start_arrival: a fade, the hero facing it with his animation 0x7B, the camera
// held) unless the short at +0xC of its vars is set: then it is checked at once, as the hero touches
// it (its sound, its "You got", the count on the screen). So, a platinum bolt whose location's item
// (scouted) is not this game's Platinum Bolt has it set, and its item comes with no scene. Its
// location: the bolt's index (the first word of its vars) plus the level's times four.
void Runtime::platinum_quick(int level){
    if(!enabled_||level<0||!api_->memory)return;
    const std::string v=api_->version?api_->version:"ntsc";
    constexpr uint32_t kRam=0x2000000,kSize=0x100,kQuick=0xC;
    auto u32=[&](uint32_t a){uint32_t x;std::memcpy(&x,api_->memory+a,4);return x;};
    const uint32_t table=api_->relocate_data(v=="ntsc2"?0x1B1ADCu:0x1B1B5Cu);
    if(table==0||table>kRam-12)return;
    const uint32_t first=u32(table),end=u32(table+8);
    if(first==0||first>kRam-kSize||end<=first||end>kRam||(end-first)%kSize)return;
    const int self=identity_.is_object()?identity_.value("slot",0):0;
    for(uint32_t m=first;m<end;m+=kSize){
        int16_t c;std::memcpy(&c,api_->memory+m+0xAA,2);
        if(c!=0x46E||api_->memory[m+0x20]>=0x7F)continue;
        const uint32_t vars=u32(m+0x68);
        if(vars==0||vars>kRam-0x10)continue;
        const int32_t index=static_cast<int32_t>(u32(vars));
        if(index<0||index>=4)continue;
        const int key=level*4+index;
        for(auto& row:data_["check_maps"]["PLAT_BOLT_OFFSET_TO_LOCATION_ID"]){
            if(row["game_value"].get<int>()!=key)continue;
            const int location=row["location_id"].get<int>();
            const auto it=scouts_.find(std::to_string(location));
            if(!location_open(location)||it==scouts_.end()||!it->is_object())break;
            if(it->value("player",0)==self&&it->value("item",0)==301)break; // this game's Platinum Bolt
            const uint16_t quick=1;std::memcpy(api_->memory+vars+kQuick,&quick,2);
            break;
        }
    }
}
// Three level starts take the hero from where the ship lands when an item given there is owned: Maktar Nebula's hint controller (func_L02_00409D78) puts him by the bridges' Electrolyzer
// puzzle in the level's first three frames, the puzzle not done; Joba's spot by the arena's way out
// (class 4478, its first update) puts him at the Infiltrator lock's gate, its spot not done (in the
// game the Cage Match's Infiltrator leaves him there); Tabora's progress controller (class 3114, its
// first update) puts him at the Canyon Glide's start with the Glider owned, its spot not done (in the
// game the Underground Mines' Glider leaves him there). Received from another location, the item took
// the player from his ship at every landing. So while the level loads, and for 30 ticks of play after,
// the item shows not owned; then it is the player's again. On Maktar, with a bridge's puzzle unsolved,
// also while he dies: the level starts again in place as he comes back, with no tick of the mod's
// before its mobys' first updates, which took him to the bridges and the arena's taxi away.
void Runtime::landing_hide(const openrac_play_status& st){
    const int from=landing_from_;landing_from_=st.level;
    // Two spots put the hero there at the level's start when an item given there is owned and the
    // story's byte for the spot is not set (the game sets it once he walks to the spot): Barlow's by
    // the inventor, the Thermanator (g_map_event_flag_a, 0x1395CA); Oozla's by the Tractor Beam's
    // seller, the Tractor Beam (0x139653). Received, the item took the player from his ship at every
    // landing. With it owned the byte is set, and he lands by his ship. (Its ownership is not hidden
    // as below: Barlow's elevator reads the Thermanator's from the second tick.)
    for(auto spot:{std::pair<int,uint32_t>{39,0x1395CAu},{46,0x139653u}})
        if(enabled_&&read8(address("inventory")+spot.first)&&!read8(spot.second))write8(spot.second,1);
    const int item=st.level==2?38:st.level==11?51:st.level==8?21:-1;
    auto release=[&]{if(!landing_hidden_)return;landing_hidden_=false;const uint32_t byte=address("inventory")+landing_item_;
        if(landing_real_>read8(byte))write8(byte,landing_real_);};
    if(!enabled_||item<0){release();return;}
    if(landing_hidden_&&landing_item_!=item)release();
    const bool dying=item==38&&!maktar_bridges_solved()&&hero_dying();
    if(dying)landing_ticks_=0;
    if(!landing_hidden_&&(dying||from!=st.level||st.loads!=landing_loads_)){
        const uint32_t byte=address("inventory")+item;
        landing_item_=item;landing_real_=read8(byte);landing_ticks_=0;
        if(landing_real_){landing_hidden_=true;write8(byte,0);
            status(std::string("ArchipelagoRAC2: ")+(item==38?"Maktar's landing: the Electrolyzer":item==51?"Joba's landing: the Infiltrator":"Tabora's landing: the Glider")+" hidden as the level starts");}
    }
    landing_loads_=st.loads;
    if(landing_hidden_&&st.phase==OPENRAC_PLAY_PLAYING&&++landing_ticks_>=30)release();
}
// The Hypnomatic Parts' bytes (hypnomatic_part1..3) are what the gadgets menu ("Hypnomatic: 1/3
// Parts") and the Hypnotist read: the parts received, the first ones on. On a part's level, while its
// location (Smolg's 171, Damosel's 181, Grelbin's 191) is active and not checked, its byte is off so
// its pickup is there, and the byte turned on there (the pickup picked up) is that location checked.
static const struct{int location,level;const char* key;}kParts[3]={
    {171,17,"hypnomatic_part1"},{181,18,"hypnomatic_part2"},{191,19,"hypnomatic_part3"}};
// The location of a place the reward models draw (reward_models.h's kinds and keys, the item
// randomizer's), -1 none: a giver's or a vendor's by its item, a platinum bolt's (level * 4 + its
// index) and a Nanotech Boost's by their bytes, Tabora's (0) and Aranos Prison's (1) wrench seller,
// the parts by kParts. Its model: this game's item's, another player's the multicoloured bolt; none
// once the location is checked or when it is not scouted.
int Runtime::reward_model(int kind,int level,int key){
    (void)level;
    if(!reward_models||!enabled_)return -1;
    auto mapped=[&](const char* map){
        for(auto& row:data_["check_maps"][map])if(row["game_value"].get<int>()==key)return row["location_id"].get<int>();
        return -1;};
    int location=-1;
    switch(kind){
        case 0:case 1:case 4:case 5:{auto it=item_locations_.find(key);if(it!=item_locations_.end())location=it->second;break;}
        case 3:location=mapped("PLAT_BOLT_OFFSET_TO_LOCATION_ID");break;
        case 8:location=mapped("NANOTECH_OFFSET_TO_LOCATION_ID");break;
        case 9:location=key==0?86:key==1?143:-1;break;
        case 10:location=key>=0&&key<3?kParts[key].location:-1;break;
        default:break;
    }
    if(location<0||!location_open(location))return -1;
    const auto it=scouts_.find(std::to_string(location));
    if(it==scouts_.end()||!it->is_object())return -1;
    const int self=identity_.is_object()?identity_.value("slot",0):0;
    if(it->value("player",0)!=self)return APRAC2_RM_OTHER_PLAYER;
    // An Armor Upgrade: the armor it would give now (the reward models' own 403 to 406).
    if(it->value("item",0)==402)return aprac2_rm_ap_item(402+next_armor());
    return aprac2_rm_ap_item(it->value("item",0));
}
void Runtime::parts_tick(const openrac_play_status& st){
    if(!enabled_){parts_level_=-1;return;}
    const bool playing=st.phase==OPENRAC_PLAY_PLAYING||st.phase==OPENRAC_PLAY_SCENE;
    const bool same=playing&&parts_playing_&&st.loads==parts_loads_&&st.level==parts_level_;
    parts_loads_=st.loads;parts_level_=st.level;parts_playing_=playing;
    auto held=[&](int k){return st.level==kParts[k].level&&active_locations_.count(kParts[k].location)
                                &&!journal.checks.count(kParts[k].location);};
    for(int k=0;k<3;++k)if(same&&held(k)&&read8(address(kParts[k].key)))check(kParts[k].location);
    const int n=std::min(3,count(303));
    for(int k=0;k<3;++k)write8(address(kParts[k].key),!held(k)&&k<n?1:0);
}
// The location a "You got ..." text of the game's is for: one checked during this load. The thing got
// is the text's words after "You got" (an article, then the name, in colour or not): a platinum bolt
// or a Nanotech Boost is the one last checked, a part this level's, an item its own location, which
// may be about to be checked: a pickup (Todano's Sheepinator) asks its "You got" before the game
// gives the item (Item_Give, which checks it), so this level's location not checked yet is it too.
int Runtime::got_location(const char* text){
    if(std::strncmp(text,"You got ",8)!=0)return -1;
    std::string what;
    for(const char* p=text+8;*p;++p)if(*p!='\x0c'&&*p!='\x08')what+=*p;
    if(!what.empty()&&what.back()=='!')what.pop_back();
    for(const char* article:{"the ","an ","a "})if(what.rfind(article,0)==0){what.erase(0,std::strlen(article));break;}
    int location=-1;
    // A platinum bolt or boost: the one on this level the game has just turned on (it asks its "You
    // got" as the pickup happens, before the tick's scan checks it), else the one last checked.
    auto now=[&](const char* map,const char* table){
        for(auto& row:data_["check_maps"][map]){const int location=row["location_id"].get<int>();
            if(read8(address(table)+row["game_value"].get<int>())&&!journal.checks.count(location)
               &&active_locations_.count(location)&&location_level(location)==level_)return location;}
        return -1;};
    // A platinum bolt's "You got" comes (and is copied into the game's message box) just before the
    // game turns the bolt's record on (platinum_bolt_update): the live platinum bolt (class 0x46E)
    // nearest the hero, its record its vars' first word (of this level's four). In a spaceship race
    // (Feltzin, Hrugis Cloud, Gorn) the ship takes it, a moby of another class with the hero nowhere by
    // it, and the level has the one: that.
    auto touched=[&]()->int{
        const bool space=level_==5||level_==10||level_==15;
        const std::string v=api_->version?api_->version:"ntsc";
        constexpr uint32_t kRam=0x2000000,kSize=0x100;
        openrac_pose pose{};pose.size=sizeof pose;
        auto u32=[&](uint32_t a){uint32_t x;std::memcpy(&x,api_->memory+a,4);return x;};
        uint32_t first=0,end=0;
        if(!space){
            if(!api_->hero_pose||api_->hero_pose(&pose)!=OPENRAC_HOOK_OK)return -1;
            const uint32_t table=api_->relocate_data(v=="ntsc2"?0x1B1ADCu:0x1B1B5Cu);
            if(table==0||table>kRam-12)return -1;
            first=u32(table);end=u32(table+8);
            if(first==0||first>kRam-kSize||end<=first||end>kRam||(end-first)%kSize)return -1;
        }
        float best=4.0f*4.0f;int key=space?level_*4:-1;
        for(uint32_t m=first;m<end;m+=kSize){
            int16_t c;std::memcpy(&c,api_->memory+m+0xAA,2);
            if(c!=0x46E||api_->memory[m+0x20]>=0x7F)continue;
            float at[3];std::memcpy(at,api_->memory+m+0x10,sizeof at);
            const float dx=at[0]-pose.position[0],dy=at[1]-pose.position[1];
            const uint32_t vars=u32(m+0x68);
            if(dx*dx+dy*dy>=best||vars==0||vars>kRam-4)continue;
            const int32_t index=static_cast<int32_t>(u32(vars));
            if(index>=0&&index<4){best=dx*dx+dy*dy;key=level_*4+index;}
        }
        if(key<0)return -1;
        for(auto& row:data_["check_maps"]["PLAT_BOLT_OFFSET_TO_LOCATION_ID"]){const int location=row["location_id"].get<int>();
            if(row["game_value"].get<int>()==key&&!read8(address("platinum_bolt_table")+key)&&!journal.checks.count(location)
               &&active_locations_.count(location))return location;}
        return -1;};
    if(what=="Platinum Bolt"){location=now("PLAT_BOLT_OFFSET_TO_LOCATION_ID","platinum_bolt_table");if(location<0)location=touched();if(location>=0)return location;location=got_bolt_;}
    else if(what=="Nanoboost"){location=now("NANOTECH_OFFSET_TO_LOCATION_ID","nanotech_boost_table");if(location>=0)return location;location=got_boost_;}
    else if(what=="Hypnomatic Part"){for(const auto& part:kParts)if(part.level==level_)location=part.location;}
    else for(const auto& entry:items_){
        const std::string kind=entry.second.value("kind","");const int game_value=entry.second.value("game_value",-1);
        if((kind!="WeaponData"&&kind!="EquipmentData")||game_value<=0)continue;
        const int32_t id=item_text_id(game_value,8);const char* name=id>0?text_of(id):nullptr;
        if(name&&what==name){auto it=item_locations_.find(game_value);if(it!=item_locations_.end())location=it->second;break;}
    }
    if(location>=0&&!got_here_.count(location)&&location_level(location)==level_&&active_locations_.count(location)
       &&!journal.checks.count(location)&&what!="Hypnomatic Part")return location; // about to be given
    return location>=0&&got_here_.count(location)?location:-1;
}
// The Thief beaten on Siberius (7), the game flies the hero to Tabora (8); Fizzwidget found on Boldan
// (13), to Aranos Prison (14): on to the Ship Shack (24) instead, the planet's coordinates received
// or not (its own load does not unlock it, planet_unlock). Only ticks in play count as the level
// before, so the landing scene is not.
void Runtime::thief_trip(const openrac_play_status& st){
    if(!enabled_||st.phase!=OPENRAC_PLAY_PLAYING)return;
    const int from=thief_from_;thief_from_=st.level;
    if((st.level==8&&from==7)||(st.level==14&&from==13))api_->play_travel(mod_,24);
}
void Runtime::step(const json& state,const openrac_play_status& st){
    connection_notice(state);show_received(st.phase);
    // The race menu's formats (cut while a race's prize line was drawn) back, as the game has them.
    if(st.level!=race_cut_level_)for(uint32_t& cut:race_cut_)cut=0;
    prize_uncut();
    arena_box_=-1;arena_words_=0;arena_win_back();
    try{
        ++frames_;if(error_)return;
        level_=st.level;phase_=st.phase;
        boldan_show();
        if(state.is_null()||!state.value("connected",false)||!state.value("synced",false)){
            // Why the room is not reached (a wrong address, a refused slot), as the client says it.
            if(state.is_object()&&state.value("error",json()).is_string()&&!state["error"].get<std::string>().empty())
                status("ArchipelagoRAC2: "+state["error"].get<std::string>());
            if(!enabled_&&st.level>=0&&st.phase==OPENRAC_PLAY_PLAYING){
                status("ArchipelagoRAC2: connect to the room and wait for its items before starting or loading a campaign");
                api_->play_travel(mod_,-1);
            }
            if(enabled_&&st.level>=0&&(st.phase==OPENRAC_PLAY_PLAYING||st.phase==OPENRAC_PLAY_MENU)){
                if(st.loads!=loads_){loads_=st.loads;apply_options();}scan();
                status("ArchipelagoRAC2: offline; collected checks retained for reconnection");
            }
            return;
        }
        if(!enabled_){ // for the level of the save loaded next (play_query)
            waiting_identity_=state.value("identity",json());
            waiting_revisit_=state.value("options",json::object()).value("no_revisit_reward_change",0)!=0;
        }
        // An unreceived Lancer or Gravity Bomb in his hand (a new game puts the Lancer there, a save
        // keeps it): the wrench instead, a level loading too. A level loads the owned weapons' models
        // only, and drawing an unowned one held stops the port ("WAD buffer lies outside game RAM").
        if(enabled_&&st.level>=0){int held=read32(address("equipped_weapon"));
            if((held==30&&!count(115))||(held==42&&!count(120)))write32(address("equipped_weapon"),10);
            if(!trigger_)coords_hold(st.level);else{terminal_hold(st.level);jamming_hold(st.level);booth_hold(st.level);silo_hold(st);}parts_tick(st);}
        if(st.level<0||st.phase==OPENRAC_PLAY_LOADING)return;
        if(!enabled_){
            options_=state.at("options");identity_=state.at("identity");
            active_locations_=state.at("active_locations").get<std::set<int>>();
            bool initializing=!journal.initialized;journal.bind(identity_,fresh_||st.level==0);enabled_=true;
            if(initializing){
                initialize();fresh_=false;
                for(const auto& event:state.value("death_events",json::array()))journal.deaths.insert(event.at("time").get<double>());
                checkpoint();
            }
            status("ArchipelagoRAC2: native rewards and save tracking active (experimental)");publish();
        }
        if(state.at("identity")!=identity_)throw std::runtime_error("ArchipelagoRAC2 server identity changed during play");
        scouts_=state.value("scouts",json::object());
        if(st.loads!=loads_){loads_=st.loads;got_here_.clear();if(journal.visited.insert(level_).second)checkpoint();apply_options();}
        if(st.phase==OPENRAC_PLAY_PLAYING||st.phase==OPENRAC_PLAY_MENU){receive(state);protopet_gives(state);show_received(st.phase);scan();progression();deaths(state,st);vendor_refresh();map_unique();
            // Original secondary inventory represents collected locations, never received ownership.
            for(const auto& item:item_locations_)write8(address("secondary_inventory")+item.first,journal.checks.count(item.second)?1:0);
            write8(address("clank_disabled"),0);write8(address("inventory")+4,1);
            write8(address("inventory")+2,count(1)?1:0);write8(address("inventory")+3,count(2)?1:0);
            write8(address("inventory")+54,count(17)?1:0);
            write8(address("inventory")+30,count(115)?1:0);write8(address("inventory")+42,count(120)?1:0);
            // Nor in the quick select while not received (the tutorial puts them there).
            for(int i=0;i<8;++i){int32_t slot=read32(address("quickselect")+i*4);
                if((slot==30&&!count(115))||(slot==42&&!count(120)))write32(address("quickselect")+i*4,0);}
        }
        joba_locks(st);item_puzzles(st);maktar_taxi(st);clank_skip(st);endako_apartment(st);endako_clank_end(st);thief_trip(st);raritanium_tick(st);crystal_sale(st);
        if(shack_pending_){shack_pending_=false;if(st.phase==OPENRAC_PLAY_PLAYING&&st.level!=24)api_->play_travel(mod_,24);}
        if(frames_%120==0)publish();
    }catch(const std::exception& e){fault(e.what());throw;}
}
}
