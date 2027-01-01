// A native host simulator: invokes the actual adapter and registered SDK replacements.
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <vector>
#include "native_data.hpp"
#include "runtime.hpp"
#include "disc.hpp"
using rac2ap::json;
static bool pal_fixture=false,ntsc2_fixture=false;
// Independent fixture offsets, checked against OpenRAC's PAL and USA v2.00 resident-data maps
// (port/game/rac2-<disc>/release/data_moves.tsv). The adapter receives raw guest memory; only the
// fake retail routines use this view.
uint32_t fixture_address(uint32_t a){
    if(pal_fixture){
        if(a>=0x133B80&&a<=0x1A7900)return a+0x80;
        if(a>=0x1A7930&&a<=0x1A7C04)return a+0x88;
        if(a>=0x1A8630&&a<=0x1A9020)return a+0xB0;
        if(a>=0x1AD1C0&&a<=0x1AD263)return a+0x100; // the armor vendor's saved armor and description ids
    }
    if(ntsc2_fixture){
        if(a>=0x1A7930&&a<=0x1A7C04)return a+0x8;
        if(a>=0x215480&&a<=0x258D20)return a-0x80;
        if(a>=0x1AD1C0&&a<=0x1AD263)return a+0x80;
    }
    return a;
}
struct FixtureMemory {
    std::vector<uint8_t> bytes=std::vector<uint8_t>(32*1024*1024);
    uint8_t* data(){return bytes.data();}
    uint8_t* at(uint32_t a){return data()+fixture_address(a);}
    uint8_t& operator[](uint32_t a){return *at(a);}
} memory;
static std::map<std::string,void*> hooks;
static std::string metadata;
static int coins_seen=-1,saved_dynamo=-1,travel=-1,grants=0;
static int kill_flag=-1;
static bool victory=false;
void require_at(bool b,int line){if(!b){std::cerr<<"native runtime assertion failed at line "<<line<<"\n";std::exit(1);}}
#define require(b) require_at((b),__LINE__)
uint32_t relocate(uint32_t a){return a;}
static std::string logged; // the log since the last clear
void log_line(openrac_mod*,int,const char* text){std::cout<<text<<"\n";logged+=text;logged+="\n";}
void original_give(int32_t id){++grants;memory[0x1A7AF8+id]=1;}
int32_t original_equip(int32_t id){return id;}
void original_unlock(int32_t){}
uint32_t flag_watched=0;int flag_seen=-1; // a weapon version's flag the game's collection update saw
void original_progress(){flag_seen=flag_watched?memory[flag_watched]:-1;coins_seen=0;for(int i=0;i<10;++i)coins_seen+=memory[0x1A7A28+i]!=0;}
int32_t original_platinum(){return 40;}
void original_serialize(uint32_t){saved_dynamo=memory[0x1A7AF8+36];}
void original_newgame(){}
void original_giver(uint32_t){}
static int trigger_saw=-1;
void original_trigger(uint32_t){trigger_saw=memory[0x1A7BC8+2];}
void original_kill(uint32_t,int32_t){kill_flag=memory[0x1A7A0A];}
void original_level(int32_t item){memory[0x139568+item]+=1;}
// The checks' hook points (check_hooks.cpp), as the game counts each.
void original_race(int32_t course){memory[0x1395B8+0x4D+course]+=1;}
void original_arena(uint32_t,int32_t){}
int32_t original_arena_prize(int32_t challenge){return 1000+challenge;}
void original_crystal(uint32_t){int32_t n;std::memcpy(&n,memory.at(0x1A79F8+4),4);++n;std::memcpy(memory.at(0x1A79F8+4),&n,4);}
void original_mod_buy(uint32_t){memory[0x1A79F8+0x88+12]|=1u<<2;}
void original_ship_buy(uint32_t,uint32_t){int32_t n;std::memcpy(&n,memory.at(0x1A79F8+4),4);n-=5;std::memcpy(memory.at(0x1A79F8+4),&n,4);}
int32_t original_mega(int32_t item){memory[0x139568+item]+=2;return 1;}
static int heli_seen=-1;
void original_hero(){heli_seen=memory[0x1A7AF8+2];}
void original_colors(int32_t,uint32_t first,uint32_t second,uint32_t){
    const uint32_t purple=0x60664088u;std::memcpy(memory.at(first),&purple,4);std::memcpy(memory.at(second),&purple,4);
}
static int message_item=-1,message_text=-1;
void game_message(int32_t item){message_item=item;}
static bool box_on=false;static int box_left=0;static std::string box_text;static uint32_t box_at=0;
void game_set_message(int32_t text,int32_t frames);
static std::string disc_version="ntsc";
// The game's texts (Text_ById): a weapon record's name 0x1000 + its item ("Item<n>"), a seller's
// prompt, the spaceship menus' reward line; the port's eight slots for a mod's texts.
constexpr uint32_t kTextBase=0x2E0000,kTextSlots=0x2F0000;constexpr int kPrompt=0x27A0;
static int text_ring=0;
int32_t original_text(int32_t id){
    uint8_t* raw=memory.data();
    if(id>=0x7F10&&id<0x7F18)return static_cast<int32_t>(kTextSlots+(id-0x7F10)*96);
    char text[128];
    // Feltzin's first challenge's description: longer than a slot, as Hrugis Cloud's is.
    if(id==0x2FDB||id==0xEFF||id==0x2E71)std::snprintf(text,sizeof text,"Story%0*d",110,0);
    else if(id==(disc_version=="ntsc"?0x2797:0x12E9))std::snprintf(text,sizeof text,"Trade %%d crystals for %%d bolts.");
    else if(id==(disc_version=="ntsc"?0x27E1:0x1333))std::snprintf(text,sizeof text,"Trade %%d \x0cMoonstones\x08 for %%d bolts.");
    else if(id==0x2FDF)std::snprintf(text,sizeof text,"Race"); // Feltzin's race's description (NTSC)
    else if(id>=0x1000&&id<0x1000+56)std::snprintf(text,sizeof text,"Item%d",id-0x1000);
    else if(id==kPrompt)std::snprintf(text,sizeof text,"Buy the Item39 for %%d bolts?");
    else if(id==0x3000)std::snprintf(text,sizeof text,"Win the Item38"); // an arena challenge's title
    else if(id==0x27BB||id==0x130D)std::snprintf(text,sizeof text,"\x12 Buy \x0cItem8\x08 for %%d bolts"); // Shady's prompt
    else if(id==0x3100)std::snprintf(text,sizeof text,"Wrench Upgrade"); // the wrench upgrade's help
    else if(id==0x3101)std::snprintf(text,sizeof text,"Your wrench has been upgraded!");
    else if(id==0x3102)std::snprintf(text,sizeof text,"Your wrench now does more damage!");
    else if(id==0x27B0||id==0x1302)std::snprintf(text,sizeof text,"Sabotage the Thugs-4-Less Jamming Array"); // Maktar's portal
    else if(id==0x27ED||id==0x133F)std::snprintf(text,sizeof text,"Defeat the Thug Mothership above Damosel with Giant Clank"); // longer still
    else if(id==0x27CF||id==0x1321)std::snprintf(text,sizeof text,"\x12 Buy transmission for %%d bolts."); // Notak's worker bots
    else if(id==0x27CE||id==0x1320)std::snprintf(text,sizeof text,"You need %%d bolts for the transmission.");
    else if(id==0x129F)std::snprintf(text,sizeof text,"You got the \x0cItem5\x08!"); // the Mothership beaten
    else if(id>=0xAAD&&id<=0xAB0)std::snprintf(text,sizeof text,"Armor%d",id-0xAAC); // the armors' names
    else if(id>=0x129B&&id<=0x129E)std::snprintf(text,sizeof text,"You got the \x0c" "Armor%d\x08!",id-0x129A); // one bought
    else if(id==0x124B)std::snprintf(text,sizeof text,"You got a \x0cPlatinum Bolt\x08!");
    else if(id==0x27D6||id==0x1328)std::snprintf(text,sizeof text,"\x12 Buy Captain Qwark action figure for %%d bolts."); // the plumber
    else if(id==0x27D5||id==0x1327)std::snprintf(text,sizeof text,"You need %%d bolts for \x01 the Captain Qwark action figure.");
    else if(id==0x27DE||id==0x1330)std::snprintf(text,sizeof text,"You need 16 \x0cMoonstones\x08 for the \x0cHypnomatic\x08 part."); // the Mystic
    else if(id==0x27DF||id==0x1331)std::snprintf(text,sizeof text,"\x12 Trade 16 \x0cMoonstones\x08 for \x0cHypnomatic\x08 part.");
    else if(id==0x27D8||id==0x132A)std::snprintf(text,sizeof text,"\x12 Buy telescreen transmission for %%d bolts"); // Smolg's seller
    else if(id==0x27D7||id==0x1329)std::snprintf(text,sizeof text,"You need %%d bolts for telescreen transmission");
    else if(id==0x27D9||id==0x132B)std::snprintf(text,sizeof text,"You need %%d more \x0cItem55\x08 parts.");
    // The arenas' "You have earned" screens: the Electrolyzer (Maktar), the Gravity Boots, the Infiltrator.
    else if(id==0x2F46||id==0xE6B||id==0x2DDC)std::snprintf(text,sizeof text,"You have earned the \x0cItem38\x08");
    else if(id==0x2F96||id==0xEBB||id==0x2E2C)std::snprintf(text,sizeof text,"You have earned the \x0cItem19\x08");
    else if(id==0x2F97||id==0xEBC||id==0x2E2D)std::snprintf(text,sizeof text,"You have earned the \x0cItem51\x08");
    else if(id==0x2FE0||id==0xF04||id==0x2E76)std::snprintf(text,sizeof text,"Reward: %%d bolts");
    else std::snprintf(text,sizeof text,"T%X",static_cast<unsigned>(id));
    const uint32_t at=kTextBase+(text_ring++%16)*128;
    std::snprintf(reinterpret_cast<char*>(raw+at),128,"%s",text);
    return static_cast<int32_t>(at);
}
uint32_t relocate_level(int,uint32_t a){return a;}
std::string text_at(int32_t at){return at>0?std::string(reinterpret_cast<const char*>(memory.data()+at)):"";}
static std::string prompt_seen;
void prompt_giver(uint32_t){prompt_seen=text_at(((int32_t(*)(int32_t))hooks.at("Text_ById"))(kPrompt));}
void* function_named(const char* name){
    const std::string n=name;
    const char* message=disc_version=="pal"?"FUN_00288E20":disc_version=="ntsc2"?"FUN_00288F30":"func_00288508";
    const char* set=disc_version=="pal"?"FUN_002B1588":disc_version=="ntsc2"?"FUN_002B1880":"func_002B0A18";
    if(n=="func_00288FB8"||n=="func_002898E8"||n=="func_002899F8")return (void*)original_text;
    return n==message?(void*)game_message:n==set?(void*)game_set_message:nullptr;
}
int32_t original_extras(){return 0;}
int32_t original_price(){return memory[0x139568+22]*100;}
void original_vendor(int32_t){
    const uint32_t root=0x21F240,list=root+0x140;int32_t n=0;
    for(int item:{22,26}){
        int32_t entry[6]={item,memory[0x1A7AF8+item]?1:0,0xCDB,0,0,0};
        std::memcpy(memory.at(list+n++*24),entry,24);
    }
    std::memcpy(memory.at(root+0x740),&n,4);
}
// An OpenRAC without the reward trigger's hook point: asking for it fails the mod, as OpenRAC does.
static bool trigger_missing=false,hook_refused=false;
void* hook_entry(const char* name,const char*){
    return trigger_missing&&std::string(name)=="Moby_ItemRewardTrigger_Update"?nullptr:(void*)hook_entry;
}
int hook(openrac_mod*,const char* name,const char*,void* fn,void** original){
    if(trigger_missing&&std::string(name)=="Moby_ItemRewardTrigger_Update"){hook_refused=true;return OPENRAC_HOOK_UNKNOWN;}
    hooks[name]=fn;std::string n=name;
    if(n=="Item_Give")*original=(void*)original_give;
    else if(n=="Item_Equip")*original=(void*)original_equip;
    else if(n=="Planet_Unlock")*original=(void*)original_unlock;
    else if(n=="Hero_UpdateCollectionProgress")*original=(void*)original_progress;
    else if(n=="PlatinumBolts_CountTotal")*original=(void*)original_platinum;
    else if(n=="Save_Serialize")*original=(void*)original_serialize;
    else if(n=="Save_NewGame")*original=(void*)original_newgame;
    else if(n=="Moby_CountKill")*original=(void*)original_kill;
    else if(n=="Vendor_BuildList")*original=(void*)original_vendor;
    else if(n=="Vendor_Price")*original=(void*)original_price;
    else if(n=="Weapon_LevelUp")*original=(void*)original_level;
    else if(n=="Race_Win")*original=(void*)original_race;
    else if(n=="Arena_MaktarWin"||n=="Arena_JobaWin")*original=(void*)original_arena;
    else if(n=="Arena_Prize")*original=(void*)original_arena_prize;
    else if(n=="Moby_CrystalPickup_Update")*original=(void*)original_crystal;
    else if(n=="ModVendor_Buy")*original=(void*)original_mod_buy;
    else if(n=="ShipVendor_Buy")*original=(void*)original_ship_buy;
    else if(n=="Item_Upgrade")*original=(void*)original_mega;
    else if(n=="Item_Colors")*original=(void*)original_colors;
    else if(n=="Hero_Update")*original=(void*)original_hero;
    else if(n=="Text_ById")*original=(void*)original_text;
    else if(n=="Menu_Extras")*original=(void*)original_extras;
    else if(n=="Moby_ItemRewardTrigger_Update")*original=(void*)original_trigger;
    else *original=(void*)original_giver;
    return 0;
}
int frame_callback(openrac_mod*,openrac_frame_fn,void*){return 0;}
openrac_play_query_fn registered_query=nullptr;
void* query_user=nullptr;
int query_callback(openrac_mod*,uint32_t kinds,openrac_play_query_fn fn,void* user){
    require(kinds==OPENRAC_PLAY_QUERY_ALL);registered_query=fn;query_user=user;return 0;
}
int decision(uint32_t kind,int original,int alternate,int index=0){
    openrac_play_query query{sizeof query,kind,24,0,index,original,alternate,original};
    require(registered_query);registered_query(query_user,&query);return query.value;
}

uint32_t save_get(openrac_mod*,void* out,uint32_t size){if(out&&size>=metadata.size())std::memcpy(out,metadata.data(),metadata.size());return static_cast<uint32_t>(metadata.size());}
int save_set(openrac_mod*,const void* bytes,uint32_t size){metadata.assign(static_cast<const char*>(bytes),size);return 0;}
int go(openrac_mod*,int level){travel=level;return 0;}
// Joba's Infiltrator lock (class 0xB29) in this slot while lock_listed; its state is its byte at +0x20.
constexpr uint32_t kLockSlot=12;
static bool lock_listed=false;
bool taxis_listed=false; // Maktar's arena taxi (slot 5) and the level's other (slot 6) at 0x600000
bool puzzles_listed=false; // an Electrolyzer board (slot 5) and an Infiltrator ball (slot 6) at 0x600000
int mobys(openrac_moby* out,int){
    if(taxis_listed){
        for(int k=0;k<2;++k){out[k]=openrac_moby{};out[k].size=sizeof out[k];out[k].slot=5+k;out[k].key=5+k;
            out[k].oclass=3215;out[k].state=memory[0x600000+(5+k)*0x100+0x20];}
        return 2;}
    if(puzzles_listed){
        const int classes[2]={2198,2856};
        for(int k=0;k<2;++k){out[k]=openrac_moby{};out[k].size=sizeof out[k];out[k].slot=5+k;out[k].key=5+k;
            out[k].oclass=classes[k];out[k].state=memory[0x600000+(5+k)*0x100+0x20];}
        return 2;}
    if(lock_listed){out[0]=openrac_moby{};out[0].size=sizeof out[0];out[0].slot=kLockSlot;out[0].key=kLockSlot;
        out[0].oclass=0xB29;out[0].state=memory[0x2C0000+kLockSlot*0x100+0x20];return 1;}
    if(!victory)return 0;out[0].key=197;out[0].state=0x11;return 1;}
void npc_pickup(uint32_t){
    require(memory[0x1A7AF8+36]==0); // Received elsewhere does not consume this location.
    ((void(*)(int32_t))hooks.at("Item_Give"))(36);
    ((void(*)(uint32_t))hooks.at("Save_Serialize"))(0);
}
void grindboots_set(uint32_t){memory[0x1A7AF8+20]=1;} // Clank's apartment writes the Grindboots' owned byte itself
void clank_rescue(uint32_t){memory[0x1A7AF8+2]=1;memory[0x1A7AF8+3]=1;((void(*)(uint32_t))hooks["Save_Serialize"])(0);}
// Barlow's inventor (UpdateBarlowItemVendor), as the game has it: at its first update the elevator up
// when the Thermanator shows owned, and the inventor deleted (moby_mark_spawned: state 0xFD), else
// for sale; a purchase gives the Thermanator when it is not owned, then raises the elevator all the
// same and deletes the inventor.
constexpr uint32_t kMobys=0x2C0000,kInventor=kMobys+5*0x100,kElevator=kMobys+9*0x100,kElevatorVars=0x2D0000;
static bool buy=false;
// As OpenRAC has it: no slot for a moby the game deleted (state 0x80 and up).
int moby_slot(openrac_gaddr a){return a>=kMobys&&a<kMobys+0x10000&&memory[a+0x20]<0x80?static_cast<int>((a-kMobys)/0x100):-1;}
void inventor(uint32_t moby){
    uint8_t* raw=memory.data();
    auto raise=[&]{raw[kElevator+0x20]=2;raw[kElevator+0xBC]=1;int32_t z=0;std::memcpy(raw+kElevatorVars+0x9C,&z,4);};
    if(raw[moby+0x20]==0){if(memory[0x1A7AF8+39]){raise();raw[moby+0x20]=0xFD;}else raw[moby+0x20]=2;}
    else if(raw[moby+0x20]==2&&buy){buy=false;if(!memory[0x1A7AF8+39])((void(*)(int32_t))hooks.at("Item_Give"))(39);raise();raw[moby+0x20]=0xFD;}
}
void wrench_pickup(uint32_t){memory[0x139568+10]=0x4A;((void(*)(uint32_t))hooks["Save_Serialize"])(0);}
int word(uint32_t addr){int32_t v;std::memcpy(&v,memory.at(addr),4);return v;}
int half(uint32_t addr){uint16_t v;std::memcpy(&v,memory.at(addr),2);return v;}
int bolts(){int32_t n;std::memcpy(&n,memory.at(0x1A79F8),4);return n;}
static float hero_at[3]={0,0,0}; // hero_pose's position
static int hero_health=15;
static int hero_state=0;          // and state (63 to 95: Clank)
int hero(openrac_pose* out){for(int k=0;k<3;++k)out->position[k]=hero_at[k];out->health=hero_health;out->state=hero_state;return OPENRAC_HOOK_OK;}
#ifdef OPENRAC_UI_LIST
// The Item Log's page (OpenRAC 1.43): its callback, flags and Specials label, and its rows as set.
static openrac_ui_fn log_fn=nullptr;static uint32_t log_flags=0;static std::string log_label;
static std::vector<std::pair<std::string,std::string>> log_rows;
int ui_page(openrac_mod*,uint32_t flags,openrac_ui_fn fn,void*){log_fn=fn;log_flags=flags;return 0;}
int ui_specials(openrac_mod*,const char* label,int page){log_label=label;return page==0?OPENRAC_HOOK_OK:OPENRAC_HOOK_UNKNOWN;}
int ui_set(openrac_mod*,int,const openrac_ui_content* c){
    log_rows.clear();
    for(uint32_t k=0;k<c->item_count;++k)log_rows.push_back({c->items[k].label,c->items[k].choice_count?c->items[k].choices[0]:""});
    return OPENRAC_HOOK_OK;
}
// The log's value for `place` as it shows it, when it comes up; "?" when it is not there.
std::string log_row(const std::string& place){
    const openrac_ui_event show{sizeof show,OPENRAC_UI_SHOW,-1,0,0,0};log_fn(nullptr,0,&show);
    for(const auto& row:log_rows)if(row.first==place)return row.second;
    return "?";
}
#endif
std::string notice_text; // what play_notice shows now
int show_notice(openrac_mod*,const char* text){notice_text=text?text:"";return 0;}
// The game's message box: it asks for its text by id, keeps it with each 0x01 a 0, and how long it stays.
void game_set_message(int32_t text,int32_t frames){
    message_text=text;if(!box_on)return;
    box_text=reinterpret_cast<const char*>(memory.data()+((int32_t(*)(int32_t))hooks.at("Text_ById"))(text));
    box_left=frames;std::string kept=box_text.substr(0,254);for(char& c:kept)if(c==1)c=0;
    std::memcpy(memory.data()+box_at+0xA8,kept.c_str(),kept.size()+1);std::memcpy(memory.data()+box_at+0x1B8,&frames,4);
}
int main(int argc,char** argv){
    pal_fixture=argc>1&&std::string(argv[1])=="--pal";
    ntsc2_fixture=argc>1&&std::string(argv[1])=="--ntsc2";
    openrac_api api{};api.size=sizeof api;api.api_major=1;api.api_minor=40;api.memory=memory.data();
    api.game="rac2";api.version=pal_fixture?"pal":ntsc2_fixture?"ntsc2":"ntsc";
    api.relocate_data=relocate;api.log=log_line;api.hook=hook;api.on_frame=frame_callback;api.on_save_data=frame_callback;
    api.on_play_query=query_callback;api.save_data_get=save_get;api.save_data_set=save_set;api.play_travel=go;api.moby_list=mobys;api.hero_pose=hero;
    api.hook_entry=hook_entry;api.play_notice=show_notice;
    disc_version=api.version;api.function=function_named;api.moby_slot_of=moby_slot;api.relocate_level_data=relocate_level;
    {   // Without the reward trigger's hook point the mod loads, and does not ask for it.
        trigger_missing=true;rac2ap::Bridge b;rac2ap::Runtime old(&api,nullptr,b);old.install();
        require(!hook_refused&&!hooks.count("Moby_ItemRewardTrigger_Update"));
        trigger_missing=false;hooks.clear();
    }
    {   // Show what locations give off: Text_ById is taken for the Mystics' offer alone.
        rac2ap::Bridge b;rac2ap::Runtime quiet(&api,nullptr,b);quiet.show_rewards=false;quiet.install();
        require(hooks.count("Text_ById"));hooks.clear();
    }
#ifdef OPENRAC_UI_LIST
    api.api_minor=43;api.ui_page=ui_page;api.ui_specials_item=ui_specials;api.ui_set=ui_set;
#endif
    rac2ap::Bridge bridge;rac2ap::Runtime game(&api,nullptr,bridge);game.install();
#ifdef OPENRAC_UI_LIST
    require(log_label=="Item Log"&&log_flags==OPENRAC_UI_LIST&&log_fn); // the Specials page's item, a list
#endif
    require(decision(OPENRAC_PLAY_QUERY_CHALLENGE_AVAILABLE,0,1)==0); // Unbound campaigns keep retail decisions.
    if(!pal_fixture&&!ntsc2_fixture){ // the checks not in the pool yet: each only says in the log what it saw
        auto set=[](uint32_t a,int32_t v){std::memcpy(memory.at(a),&v,4);};
        auto saw=[](const char* text){return logged.find(text)!=std::string::npos;};
        logged.clear();set(0x1A79F0,4);memory[0x1395B8+0x4E]=0;
        ((void(*)(int32_t))hooks["Race_Win"])(1);
        require(saw("check seen (not in the pool yet): Barlow hoverbike race 2 won (1 wins)"));
        ((void(*)(uint32_t,int32_t))hooks["Arena_MaktarWin"])(0,3);((void(*)(uint32_t,int32_t))hooks["Arena_JobaWin"])(0,10);
        require(saw("Megacorp Games (Maktar) challenge 4 won")&&saw("Joba arena challenge 11 won"));
        set(0x1A79F0,19);set(0x1A79F8+4,2);((void(*)(uint32_t))hooks["Moby_CrystalPickup_Update"])(0);
        require(saw("a moon crystal picked up (3 now)"));
        memory[0x1A79F8+0x88+12]=0;((void(*)(uint32_t))hooks["ModVendor_Buy"])(0);
        require(saw("Slim Cognito's weapon mod 2 for weapon 12 bought"));
        set(0x1A79F8+4,12);((void(*)(uint32_t,uint32_t))hooks["ShipVendor_Buy"])(0,0);
        require(saw("Slim Cognito's ship upgrade bought (5 crystals)"));
        const uint8_t record=memory[0x139568+22];memory[0x139568+22]=7;
        ((void(*)(int32_t))hooks["Weapon_LevelUp"])(22);require(saw("weapon 22 upgraded (its record 7 to 8)"));
        require(((int32_t(*)(int32_t))hooks["Item_Upgrade"])(22)==1&&saw("weapon 22 upgraded (its record 8 to 10)"));
        memory[0x139568+22]=record;
        const int32_t health=[]{int32_t v;std::memcpy(&v,memory.at(0x1A79F8+8),4);return v;}();
        set(0x1A79F8+8,4+3);((void(*)())hooks["Hero_UpdateCollectionProgress"])();require(!saw("nanotech level"));
        set(0x1A79F8+8,4+4);((void(*)())hooks["Hero_UpdateCollectionProgress"])();require(saw("nanotech level 4 reached"));
        set(0x1A79F8+8,health);set(0x1A79F0,0);set(0x1A79F8+4,0);memory[0x1A79F8+0x88+12]=0;memory[0x1395B8+0x4E]=0;
    }
    {   // The room's line at the top of the screen, from the title on.
        const auto kept=metadata;const int went=travel;
        const int frames=pal_fixture?150:180;rac2ap::Bridge b;rac2ap::Runtime g(&api,nullptr,b);
        g.server_name="room.example:38281";g.slot_name="Tester";
        openrac_play_status at{};at.size=sizeof at;at.level=-1;at.phase=OPENRAC_PLAY_FRONT_END;
        const auto steps=[&](const json& s,int n){for(int i=0;i<n;++i)g.step(s,at);};
        const json up={{"connected",true},{"synced",true}},waiting={{"connected",true},{"synced",false}};
        const json refused={{"connected",false},{"synced",false},{"error","Connection refused: no slot"}};
        notice_text.clear();
        steps(json(),1);require(notice_text=="Archipelago: connecting to room.example:38281");
        steps(json(),3*frames);require(notice_text=="Archipelago: connecting to room.example:38281"); // stays
        steps(waiting,3);require(notice_text=="Archipelago: connecting to room.example:38281");
        steps(up,1);require(notice_text=="Archipelago: connected as Tester");
        steps(up,frames-1);require(!notice_text.empty());steps(up,1);require(notice_text.empty()); // three seconds
        steps(refused,1);require(notice_text=="Archipelago: Connection refused: no slot");
        steps(refused,3*frames);require(notice_text=="Archipelago: Connection refused: no slot");
        travel=0;at.level=0;at.phase=OPENRAC_PLAY_PLAYING;steps(refused,1); // a campaign started all the same
        require(travel==-1&&notice_text=="Archipelago: Connection refused: no slot");
        at.level=-1;at.phase=OPENRAC_PLAY_FRONT_END;
        steps(up,1);require(notice_text=="Archipelago: connected as Tester");
        g.fault("This save belongs to a different seed");steps(up,2*frames);
        require(notice_text=="Archipelago stopped: This save belongs to a different seed");
        notice_text.clear();metadata=kept;travel=went;
    }
    json identity={{"seed","seed"},{"team",0},{"slot",1}};
    json options={{"skip_wupash_nebula",1},{"nanotech_xp_multiplier",600},{"weapon_xp_multiplier",30},
                  {"extend_weapon_progression",1},{"death_link",1},
                  {"enable_bolt_multiplier",1},{"no_kill_reward_degradation",1},{"no_revisit_reward_change",1},
                  {"free_challenge_selection",1},{"glitch_logic_difficulty",3},{"extra_arena_challenge_locations",1},
                  {"randomize_megacorp_vendor",1},{"randomize_gadgetron_vendor",1},
                  {"victory_conditions",{"Defeat the Mutated Protopet"}}};
    const json active_locations={10,11,12,13,14,20,21,22,120,130,32,33,31,40,41,50,51,54,55,61,70,86,90,91,101,110,111,121,141,143,151,172,180,181,182,191,300,301,261,212};
    const bool default_options=argc>2&&std::string(argv[2])=="--default-options";
    if(default_options){options["free_challenge_selection"]=0;options["no_revisit_reward_change"]=0;}
    game.arena_rewards_full=game.challenge_bolts=!default_options;
    json state={{"connected",true},{"synced",true},{"active_locations",active_locations},{"identity",identity},{"options",options},
                {"items",json::array({{{"item",10}},{{"item",304}},{{"item",301}},{{"item",302}},{{"item",303}},{{"item",401}}})}};
    openrac_play_status status{};status.size=sizeof status;status.level=24;status.phase=OPENRAC_PLAY_PLAYING;status.loads=1;
    // An unbound save loaded (not on Aranos) is refused, not bound.
    memory[0x1A7360+3]=0x26;game.changed_save();
    status.level=6;bool refused=false;try{game.step(state,status);}catch(const std::exception&){refused=true;}
    require(refused&&!game.active());
    // New Game's own save (the game writes it as the tutorial starts), loaded: unbound, its clock
    // buffer stamped, on Aranos, it binds.
    game.changed_save();
    status.level=0;game.step(state,status);require(game.active());status.level=24;require(memory[0x1A7AF8+36]==1);require(bolts()==10000);
    {   // Challenge Mode Bolt Rewards: the races' and ships' prize tables ten times the game's, once however
        // often the level begins, and the game's in challenge mode (its own ten times); without the option, or
        // with anything else there, left alone.
        struct Prizes{int level;uint32_t at[3],stride;std::vector<std::vector<int32_t>> rows;};
        const std::vector<Prizes> all={
            {4,{0x2C63C8,0x2C6248,0x2C64C8},64,{{0,250,250},{2000,750,250},{3000,1000,350},{4000,1200,400},{6000,2000,750}}},
            {5,{0x1B13F8,0x1B1408,0x1B1398},12,{{0,1675,550},{5500,1825,600},{6500,2150,700},{8000,2650,875}}},
            {10,{0x1B1448,0x1B1458,0x1B13E8},12,{{0,2900,900},{9000,3000,1000},{10000,3250,1100},{11000,3650,1200}}},
            {11,{0x2B6D48,0x2B6BC8,0x2B6E48},64,{{0,400,400},{4000,1200,400},{5000,1750,600},{6000,2000,750},{8000,2750,900}}},
            {15,{0x1B15D8,0x1B15E8,0x1B1588},12,{{0,6500,2250},{25000,8250,2750},{30000,10000,3250},{35000,11750,3750}}}};
        const int level_was=status.level;
        for(const auto& t:all){
            uint8_t* base=memory.data()+t.at[disc_version=="pal"?1:disc_version=="ntsc2"?2:0];
            const std::vector<uint8_t> keep(base,base+t.stride*t.rows.size());
            const auto cell=[&](std::size_t i,int n){int32_t x;std::memcpy(&x,base+i*t.stride+4*n,4);return x;};
            for(std::size_t i=0;i<t.rows.size();++i)std::memcpy(base+i*t.stride,t.rows[i].data(),12);
            for(int pass=0;pass<3;++pass){
                memory[0x1A7A0A]=pass==2;status.level=t.level;++status.loads;game.step(state,status);
                for(std::size_t i=0;i<t.rows.size();++i)for(int n=0;n<3;++n)
                    require(cell(i,n)==t.rows[i][n]*(default_options||pass==2?1:10));
            }
            memory[0x1A7A0A]=0;const int32_t other=123;std::memcpy(base+4,&other,4);
            ++status.loads;game.step(state,status);require(cell(0,1)==123&&cell(1,0)==t.rows[1][0]);
            std::copy(keep.begin(),keep.end(),base);
        }
        require(((int32_t(*)(int32_t))hooks.at("Arena_Prize"))(2)==(default_options?1002:10020));
        // Tabora's and Grelbin's Mystics: a sale (the count to 0, its 1,000 or 3,000 bolts each paid) is paid ten
        // times and offered at that; not a trade, a load, another level, or challenge mode's own.
        const int32_t bolts_was=bolts();const int times=default_options?1:10;
        const auto put=[](int32_t v){std::memcpy(memory.at(0x1A79F8),&v,4);};
        uint32_t count=0;
        const auto sale=[&](int before,int after,int level,int load,int32_t paid,int32_t want){
            memory[count]=static_cast<uint8_t>(before);put(500);status.level=level;++status.loads;game.step(state,status);
            const int32_t from=bolts();memory[count]=static_cast<uint8_t>(after);put(from+paid);status.loads+=load;
            game.step(state,status);require(bolts()==from+want);game.step(state,status);require(bolts()==from+want);};
        const auto offer=[&]{return text_at(((int32_t(*)(int32_t))hooks.at("Text_ById"))((status.level==19?0x27E1:0x2797)-(disc_version=="ntsc"?0:0x14AE)));};
        for(int level:{8,19}){
            const int each=level==19?3000:1000;const uint32_t other=0x1A79F8+(level==19?0x22:0x24);
            count=0x1A79F8+(level==19?0x24:0x22);
            const std::string line=level==19?"Trade %d \x0cMoonstones\x08 for %d":"Trade %d crystals for %d";
            memory[other]=9; // the other planet's, which stay
            sale(7,0,level,0,7*each,7*each*times);sale(7,0,level,0,7*each+20,7*each+20+7*each*(times-1));
            sale(16,0,level,0,0,0);sale(20,4,level,0,20,20);sale(7,0,level,1,7*each,7*each);sale(7,0,1,0,7*each,7*each);
            memory[0x1A7A0A]=1;sale(7,0,level,0,70*each,70*each);require(offer()==line+" bolts.");
            memory[0x1A7A0A]=0;
            for(bool show:{false,true}){game.show_rewards=show;
                require(offer()==line+(default_options?" bolts.":"0 bolts."));}
            require(memory[other]==9);memory[other]=0;
        }
        put(bolts_was);
        status.level=level_was;++status.loads;game.step(state,status);
    }
    if(default_options){
        // Extra Arena Challenge Locations alone: the arenas' (index 0), not the races' or ships'.
        require(decision(OPENRAC_PLAY_QUERY_CHALLENGE_AVAILABLE,0,1,0)==1);
        require(decision(OPENRAC_PLAY_QUERY_CHALLENGE_AVAILABLE,0,1,1)==0&&decision(OPENRAC_PLAY_QUERY_CHALLENGE_AVAILABLE,0,1,2)==0);
        require(decision(OPENRAC_PLAY_QUERY_CHALLENGE_AVAILABLE,1,1)==1);
        require(decision(OPENRAC_PLAY_QUERY_REVISIT_BOLTS,50,500)==50);
        require(decision(OPENRAC_PLAY_QUERY_REVISIT_XP,10,100)==10);
        game.changed_save();status.level=-1;game.step(state,status);require(!game.active());
        require(decision(OPENRAC_PLAY_QUERY_REVISIT_XP,10,100)==10); // off for the save's own level too
        return 0;
    }
    require(memory[0x1A7B30+36]==0); // Received ownership must not mark its physical pickup.
    require(memory[0x1A7AF8+10]==1&&game.item_equip(10)==10);
    require(half(0x239BA0+22*0xE0+0x6C)==1333&&half(0x239BA0-0x310+4)==30);
    require(game.journal.cursor==6);game.step(state,status);require(bolts()==10000);
    // The tutorial's Lancer and Gravity Bomb, not received: refused, and taken back if set directly.
    game.item_give(30);require(memory[0x1A7AF8+30]==0);
    memory[0x1A7AF8+42]=1;memory[0x1A73B8+4]=42;game.step(state,status);require(memory[0x1A7AF8+42]==0);
    require(word(0x1A73B8+4)==0); // and out of the quick select
    int32_t lancer=30;std::memcpy(memory.at(0x1A7398),&lancer,4);status.phase=OPENRAC_PLAY_LOADING;
    game.step(state,status);require(word(0x1A7398)==10); // the wrench in hand, while loading too
    status.phase=OPENRAC_PLAY_PLAYING;
    // Oozla's store scene (Oozla's own copy of the reward trigger, class 3950) deletes itself when
    // Maktar is on the map: on Oozla, location 11 not checked, Maktar's byte is off as Oozla loads and
    // for 30 ticks of play, then the player's.
    memory[0x1A7BC8+2]=1;status.level=1;status.loads+=1;game.step(state,status);require(memory[0x1A7BC8+2]==0);
    for(int t=0;t<30;++t)game.step(state,status);
    memory[0x1A7BC8+2]=1;game.step(state,status);require(memory[0x1A7BC8+2]==1);
    trigger_saw=-1;((void(*)(uint32_t))hooks.at("Moby_ItemRewardTrigger_Update"))(0);
    require(trigger_saw==0&&memory[0x1A7BC8+2]==1);
    {   // Dobbo's Facility Terminal, no reward trigger, is done at its first update with Hrugis Cloud on
        // the map. Location 91 not checked: by the ship, the map is left be; in the terminal's room
        // (the teleporter taken), Hrugis Cloud's byte is off and the terminal done put back to state 0;
        // out of the room, or on another level, left be (Hrugis Cloud's coordinates not received).
        const uint32_t table=disc_version=="ntsc2"?0x1B1ADC:0x1B1B5C,first=0x600000,terminal=first+0x100;
        uint8_t keep[12];std::memcpy(keep,memory.at(table),12);
        auto put=[&](uint32_t a,uint32_t v){std::memcpy(memory.at(a),&v,4);};
        put(table,first);put(table+8,first+2*0x100);
        const int16_t terminal_class=3600;const float terminal_at[3]={315.6f,595.2f,393.9f};
        std::memcpy(memory.at(terminal+0xAA),&terminal_class,2);std::memcpy(memory.at(terminal+0x10),terminal_at,12);
        memory[terminal+0x20]=9; // done at the load
        auto at=[&](float x,float y,float z){hero_at[0]=x;hero_at[1]=y;hero_at[2]=z;};
        memory[0x1A7BC8+10]=1;at(474,252,409.2f);status.level=9;game.step(state,status);
        require(!game.journal.checks.count(91)&&memory[0x1A7BC8+10]==1&&memory[terminal+0x20]==9);
        at(316,586,394.2f);game.step(state,status); // the teleporter taken
        require(memory[0x1A7BC8+10]==0&&memory[terminal+0x20]==0);
        memory[terminal+0x20]=1;game.step(state,status);require(memory[0x1A7BC8+10]==0&&memory[terminal+0x20]==1);
        memory[0x1A7BC8+10]=1;at(474,252,409.2f);game.step(state,status);require(memory[0x1A7BC8+10]==1); // back
        at(316,586,394.2f);game.step(state,status);require(memory[0x1A7BC8+10]==0);
        memory[0x1A7BC8+10]=1;status.level=24;game.step(state,status);require(memory[0x1A7BC8+10]==1); // the Ship Shack
        memory[0x1A7BC8+10]=0;
        std::memcpy(memory.at(table),keep,12);std::memset(memory.at(first),0,0x200);at(0,0,0);
    }
    {   // The Jamming Array's end is no reward trigger, and did not play with Barlow on the map:
        // location 22 not checked, Barlow is off the map on the Jamming Array only; checked, left be.
        require(!game.journal.checks.count(22));
        memory[0x1A7BC8+4]=1;status.level=2;game.step(state,status);require(memory[0x1A7BC8+4]==1);
        status.level=26;game.step(state,status);require(memory[0x1A7BC8+4]==0);
        game.journal.checks.insert(22);
        memory[0x1A7BC8+4]=1;game.step(state,status);require(memory[0x1A7BC8+4]==1);
        game.journal.checks.erase(22);memory[0x1A7BC8+4]=0;
    }
    {   // Siberius with Tabora on the map is as after the Thief: the truck's back door to him is shut.
        // Location 70 not checked, Tabora is off the map on Siberius only; checked, left be.
        require(!game.journal.checks.count(70));
        memory[0x1A7BC8+8]=1;status.level=8;game.step(state,status);require(memory[0x1A7BC8+8]==1);
        status.level=7;game.step(state,status);require(memory[0x1A7BC8+8]==0);
        game.journal.checks.insert(70);
        memory[0x1A7BC8+8]=1;game.step(state,status);require(memory[0x1A7BC8+8]==1);
        game.journal.checks.erase(70);memory[0x1A7BC8+8]=0;
    }
    {   // Maktar's Photo Booth, no reward trigger, waits with Endako off the map only: location 21 not
        // checked, Endako is off the map by the booth only; checked, left be.
        const uint32_t table=disc_version=="ntsc2"?0x1B1ADC:0x1B1B5C,first=0x600000,booth=first+0x100;
        uint8_t keep[12];std::memcpy(keep,memory.at(table),12);
        auto put=[&](uint32_t a,uint32_t v){std::memcpy(memory.at(a),&v,4);};
        put(table,first);put(table+8,first+2*0x100);
        const int16_t booth_class=3153;const float booth_at[3]={510,432,110};
        std::memcpy(memory.at(booth+0xAA),&booth_class,2);std::memcpy(memory.at(booth+0x10),booth_at,12);memory[booth+0x20]=1;
        auto at=[&](float x,float y,float z){hero_at[0]=x;hero_at[1]=y;hero_at[2]=z;};
        require(!game.journal.checks.count(21));
        memory[0x1A7BC8+3]=1;at(100,100,50);status.level=2;game.step(state,status);require(memory[0x1A7BC8+3]==1); // by the ship
        at(515,430,110);game.step(state,status);require(memory[0x1A7BC8+3]==0); // in the booth
        game.journal.checks.insert(21);memory[0x1A7BC8+3]=1;game.step(state,status);require(memory[0x1A7BC8+3]==1);
        game.journal.checks.erase(21);memory[0x1A7BC8+3]=0;
        // Todano's Rocket Silo, its own reward trigger, deletes itself at its first update with Boldan on
        // the map: location 120 not checked, Boldan is off the map as Todano loads and for 30 ticks.
        require(!game.journal.checks.count(120));
        memory[0x1A7BC8+13]=1;status.level=12;status.loads=500;game.step(state,status);require(memory[0x1A7BC8+13]==0);
        for(int t=0;t<29;++t){game.step(state,status);require(memory[0x1A7BC8+13]==0);}
        game.step(state,status);memory[0x1A7BC8+13]=1;game.step(state,status);require(memory[0x1A7BC8+13]==1); // over
        status.loads=501;game.step(state,status);require(memory[0x1A7BC8+13]==0); // landed again
        game.journal.checks.insert(120);memory[0x1A7BC8+13]=1;status.loads=502;game.step(state,status);require(memory[0x1A7BC8+13]==1);
        game.journal.checks.erase(120);memory[0x1A7BC8+13]=0;status.loads=1;
        // Boldan's scene at Fizzwidget, the path's end, is its own copy too, with Aranos Prison (14):
        // location 130 not checked, it is off the map as Boldan loads and for 30 ticks; checked, left be.
        memory[0x1A7BC8+14]=1;status.level=13;status.loads=600;game.step(state,status);require(memory[0x1A7BC8+14]==0);
        for(int t=0;t<29;++t){game.step(state,status);require(memory[0x1A7BC8+14]==0);}
        game.step(state,status);memory[0x1A7BC8+14]=1;game.step(state,status);require(memory[0x1A7BC8+14]==1); // over
        game.journal.checks.insert(130);status.loads=601;game.step(state,status);require(memory[0x1A7BC8+14]==1);
        game.journal.checks.erase(130);memory[0x1A7BC8+14]=0;status.loads=1;
        // Barlow's first hoverbike race: its scene's trigger is a copy too (Feltzin, 5, off the map as
        // Barlow loads); the race won (its win count) checks location 41 without the scene.
        require(!game.journal.checks.count(41));
        memory[0x1A7BC8+5]=1;status.level=4;status.loads=700;game.step(state,status);
        require(memory[0x1A7BC8+5]==0&&!game.journal.checks.count(41));
        memory[0x1395B8+0x4D]=1;game.step(state,status);require(game.journal.checks.count(41)&&!game.journal.checks.count(251));
        memory[0x1A7BC8+5]=1;status.loads=701;game.step(state,status);require(memory[0x1A7BC8+5]==1);
        memory[0x1395B8+0x4D]=0;game.journal.checks.erase(41);memory[0x1A7BC8+5]=0;status.loads=1;
        std::memcpy(memory.at(table),keep,12);std::memset(memory.at(first),0,0x200);at(0,0,0);
    }
    status.level=24;game.step(state,status);
    require(((int(*)())hooks["PlatinumBolts_CountTotal"])()==1);
    memory[0x1A7A28+4]=1;memory[0x1A7A28+5]=1;
    ((void(*)())hooks["Hero_UpdateCollectionProgress"])();require(coins_seen==1);
    require(memory[0x1A7A28+4]==1&&memory[0x1A7A28+5]==1);
    game.giver(npc_pickup,0,{36});require(game.journal.checks.count(10));require(saved_dynamo==1);
    require(memory[0x1A7B30+36]==1);
    require(memory[0x1A7AF8+36]==1);
    // Clank's apartment (Moby_SwingshotArea_Update): taken, and its Grindboots a check, not the player's.
    require(hooks.count("Moby_SwingshotArea_Update"));
    game.giver(grindboots_set,0,{13,20});require(game.journal.checks.count(31)&&memory[0x1A7AF8+20]==0);
    game.journal.checks.erase(31);
    game.giver(clank_rescue,0,{2,3});require(game.journal.checks.count(32)&&game.journal.checks.count(33));
    require(memory[0x1A7AF8+2]==0&&memory[0x1A7AF8+3]==0);
    game.journal.checks.erase(32);game.journal.checks.erase(33);
    game.giver(clank_rescue,0,{},false,6); // Prison restores are not Endako pickups, even across a save.
    require(!game.journal.checks.count(32)&&!game.journal.checks.count(33));
    memory[0x139568+10]=0x4B;game.giver(wrench_pickup,0,{},false,2);
    require(game.journal.checks.count(86)&&memory[0x139568+10]==0x4B);
    require(memory[0x1A7B51]==0&&memory[0x1A7B52]==0&&memory[0x1A7B53]==0&&memory[0x1A7B58]==0);
    require(decision(OPENRAC_PLAY_QUERY_CHALLENGE_AVAILABLE,0,1)==1);
    require(decision(OPENRAC_PLAY_QUERY_ITEM_RESPAWN,1,0)==0);
    require(decision(OPENRAC_PLAY_QUERY_REVISIT_BOLTS,50,500)==500);
    require(decision(OPENRAC_PLAY_QUERY_REVISIT_XP,10,100)==100);
    // An enemy only there on revisits has no first visit's reward: it keeps its own.
    require(decision(OPENRAC_PLAY_QUERY_REVISIT_BOLTS,36,0)==36&&decision(OPENRAC_PLAY_QUERY_REVISIT_XP,47,0)==47);
    require(decision(OPENRAC_PLAY_QUERY_MENU_TEXT,0x2DC0,pal_fixture?0x1114:0x3202)==(pal_fixture?0x1114:0x3202));
    require(decision(OPENRAC_PLAY_QUERY_MENU_DATA,0,0x234500)==0x234500);
    require(decision(OPENRAC_PLAY_QUERY_MENU_TEXT,0x2DC0,0x3202,2)==0x2DC0);
    require(decision(OPENRAC_PLAY_QUERY_HERO_OVERRIDE,1,0,50)==0);
    memory[0x1A7AF8+50]=1;require(decision(OPENRAC_PLAY_QUERY_HERO_OVERRIDE,0,0,50)==0);
    memory[0x1A7B30+50]=1;require(decision(OPENRAC_PLAY_QUERY_HERO_OVERRIDE,0,0,50)==1);
    memory[0x1A7AF8+50]=0;memory[0x1A7B30+50]=0;
    require(decision(OPENRAC_PLAY_QUERY_MENU_ACTION,1,0)==0&&travel==24);

    game.count_kill(0,0);require(kill_flag==1&&memory[0x1A7A0A]==0);
    for(int i=0;i<32;++i)require(memory[0x1A8678+i]==100); // the kill scale tables
    // Remove Arena Rewards Degradation: the arenas' experience caps (the 20 shorts after them), none
    // a challenge's kills pass; without it, the game's.
    for(int i=0;i<20;++i)require(default_options?memory[0x1A8698+2*i]==0&&memory[0x1A8698+2*i+1]==0
                                               :memory[0x1A8698+2*i]==0xFF&&memory[0x1A8698+2*i+1]==0x7F);
    // Their base with it: the planet's other enemies' experience; the short after (an arena kill's bolts) is left alone.
    for(int i=0;i<20;++i)require(memory[0x1A86C0+2*i]+256*memory[0x1A86C1+2*i]==(default_options||i==19?0:i<10?143:i==14||i>=17?172:386));
    for(int i=0;i<32;++i)require(memory[0x1A8858+i]==0);   // not APRac2's disc offset made RAM
    // Barlow's elevator: up while the Thermanator is the player's, down while it is not, though the
    // inventor's location was checked. The level's moby array from the disc's moby table (as in the
    // game), then from the inventor's slot; a moby deleted before the elevator's slot in both.
    for(int with_table=1;with_table>=0;--with_table){
        uint8_t* raw=memory.data();
        const uint32_t table=relocate(ntsc2_fixture?0x1B1ADCu:0x1B1B5Cu);uint8_t keep[12];std::memcpy(keep,raw+table,12);
        if(with_table){const uint32_t first=kMobys,end=kMobys+16*0x100;std::memcpy(raw+table,&first,4);std::memcpy(raw+table+8,&end,4);}
        else std::memset(raw+table,0,12);
        raw[kMobys+2*0x100+0x20]=0xFD;
        int32_t vars=0x2D1000,slot=9,seven=7;std::memcpy(raw+kInventor+0x68,&vars,4);std::memcpy(raw+vars+0x124,&slot,4);
        int32_t evars=kElevatorVars;std::memcpy(raw+kElevator+0x68,&evars,4);int16_t uid=101;std::memcpy(raw+kElevator+0xB2,&uid,2);
        // Its resting state is 2 already: its +0x9C (and its group's trigger) what holds it down.
        auto down=[&]{raw[kElevator+0x20]=2;raw[kElevator+0xBC]=0;std::memcpy(raw+kElevatorVars+0x9C,&seven,4);raw[kInventor+0x20]=0;};
        auto is_down=[&]{int32_t x;std::memcpy(&x,raw+kElevatorVars+0x9C,4);return raw[kElevator+0x20]==2&&raw[kElevator+0xBC]==0&&x==7;};
        auto is_up=[&]{return word(kElevatorVars+0x9C)==0;};
        memory[0x1A7AF8+39]=0;down();
        game.giver(inventor,kInventor,{39},false,10);require(is_down()&&raw[kInventor+0x20]==2); // for sale
        buy=true;game.giver(inventor,kInventor,{39},false,10);
        require(game.journal.checks.count(40)&&memory[0x1A7AF8+39]==0&&is_down()); // bought: still down
        down();game.giver(inventor,kInventor,{39},false,10);require(raw[kInventor+0x20]==0xFD&&is_down()); // a level start
        memory[0x1A7AF8+39]=1;down();game.giver(inventor,kInventor,{39},false,10);require(is_up()); // received: up
        game.journal.checks.erase(40);down();game.giver(inventor,kInventor,{39},false,10);
        require(is_up()); // received, the location not checked: up too
        memory[0x1A7AF8+39]=0;game.journal.checks.erase(40);
        raw[kMobys+2*0x100+0x20]=0;std::memcpy(raw+table,keep,12);
    }
    {   // Oozla's Dynamo pickup: the scene that lets Ratchet move again plays though the Dynamo is owned
        // (the hint controller's +0x3C 0 as the item is given); not before that, nor by another moby.
        uint8_t* raw=memory.data();const uint32_t me=kMobys+5*0x100,controller=kMobys+9*0x100,pvars=0x2D1000,cvars=0x2D0000;
        const auto put=[&](uint32_t a,uint32_t v){std::memcpy(raw+a,&v,4);};
        const auto oclass=[&](int16_t c){std::memcpy(raw+controller+0xAA,&c,2);};
        void(*nothing)(uint32_t)=[](uint32_t){};
        const auto scene=[&](uint8_t state){put(cvars+0x3C,1);raw[me+0x20]=state;game.giver(nothing,me,{36},false,11);return word(cvars+0x3C)==0;};
        put(me+0x68,pvars);put(pvars+0xC,9);put(controller+0x68,cvars);oclass(3107);
        require(!scene(1)&&scene(2)); // waiting for him; got
        oclass(500);require(!scene(2)); // not the controller
        oclass(3107);put(pvars+0xC,0xFFFFFFFFu);require(!scene(2)); // none named
        raw[me+0x20]=0;oclass(0);
    }
    {   // Boldan Nanotech at any hour: on, the boost the clock hides on an odd hour shown again on
        // Boldan; off (the default), the game's own. A moby array of four: the clock, its hands, the boost.
        uint8_t* raw=memory.data();
        const uint32_t table=disc_version=="ntsc2"?0x1B1ADC:0x1B1B5C,first=0x600000,vars=0x610000,boost=first+3*0x100;
        uint8_t keep[12];std::memcpy(keep,raw+table,12);
        auto put=[&](uint32_t a,uint32_t v){std::memcpy(raw+a,&v,4);};
        put(table,first);put(table+8,first+4*0x100);put(first+0x68,vars);
        const int16_t classes[4]={0x0E9E,0x0E9F,0x0EA0,0x11C4};
        for(int k=0;k<4;++k)std::memcpy(raw+first+k*0x100+0xAA,&classes[k],2);
        put(vars+0x10,first+0x100);put(vars+0x14,first+0x200);put(vars+0x28,3);put(boost+0x24,0x620000);put(0x620010,0x630000);
        const int level=status.level;
        for(int on=0;on<2;++on){
            game.boldan_any_hour=on!=0;
            for(auto c:{std::pair<int,int>{13,3},{13,4},{13,15},{12,3}}){
                put(vars,static_cast<uint32_t>(c.second));raw[boost+0x20]=1;const uint16_t hidden=0x43;std::memcpy(raw+boost+0x34,&hidden,2);put(boost+0x98,0);
                status.level=c.first;game.step(state,status);
                uint16_t flags;std::memcpy(&flags,raw+boost+0x34,2);
                const bool shown=on&&c.first==13&&(c.second&1);
                require(flags==(shown?0x1000:0x43)&&word(boost+0x98)==(shown?0x630000:0));
            }
            put(vars,3);raw[boost+0x20]=2;status.level=13;game.step(state,status); // collected: left alone
            uint16_t flags;std::memcpy(&flags,raw+boost+0x34,2);require(flags==0x43);
        }
        game.boldan_any_hour=false;status.level=level;game.step(state,status);std::memcpy(raw+table,keep,12);
    }
    {   // Maktar's, Joba's and Tabora's landings: the item (the Electrolyzer, the Infiltrator, the Glider) hidden while
        // the level loads and for 30 ticks of play after, then the player's again; elsewhere, none.
        uint8_t* raw=memory.data();const uint32_t inventory=rac2ap::disc_address(disc_version,0x1A7AF8u);
        openrac_play_status s=status;s.phase=OPENRAC_PLAY_PLAYING;uint32_t loads=900;
        for(auto c:{std::pair<int,int>{2,38},{11,51},{8,21}}){
            const uint8_t kept=raw[inventory+c.second];
            auto at=[&](int level,uint32_t l){s.level=level;s.loads=l;game.landing_hide(s);};
            raw[inventory+c.second]=1;at(6,loads++);require(raw[inventory+c.second]==1);
            const uint32_t landing=loads++;at(c.first,landing);require(raw[inventory+c.second]==0);
            for(int t=1;t<30;++t)at(c.first,landing);
            require(raw[inventory+c.second]==1);
            raw[inventory+c.second]=0;at(6,loads++);at(c.first,loads++);  // not owned: nothing given
            for(int t=0;t<40;++t)at(c.first,loads-1);
            require(raw[inventory+c.second]==0);
            raw[inventory+c.second]=1;at(6,loads++);at(c.first,loads++);require(raw[inventory+c.second]==0);
            at(6,loads++);require(raw[inventory+c.second]==1);            // leaving mid-hide gives it back
            raw[inventory+c.second]=kept;
        }
        // A death on Maktar with a bridge unsolved: hidden until 30 ticks after he is back. Not with
        // both solved, nor on Joba.
        const uint32_t nibbles=rac2ap::disc_address(disc_version,0x19B4A8u)+(2<<10),first=nibbles+20,second=nibbles+296;
        const uint8_t kept_first=raw[first],kept_second=raw[second];
        for(int c=0;c<4;++c){
            const int level=c==3?11:2,item=c==3?51:38;const uint32_t landing=loads++;const uint8_t kept=raw[inventory+item];
            const auto at=[&]{s.level=level;s.loads=landing;game.landing_hide(s);};
            raw[first]=c==2?0x01:0;raw[second]=c==2?0x10:0;raw[inventory+item]=1;
            for(int t=0;t<40;++t)at();
            require(raw[inventory+item]==1);
            hero_state=c==1?0x74:0;hero_health=c==1?15:0; // a fall keeps his health
            for(int t=0;t<50;++t){at();require(raw[inventory+item]==(c>=2));}
            hero_state=0;hero_health=15;at();require(raw[inventory+item]==(c>=2));
            for(int t=1;t<30;++t)at();
            require(raw[inventory+item]==1);raw[inventory+item]=kept;
        }
        raw[first]=kept_first;raw[second]=kept_second;
        // Barlow's spot by the inventor and Oozla's by the Tractor Beam's seller: with the item owned its
        // story byte (0x1395CA, 0x139653) set, so the hero lands by his ship; not owned, the game's. The
        // item not hidden.
        for(auto c:{std::tuple<int,int,uint32_t>{4,39,0x1395CAu},{1,46,0x139653u}}){
            const int level=std::get<0>(c),item=std::get<1>(c);
            const uint32_t spot=rac2ap::disc_address(disc_version,std::get<2>(c));const uint8_t kept=raw[inventory+item];
            raw[spot]=0;raw[inventory+item]=0;
            s.level=level;s.loads=loads++;game.landing_hide(s);require(raw[spot]==0);
            raw[inventory+item]=1;s.level=6;s.loads=loads++;game.landing_hide(s);require(raw[spot]==1);
            raw[spot]=0;s.level=level;s.loads=loads++;game.landing_hide(s);require(raw[spot]==1&&raw[inventory+item]==1);
            raw[spot]=0;raw[inventory+item]=kept;
        }
    }
    {   // Joba's Infiltrator locks: marked solved in their nibble (an odd spawn id's the high half), and a
        // lock waiting for the player (state 1) put back to its first update, to open; elsewhere, none.
        uint8_t* raw=memory.data();
        const uint32_t lock=kMobys+kLockSlot*0x100;int16_t uid=77;std::memcpy(raw+lock+0xB2,&uid,2);
        const uint32_t planet=rac2ap::disc_address(disc_version,0x1A79F0u);int32_t joba=11,kept_planet;std::memcpy(&kept_planet,raw+planet,4);std::memcpy(raw+planet,&joba,4);
        const uint32_t nibble=rac2ap::disc_address(disc_version,0x19B4A8u)+(77>>1)+(11<<10);
        lock_listed=true;raw[nibble]=0x05;raw[lock+0x20]=1;
        status.level=6;game.step(state,status);require(raw[nibble]==0x05&&raw[lock+0x20]==1); // elsewhere
        status.level=11;game.step(state,status);
        game.giver([](uint32_t){},kMobys+3*0x100,{}); // a giver's update this load: the mobys' array
        game.step(state,status);require(raw[nibble]==0x15&&raw[lock+0x20]==0);
        raw[lock+0x20]=8;game.step(state,status);require(raw[nibble]==0x15&&raw[lock+0x20]==8); // open: left so
        raw[nibble]=0x05;raw[lock+0x20]=4;game.step(state,status);
        require(raw[nibble]==0x15&&raw[lock+0x20]==4); // mid-puzzle: solved, not put back
        lock_listed=false;raw[nibble]=0;std::memset(raw+lock,0,0x100);std::memcpy(raw+planet,&kept_planet,4);
        status.level=24;game.step(state,status);
    }
    {   // The Thief beaten, the game flies to Tabora: on to the Ship Shack, once; from elsewhere, left so.
        status.level=7;game.step(state,status);travel=-1;
        status.level=8;game.step(state,status);require(travel==24);
        travel=-1;game.step(state,status);require(travel==-1);
        status.level=24;game.step(state,status);status.level=8;game.step(state,status);require(travel==-1);
        // Fizzwidget found, the game flies to Aranos Prison: on to the Ship Shack too.
        status.level=13;game.step(state,status);travel=-1;
        status.level=14;game.step(state,status);require(travel==24);
        status.level=24;game.step(state,status);
    }
    {   // The part bytes: the parts received (one here), the first ones on; on Damosel its byte off while
        // its location is not checked, and turned on there that location checked.
        uint8_t* raw=memory.data();
        const uint32_t part1=rac2ap::disc_address(disc_version,0x13963Cu),part2=part1+2,part3=part1+5;
        status.level=24;game.step(state,status);require(raw[part1]==1&&raw[part2]==0&&raw[part3]==0);
        status.level=18;game.step(state,status);game.step(state,status);require(raw[part1]==1&&raw[part2]==0);
        raw[part2]=1;game.step(state,status);require(game.journal.checks.count(181)&&raw[part1]==1&&raw[part2]==0);
        status.level=24;game.step(state,status);require(raw[part1]==1&&raw[part2]==0&&raw[part3]==0);
    }
    {   // The texts of what a location gives, as its scouted item: another player's by the room's names,
        // this game's in the game's words.
        for(int item:{2,26,39}){memory[0x139568+item]=static_cast<uint8_t>(item);
            int32_t name=0x1000+item;std::memcpy(memory.at(0x239BA0+item*0xE0+8),&name,4);}
        state["scouts"]={{"301",{{"item",77},{"location",301},{"player",2},{"item_name","Hookshot"},{"player_name","Friend"}}},
                         {"40",{{"item",77},{"location",40},{"player",2},{"item_name","Hookshot"},{"player_name","Friend"}}},
                         {"54",{{"item",1},{"location",54},{"player",1}}},
                         {"50",{{"item",1},{"location",50},{"player",1}}}};
        game.step(state,status); // the scouts taken
        auto text=(int32_t(*)(int32_t))hooks.at("Text_ById");
        // A giver's sale (Barlow's inventor): its prompt names the location's item.
        game.giver(prompt_giver,0,{39});
        require(prompt_seen=="Buy the \x0aHookshot\x08 (Friend) for %d bolts?");
        require(text_at(text(kPrompt))=="Buy the Item39 for %d bolts?"); // outside its update, the game's
        // An armor's name, blue in the armor vendor's menu and in its "You got", not in the weapon vendor's.
        {int32_t screen,kind;std::memcpy(&screen,memory.at(0x1A8BB0),4);std::memcpy(&kind,memory.at(0x21F240+0x50),4);
         const auto menu=[&](int32_t s,int32_t k){std::memcpy(memory.at(0x1A8BB0),&s,4);std::memcpy(memory.at(0x21F240+0x50),&k,4);};
         for(int k=1;k<=4;++k){const std::string name="Armor"+std::to_string(k);
          menu(5,3);require(text_at(text(0xAAC+k))=="\x09"+name+"\x08");
          menu(5,0);require(text_at(text(0xAAC+k))==name);
          menu(0,3);require(text_at(text(0xAAC+k))==name);
          require(text_at(text(0x129A+k))=="You got the \x09"+name+"\x08!");}
         menu(5,3);require(text_at(text(0xAAC))=="TAAC"&&text_at(text(0xAB1))=="TAB1");menu(screen,kind);}
        // The vendor's row under the cursor, the Pulse Rifle's slot not bought: the location's item.
        int32_t kept_planets[25];std::memcpy(kept_planets,memory.at(0x139948),sizeof kept_planets);
        {   // A ship's map listing a planet twice (Notak) lists it once, in its order.
            const int32_t twice[25]={24,6,1,6,4};std::memcpy(memory.at(0x139948),twice,sizeof twice);
            game.step(state,status);int32_t now[25];std::memcpy(now,memory.at(0x139948),sizeof now);
            require(now[0]==24&&now[1]==6&&now[2]==1&&now[3]==4&&now[4]==0);
            std::memcpy(memory.at(0x139948),kept_planets,sizeof kept_planets);}
        {int32_t planets[25];std::memcpy(planets,memory.at(0x139948),sizeof planets);int k=0;   // Oozla on the map
         bool on=false;for(int p:planets)on=on||p==1;while(!on&&k<24&&planets[k]>0)++k;
         if(!on){int32_t oozla=1;std::memcpy(memory.at(0x139948+k*4),&oozla,4);}}
        game.vendor(0);int32_t five=5,zero=0,count,at=-1;
        std::memcpy(memory.at(0x1A8BB0),&five,4);std::memcpy(&count,memory.at(0x21F240+0x740),4);
        for(int32_t k=0;k<count;++k){int32_t row[2];std::memcpy(row,memory.at(0x21F240+0x140+k*24),8);if(row[0]==26&&row[1]==0)at=k;}
        require(at>=0);std::memcpy(memory.at(0x21F240+0x80),&at,4);
        require(text_at(text(0x1000+26))=="\x0aHookshot\x08 (Friend)");
        std::memcpy(memory.at(0x1A8BB0),&zero,4);
        require(text_at(text(0x1000+26))=="Item26"); // off the vendor's screen, the game's
        // A Feltzin challenge's reward line, after its title: this game's Heli-Pack, in the game's words.
        status.level=5;game.step(state,status);
        // Its second challenge (the menu's case 2: location 54), then its first (53: not active here).
        static const struct{const char* v;int title,first,line;}menu[]={{"ntsc",0x2FD7,0x2FD8,0x2FE0},
            {"pal",0xEFB,0xEFC,0xF04},{"ntsc2",0x2E6D,0x2E6E,0x2E76}};
        for(const auto& m:menu)if(disc_version==m.v){
            text(m.title);require(text_at(text(m.line))=="Reward: \x0cItem2\x08");
            text(m.first);require(text_at(text(m.line))=="Reward: %d bolts");}
        // Its first challenge (the story's, location 50): no reward line before its first win, so its
        // description ends with the reward, in two slots for its length; the next texts leave it be.
        static const struct{const char* v;int story,title,line;}story[]={{"ntsc",0x2FDB,0x2FD7,0x2FE0},
            {"pal",0xEFF,0xEFB,0xF04},{"ntsc2",0x2E71,0x2E6D,0x2E76}};
        for(const auto& m:story)if(disc_version==m.v){
            char want[256];std::snprintf(want,sizeof want,"Story%0*d Reward: \x0cItem2\x08",110,0);
            const int32_t at=text(m.story);require(text_at(at)==want);
            text(m.title);text(m.line);require(text_at(at)==want);
            // With the level's glyph table (NTSC: Feltzin's at 0x2A2DB0, each glyph's 4th byte its
            // advance) the reward is on a line of its own: the box (280 wide from x 117) wraps only
            // words and breaks at a control byte past its edge, so the last line is filled with
            // spaces, then 0x01. A glyph 10 wide, a digit 0: the description ends at x 167, 24 spaces.
            if(disc_version==std::string("ntsc")){
                for(int c=0;c<256;++c)memory[0x2A2DB0+c*4+3]=static_cast<uint8_t>(c>='0'&&c<='9'?0:10);
                char padded[256];std::snprintf(padded,sizeof padded,"Story%0*d%24s\x01Reward: \x0cItem2\x08",110,0,"");
                require(text_at(text(m.story))==padded);
                // The race: its reward line is drawn as the box's 7th line, at its bottom, and "All
                // Rings: X" fell out of the box. Its location (55) and its platinum bolt's (51) not
                // checked, both lines end its description as its lines 6 and 7, and its reward line is
                // empty. A glyph 8 wide here: a line's spaces take it past 397, then 0x01.
                for(int c=0;c<256;++c)memory[0x2A2DB0+c*4+3]=8;
                state["scouts"]["55"]={{"item",77},{"location",55},{"player",2},{"item_name","Hookshot"},{"player_name","Friend"}};
                state["scouts"]["51"]={{"item",78},{"location",51},{"player",2},{"item_name","Glider"},{"player_name","Friend"}};
                game.step(state,status);
                const char* parts[8]={"Race","","","","","","Reward: \x0aHookshot\x08 (Friend)","All Rings: \x0aGlider\x08 (Friend)"};
                std::string lines;
                for(int k=0;k<8;++k){
                    lines+=parts[k];
                    if(k<7){int x=117;for(const char* c=parts[k];*c;++c)x+=*c>=8&&*c<16?0:8;while(x<=397){lines+=' ';x+=8;}lines+='\x01';}
                }
                text(0x2FDA);require(text_at(text(0x2FDF))==lines);require(text_at(text(m.line)).empty());
                // The font's narrow space makes the empty lines longer: more than four slots, all of it kept.
                memory[0x2A2DB0+0x20*4+3]=5;
                std::string narrow;
                for(int k=0;k<8;++k){
                    narrow+=parts[k];
                    if(k<7){int x=117;for(const char* c=parts[k];*c;++c)x+=*c>=8&&*c<16?0:*c==' '?5:8;while(x<=397){narrow+=' ';x+=5;}narrow+='\x01';}
                }
                require(narrow.size()>=4*96&&narrow.size()<5*96);
                for(int k=0;k<3;++k){text(0x2FDA);const int32_t at_race=text(0x2FDF);require(text_at(text(m.line)).empty());
                    require(text_at(at_race)==narrow);}
                memory[0x2A2DB0+0x20*4+3]=8;
                // The race won, not its platinum bolt: "All Rings: X" on line 6, over the game's reward
                // line (its bolts); the bolt got too: the game's own texts.
                const bool had55=game.journal.checks.count(55);game.journal.checks.insert(55);
                std::string won=lines.substr(0,lines.find("Reward: "))+"All Rings: \x0aGlider\x08 (Friend)";
                text(0x2FDA);require(text_at(text(0x2FDF))==won);
                require(text_at(text(m.line))==text_at(original_text(m.line)));
                game.journal.checks.insert(51);text(0x2FDA);require(text_at(text(0x2FDF))=="Race");
                game.journal.checks.erase(51);if(!had55)game.journal.checks.erase(55);
                for(int c=0;c<1024;++c)memory[0x2A2DB0+c]=0;}}
        // The Giant Clank pads and Maktar's portal: their notice, then the reward; the first race on
        // Joba: its location's item before the bolts it pays.
        state["scouts"]["90"]={{"item",1},{"location",90},{"player",1}};
        for(int loc:{111,141,180,121,20,191})
            state["scouts"][std::to_string(loc)]={{"item",77},{"location",loc},{"player",2},{"item_name","Hookshot"},{"player_name","Friend"}};
        {int32_t name=0x1000+38;memory[0x139568+38]=38;std::memcpy(memory.at(0x239BA0+38*0xE0+8),&name,4);}
        state["scouts"]["61"]={{"item",1},{"location",61},{"player",1}};
        state["scouts"]["91"]={{"item",77},{"location",91},{"player",2},{"item_name","Hookshot"},{"player_name","Friend"}};
        state["scouts"]["182"]={{"item",77},{"location",182},{"player",2},{"item_name","Hookshot"},{"player_name","Friend"}};
        state["scouts"]["22"]={{"item",77},{"location",22},{"player",2},{"item_name","Hookshot"},{"player_name","Friend"}};
        state["scouts"]["110"]={{"item",77},{"location",110},{"player",2},{"item_name","Hookshot"},{"player_name","Friend"}};
        state["scouts"]["172"]={{"item",77},{"location",172},{"player",2},{"item_name","Hookshot"},{"player_name","Friend"}};
#ifdef OPENRAC_UI_LIST
        {   // The Item Log: each location checked, its place (without the game's item after a dash when
            // no other place shares the rest) and its scouted item; a location not checked is not there.
            game.step(state,status);
            const bool had22=game.journal.checks.count(22),had10=game.journal.checks.count(10);
            game.journal.checks.erase(22);require(log_row("Maktar: Deactivate Jamming Array")=="?");
            game.journal.checks.insert(22);game.journal.checks.insert(10);
            require(log_row("Maktar: Deactivate Jamming Array")=="Hookshot (Friend)");
            require(log_row("Oozla: Outside Megacorp Store")!="?"&&log_row("Oozla: Outside Megacorp Store - Dynamo")=="?");
            // The last checked first (the journal's order), the others after in the locations' order;
            // a ship challenge by its number on its planet.
            const bool had54=game.journal.checks.count(54);const auto order=game.journal.order;
            game.journal.checks.insert(54);game.journal.order={22,54};
            require(log_row("Feltzin: Challenge 3")!="?"&&log_row("Feltzin: Fight Ace Thug Ships")=="?");
            require(log_rows.size()>=3&&log_rows[0].first=="Feltzin: Challenge 3"
                    &&log_rows[1].first=="Maktar: Deactivate Jamming Array");
            game.journal.order={54,22};log_row("");
            require(log_rows[0].first=="Maktar: Deactivate Jamming Array"&&log_rows[1].first=="Feltzin: Challenge 3");
            game.journal.order=order;
            if(!had54)game.journal.checks.erase(54);
            if(!had22)game.journal.checks.erase(22);
            if(!had10)game.journal.checks.erase(10);
        }
#endif
        static const struct{const char* v;int dobbo,damosel,portal,race;uint32_t index;int terminal,bots;}ids[]={
            {"ntsc",0x27C6,0x27ED,0x27B0,0x2F7D,0x1B0904,0x27D2,0x27CF},{"pal",0x1318,0x133F,0x1302,0xEA2,0x1B0934,0x1324,0x1321},
            {"ntsc2",0x1318,0x133F,0x1302,0x2E13,0x1B08B4,0x1324,0x1321}};
        auto hex=[](int id){char b[16];std::snprintf(b,sizeof b,"T%X",static_cast<unsigned>(id));return std::string(b);};
        for(const auto& d:ids)if(disc_version==d.v){
            status.level=9;game.step(state,status);require(text_at(text(d.dobbo))==hex(d.dobbo)+": \x0cItem2\x08");
            require(text_at(text(d.terminal))==hex(d.terminal)+": \x0aHookshot\x08 (Friend)"); // the Facility Terminal
            // Notak's worker bots: the location's item in place of their "transmission".
            status.level=6;game.step(state,status);require(text_at(text(d.bots))=="\x12 Buy \x0cItem2\x08 for %d bolts.");
            require(text_at(text(d.bots-1))=="You need %d bolts for \x0cItem2\x08.");
            // Smolg's telescreen transmission seller: the location's item in its place; elsewhere, the game's.
            const int telescreen=d.bots==0x27CF?0x27D8:0x132A;
            status.level=17;game.step(state,status);require(text_at(text(telescreen))=="\x12 Buy \x0aHookshot\x08 (Friend) for %d bolts");
            require(text_at(text(telescreen-1))=="You need %d bolts for \x0aHookshot\x08 (Friend)");
            status.level=6;game.step(state,status);require(text_at(text(telescreen))=="\x12 Buy telescreen transmission for %d bolts");
            // Grelbin's Mystic: the location's item for his moonstones, in colour; elsewhere, the game's.
            const int mystic=d.bots==0x27CF?0x27DE:0x1330;
            status.level=19;game.step(state,status);require(text_at(text(mystic))=="You need 16 \x0cMoonstones\x08 for \x0aHookshot\x08 (Friend).");
            require(text_at(text(mystic+1))=="\x12 Trade 16 \x0cMoonstones\x08 for \x0aHookshot\x08 (Friend).");
            status.level=6;game.step(state,status);require(text_at(text(mystic))=="You need 16 \x0cMoonstones\x08 for the \x0cHypnomatic\x08 part.");
            // The bar is one line of some 54 letters: a notice too long with the item after it loses its
            // "Thugs-4-Less ", or is cut at a word; the item is whole.
            status.level=18;game.step(state,status);require(text_at(text(d.damosel))=="Defeat the Thug Mothership: \x0aHookshot\x08 (Friend)");
            status.level=2;game.step(state,status);require(text_at(text(d.portal))=="Sabotage the Jamming Array: \x0aHookshot\x08 (Friend)");
            status.level=24;game.step(state,status);require(text_at(text(d.portal))=="Sabotage the Thugs-4-Less Jamming Array"); // elsewhere, the game's
            // The OmniWrench upgrade's message at Tabora's seller, its location checked: its item.
            state["scouts"]["86"]={{"item",77},{"location",86},{"player",2},{"item_name","Hookshot"},{"player_name","Friend"}};
            game.step(state,status);const bool had86=game.journal.checks.count(86)>0;game.journal.checks.insert(86);
            status.level=8;game.step(state,status);
            require(text_at(text(0x3100))=="\x0aHookshot\x08 (Friend)");
            require(text_at(text(0x3101))=="You got \x0aHookshot\x08 (Friend)!"&&text_at(text(0x3102))=="You got \x0aHookshot\x08 (Friend)!");
            state["scouts"]["86"]={{"item",401},{"location",86},{"player",1}};game.step(state,status); // the player's own upgrade
            require(text_at(text(0x3100))=="Wrench Upgrade"&&text_at(text(0x3101))=="Your wrench has been upgraded!");
            status.level=24;game.step(state,status);require(text_at(text(0x3100))=="Wrench Upgrade"); // elsewhere, the game's
            if(!had86)game.journal.checks.erase(86);state["scouts"].erase("86");
            // The NPCs who sell or trade an item: their prompts with the location's item after them.
            static const struct{const char* v;int shady,hypnotist,plumber,trader,footer;}npc[]={
                {"ntsc",0x27BC,0x27DA,0x27D6,0x27D4,0x2F3F},{"pal",0x130E,0x132C,0x1328,0x1326,0xE64},
                {"ntsc2",0x130E,0x132C,0x1328,0x1326,0x2DD5}};
            for(const auto& n:npc)if(disc_version==n.v){
                const std::string friend_item=": \x0aHookshot\x08 (Friend)";
                status.level=11;game.step(state,status);require(text_at(text(n.shady))==hex(n.shady)+friend_item);
                status.level=18;game.step(state,status);require(text_at(text(n.hypnotist))==hex(n.hypnotist)+friend_item);
                // Aranos Prison's plumber: the location's item in place of his "Captain Qwark action figure".
                status.level=14;game.step(state,status);require(text_at(text(n.plumber))=="\x12 Buy \x0aHookshot\x08 (Friend) for %d bolts.");
                require(text_at(text(n.plumber-1))=="You need %d bolts for \x0aHookshot\x08 (Friend).");
                status.level=12;game.step(state,status);require(text_at(text(n.trader))==hex(n.trader)+friend_item);
                // A prompt naming its item in colour names the location's item there; the Hypnotist's
                // count of parts says what the parts are for.
                const int buy=disc_version=="ntsc"?0x27BB:0x130D,parts=disc_version=="ntsc"?0x27D9:0x132B;
                status.level=11;game.step(state,status);require(text_at(text(buy))=="\x12 Buy \x0aHookshot\x08 (Friend) for %d bolts");
                status.level=18;game.step(state,status);require(text_at(text(parts))=="You need %d more parts for \x0aHookshot\x08 (Friend).");
                // Maktar's arena menu on screen: the Electrolyzer challenge's title names its location's item.
                status.level=2;game.step(state,status);require(text_at(text(0x3000))=="Win the Item38");
                text(n.footer);require(text_at(text(0x3000))=="Win the \x0aHookshot\x08 (Friend)");
                // The arenas' "You have earned" screens: the location's item in the colour's place, the
                // location checked by then too; one not active (Joba's Gravity Boots here), the game's.
                const int won_electrolyzer=disc_version=="ntsc"?0x2F46:disc_version=="pal"?0xE6B:0x2DDC;
                const int won_boots=disc_version=="ntsc"?0x2F96:disc_version=="pal"?0xEBB:0x2E2C;
                require(text_at(text(won_electrolyzer))=="You have earned the \x0aHookshot\x08 (Friend)");
                const bool had20=game.journal.checks.count(20)!=0;game.journal.checks.insert(20);
                require(text_at(text(won_electrolyzer))=="You have earned the \x0aHookshot\x08 (Friend)");
                if(!had20)game.journal.checks.erase(20);
                status.level=11;game.step(state,status);
                require(text_at(text(won_electrolyzer))=="You have earned the \x0cItem38\x08"); // Maktar's, on Joba
                require(text_at(text(won_boots))=="You have earned the \x0cItem19\x08");
                // "You got the <Mapper>!", the Mothership beaten: the item of the location got at this load,
                // or of this level's location not checked yet (a pickup asks its text before the give).
                {int32_t name=0x1000+5;memory[0x139568+5]=5;std::memcpy(memory.at(0x239BA0+5*0xE0+8),&name,4);}
                status.level=17;game.step(state,status);require(text_at(text(0x129F))=="You got the \x0cItem5\x08!"); // another level's
                status.level=18;game.step(state,status);require(text_at(text(0x129F))=="You got \x0aHookshot\x08 (Friend)!"); // before the give
                ((void(*)(int32_t))hooks.at("Item_Give"))(5);
                require(text_at(text(0x129F))=="You got \x0aHookshot\x08 (Friend)!");
                {   // The location's item this player's OmniWrench Upgrade: the game's words for it.
                    const json kept=state["scouts"]["182"];
                    state["scouts"]["182"]={{"item",401},{"location",182},{"player",1}};game.step(state,status);
                    require(text_at(text(0x129F))=="Your wrench has been upgraded!");
                    state["scouts"]["182"]=kept;game.step(state,status);
                }
                status.loads=2;game.step(state,status);require(text_at(text(0x129F))=="You got the \x0cItem5\x08!"); // another load
                status.loads=1;game.step(state,status);
                // A spaceship race's platinum bolt (Feltzin, Hrugis Cloud, Gorn), which the ship takes: another class of
                // moby, the hero nowhere by it. Each level has one.
                int space_bolts=0;
                for(const auto& race:{std::pair<int,int>{5,51},{10,101},{15,151}}){
                    if(game.journal.checks.count(race.second))continue;
                    const std::string id=std::to_string(race.second);
                    const json kept=state["scouts"].contains(id)?state["scouts"][id]:json();
                    state["scouts"][id]={{"item",77},{"location",race.second},{"player",2},{"item_name","Hookshot"},{"player_name","Friend"}};
                    status.level=race.first;game.step(state,status);
                    require(text_at(text(0x124B))=="You got \x0aHookshot\x08 (Friend)!");++space_bolts;
                    if(kept.is_null())state["scouts"].erase(id);else state["scouts"][id]=kept;
                }
                require(space_bolts==3);
                // "You got a Platinum Bolt!" (0x124B) asked as the bolt is picked up, before the game turns
                // its record on: the item of the platinum bolt moby the hero touches (its vars' first word
                // its record: Oozla's location 14, game value 5, index 1), not the other bolt's far off;
                // the hero by none, the game's.
                if(!game.journal.checks.count(14)){
                    state["scouts"]["14"]={{"item",77},{"location",14},{"player",2},{"item_name","Hookshot"},{"player_name","Friend"}};
                    status.level=1;game.step(state,status);require(text_at(text(0x124B))=="You got a \x0cPlatinum Bolt\x08!");
                    const uint32_t table=disc_version=="ntsc2"?0x1B1ADC:0x1B1B5C,first=0x600000,vars=0x610000;
                    uint8_t keep[12];std::memcpy(keep,memory.at(table),12);
                    auto put=[&](uint32_t a,uint32_t v){std::memcpy(memory.at(a),&v,4);};
                    put(table,first);put(table+8,first+2*0x100);
                    const float away[3]={100,240,50},close_by[3]={101,200,50};
                    for(uint32_t k=0;k<2;++k){const uint32_t moby=first+k*0x100;const int16_t bolt=0x46E;
                        std::memcpy(memory.at(moby+0xAA),&bolt,2);std::memcpy(memory.at(moby+0x10),k?close_by:away,12);
                        memory[moby+0x20]=1;put(moby+0x68,vars+k*0x10);put(vars+k*0x10,k?1:2);}
                    hero_at[0]=100;hero_at[1]=200;hero_at[2]=50;
                    require(text_at(text(0x124B))=="You got \x0aHookshot\x08 (Friend)!");
                    hero_at[1]=100;require(text_at(text(0x124B))=="You got a \x0cPlatinum Bolt\x08!");
                    // The bolt whose location's item is no Platinum Bolt of this game is checked with no
                    // pickup scene (+0xC of its vars set); the other (location 13, this game's Platinum
                    // Bolt) keeps the game's scene.
                    const json kept13=state["scouts"].contains("13")?state["scouts"]["13"]:json();
                    state["scouts"]["13"]={{"item",301},{"location",13},{"player",1}};game.step(state,status);
                    game.platinum_quick(1);
                    uint16_t quick=0;std::memcpy(&quick,memory.at(vars+0x10+0xC),2);require(quick==1);
                    std::memcpy(&quick,memory.at(vars+0xC),2);require(quick==0);
                    // The reward models' place lookup: the bolt of key 5 (location 14) gives another player's
                    // item, the multicoloured bolt; key 6 (location 13) this game's Platinum Bolt, the
                    // catalogue's 18; a checked location or the option off, the game's own (-1). (This
                    // host has no model rendering, so install turned the option off: on again here.)
                    const bool models_installed=game.reward_models;require(!models_installed);game.reward_models=true;
                    require(game.reward_model(3,1,5)==101);
                    require(game.reward_model(3,1,6)==18);
                    require(game.reward_model(3,1,999)==-1);
                    game.reward_models=false;require(game.reward_model(3,1,5)==-1);game.reward_models=true;

                    {const bool had14=game.journal.checks.count(14)!=0;game.journal.checks.insert(14);
                     require(game.reward_model(3,1,5)==-1);if(!had14)game.journal.checks.erase(14);}
                    game.reward_models=models_installed;
                    if(kept13.is_null())state["scouts"].erase("13");else state["scouts"]["13"]=kept13;
                    std::memset(memory.at(vars),0,0x20);
                    std::memcpy(memory.at(table),keep,12);std::memset(memory.at(first),0,0x200);hero_at[0]=hero_at[1]=hero_at[2]=0;
                }
            }
            // Joba's first race (its own race index, not Barlow's): its location's item alone, the game's
            // " ?" cut while the line is drawn and back the next tick; another race: the game's.
            const uint32_t joba_index=d.index==0x1B0904?0x1B0894:d.index==0x1B0934?0x1B08C4:0x1B0844;
            char* unknown=reinterpret_cast<char*>(memory.data())+(d.index==0x1B0904?0x1B08E0:d.index==0x1B0934?0x1B0910:0x1B0890);
            std::memcpy(unknown,"%s ?",5);
            char* bolts=reinterpret_cast<char*>(memory.data())+joba_index+0x3C; // its format with bolts
            std::memcpy(bolts,"%s %d %s",9);
            status.level=11;game.step(state,status);int32_t first=0,second=1;
            std::memcpy(memory.data()+d.index,&second,4);std::memcpy(memory.data()+joba_index,&first,4);
            require(text_at(text(d.race))==hex(d.race)+" \x0aHookshot\x08 (Friend)"&&std::strcmp(unknown,"%s")==0);
            game.step(state,status);require(std::strcmp(unknown,"%s ?")==0);
            std::memcpy(memory.data()+joba_index,&second,4);require(text_at(text(d.race))==hex(d.race)&&std::strcmp(unknown,"%s ?")==0);
            // Joba's second race (extra_hoverbike_race_locations, location 261): its item, the bolts it
            // pays cut while the line is drawn and back the next tick; checked, the game's own line.
            state["scouts"]["261"]={{"item",77},{"location",261},{"player",2},{"item_name","Hookshot"},{"player_name","Friend"}};
            game.step(state,status);
            require(text_at(text(d.race))==hex(d.race)+" \x0aHookshot\x08 (Friend)"&&std::strcmp(bolts,"%s")==0);
            text(1);require(std::strcmp(bolts,"%s")==0); // the bolts' word, before the menu makes the line
            game.step(state,status);require(std::strcmp(bolts,"%s %d %s")==0&&std::strcmp(unknown,"%s ?")==0);
            game.journal.checks.insert(261);require(text_at(text(d.race))==hex(d.race));
            game.journal.checks.erase(261);state["scouts"].erase("261");
            // Maktar's arena (extra_arena_challenge_locations): the menu fetches "Prize:" (the footer + 5)
            // and the bolts' word, asks its challenge's prize (Arena_Prize), then, for a win count that is
            // not 0, "Times won" (the footer - 1): challenge 2, location 212, its item in that box, the
            // count 1 until then, the line's format cut until the next text. The prize's line: the game's.
            {const int32_t prize_word=d.index==0x1B0904?0x2F44:d.index==0x1B0934?0xE69:0x2DDA,times_word=prize_word-6;
             auto arena_prize=(int32_t(*)(int32_t))hooks.at("Arena_Prize");
             state["scouts"]["212"]={{"item",77},{"location",212},{"player",2},{"item_name","Bow"},{"player_name","Friend"}};
             status.level=2;game.step(state,status);
             uint8_t& won=memory[1283562];won=0;
             char* times=reinterpret_cast<char*>(memory.data()+(d.index==0x1B0934?0x1B1398:0x1B1328));
             std::memcpy(times,"%s %d",6);
             const auto ask=[&](int challenge){const std::string word=text_at(text(prize_word));text(1);
                 require(word==hex(prize_word)&&arena_prize(challenge)==10*(1000+challenge));};
             const auto box=[&]{return text_at(text(times_word));};
             ask(2);require(won==1&&std::strcmp(times,"%s %d")==0);
             require(box()=="\x0a" "Bow (Friend)\x08"&&won==0&&std::strcmp(times,"%s")==0);
             text(1);require(std::strcmp(times,"%s %d")==0);
             memory[0x1A7A0A]=1;require(arena_prize(2)==1002);memory[0x1A7A0A]=0; // challenge mode: the game's own ten times
             require(arena_prize(2)==10020&&won==0); // asked at a win: the count is the game's
             ask(2);game.step(state,status);require(won==0&&box()==hex(times_word)); // no box drawn
             ask(1);require(won==0&&box()==hex(times_word)); // no item known: the game's
             ask(0);require(won==0&&box()==hex(times_word)); // the story's
             // Too long for the box: it waits, scrolls to its end, waits and begins again.
             state["scouts"]["212"]["item_name"]="Progressive Master Sword";
             const std::string full="Progressive Master Sword (Friend)";
             const auto after=[&](int ticks){std::string seen;for(int i=0;i<ticks;++i){game.step(state,status);ask(2);seen=box();}
                 require(seen.front()=='\x0a'&&seen.back()=='\x08');return seen.substr(1,seen.size()-2);};
             for(int i=0;i<4;++i)game.step(state,status); // away from the menu
             require(after(1)==full.substr(0,16)&&after(74)==full.substr(0,16)&&after(1)==full.substr(1,16));
             require(after(10)==full.substr(2,16)&&after(160)==full.substr(full.size()-16)&&after(75)==full.substr(0,16));
             // Won and checked: the game's boxes.
             won=1;game.step(state,status);require(game.journal.checks.count(212));
             ask(2);require(won==1&&box()==hex(times_word)&&std::strcmp(times,"%s %d")==0);
             won=0;game.journal.checks.erase(212);state["scouts"].erase("212");status.level=11;game.step(state,status);}
            std::memcpy(memory.data()+d.index,&first,4);std::memcpy(memory.data()+joba_index,&first,4);std::memset(unknown,0,5);
        }
        {   // A coordinates location (Oozla's Maktar Nebula coordinates, location 11), checked: the game's
            // "Downloading coordinates to Maktar Nebula" (0x11EF + 2) names its item in the "You got" words,
            // on its level; this game's own coordinates (Notak's location 61: Oozla's), the game's own text
            // for them ("Downloading coordinates to Oozla").
            auto unlock=(void(*)(int32_t))hooks.at("Planet_Unlock");
            state["scouts"]["11"]={{"item",77},{"location",11},{"player",2},{"item_name","Hookshot"},{"player_name","Friend"}};
            status.level=1;game.step(state,status);
            require(text_at(text(0x11EF+2))=="T11F1"); // not got yet
            unlock(2);require(text_at(text(0x11EF+2))=="You got \x0aHookshot\x08 (Friend)!");
            status.level=24;game.step(state,status);require(text_at(text(0x11EF+2))=="T11F1"); // elsewhere
            state["scouts"]["61"]={{"item",201},{"location",61},{"player",1}};
            status.level=6;game.step(state,status);unlock(7);
            require(text_at(text(0x11EF+7))=="T11F0");
        }
        status.level=24;game.step(state,status);
        state.erase("scouts");
        std::memcpy(memory.at(0x139948),kept_planets,sizeof kept_planets);
    }
    {   // The Thruster-Pack without the Heli-Pack: the hero's update sees the Heli-Pack owned (his
        // state machine hovers only then), and it is not owned after.
        auto hero=(void(*)())hooks.at("Hero_Update");
        // Clank wearing the Heli-Pack (the menu's choice, the slot's and the Hydro-Pack's to give back):
        // the Thruster-Pack instead, swapped as the game swaps it.
        auto put=[&](uint32_t a,int32_t v){std::memcpy(memory.at(a),&v,4);};
        auto get=[&](uint32_t a){int32_t v;std::memcpy(&v,memory.at(a),4);return v;};
        const uint32_t hero_state=0x18C31C-0x24FC,choice=0x1A7398+12;
        memory[0x18C31C]=0;put(choice,2);put(hero_state+0x1334,2);put(hero_state+0x1338,2);put(hero_state+0x22F0,2);put(hero_state+0x230C,2);put(hero_state+0x22D4,0);memory[0x1A7A09]=0;
        memory[0x1A7AF8+3]=1;memory[0x1A7AF8+2]=0;hero();require(heli_seen==1&&memory[0x1A7AF8+2]==0);
        require(get(choice)==3&&get(hero_state+0x22D4)==3&&get(hero_state+0x230C)==3&&memory[0x1A7A09]==1);
        // The slot made with the Heli-Pack at a level's start, no pack chosen (current 0).
        put(hero_state+0x22F0,0);put(hero_state+0x22D4,0);hero();
        require(get(hero_state+0x22D4)==3&&get(hero_state+0x22F0)==0);
        // The game took the request and dropped its swap: asked again, the pack worn current.
        put(hero_state+0x22F0,3);put(hero_state+0x22D4,0);hero();
        require(get(hero_state+0x22D4)==3&&get(hero_state+0x22F0)==2);
        // While the slot swaps, and with the Thruster-Pack worn, nothing is asked.
        put(hero_state+0x22F0,3);put(hero_state+0x22D4,0);put(hero_state+0x1334,3);hero();
        require(get(hero_state+0x22D4)==0&&get(hero_state+0x22F0)==3);
        put(hero_state+0x1334,2);put(hero_state+0x1338,3);hero();
        require(get(hero_state+0x22D4)==0&&get(hero_state+0x22F0)==3);
        put(hero_state+0x1338,2);put(hero_state+0x22F0,2);
        memory[0x1A7AF8+2]=1;put(choice,2);put(hero_state+0x22D4,0);hero(); // the Heli-Pack had too: the player's
        require(get(choice)==2&&get(hero_state+0x22D4)==0);
        memory[0x1A7AF8+2]=0;put(choice,0);put(hero_state+0x1334,0);put(hero_state+0x1338,0);put(hero_state+0x22F0,0);put(hero_state+0x230C,0);put(hero_state+0x22D4,0);memory[0x1A7A09]=0;
        memory[0x1A7AF8+3]=0;hero();require(heli_seen==0&&memory[0x1A7AF8+2]==0);
    }
    {   // Extended Weapon Progression: a level-up past the game's own shows the game's message...
        memory[0x1A7AF8+30]=1;memory[0x139568+30]=30;const int r=30; // the Lancer's first version
        int32_t xp=0x7FFFFFF0;std::memcpy(memory.at(0x139868+30*4),&xp,4);
        message_item=message_text=-1;game.progression();
        require(memory[0x139568+30]!=r&&message_item==30&&message_text==-1);
        // ...a RaC1 weapon's third version its own text (0x268C plus the record, APRac2's)...
        memory[0x1A7AF8+12]=1;memory[0x139568+12]=0x72;
        uint16_t goal=1;std::memcpy(memory.at(0x239BA0+0x72*0xE0+0x6C),&goal,2);memory[0x239BA0+0x72*0xE0+0x4A]=0x73;
        std::memcpy(memory.at(0x139868+12*4),&xp,4);game.progression();
        require(memory[0x139568+12]>=0x73&&message_item==12&&(memory[0x139568+12]!=0x73||message_text==0x268C+0x73));
        // ...the weapon held: its level-up the game's (its collection update plays the upgrade animation,
        // then levels up), not the mod's; its version flagged as challenge mode's shows the game 0 while
        // the update runs, its own after; flagged 3 (never the game's) or not held, the mod's...
        {   auto progress=(void(*)())hooks.at("Hero_UpdateCollectionProgress");
            const uint32_t rec=0x239BA0+40*0xE0,flag=rec+0x04;
            memory[0x139568+30]=40;int32_t g=1;std::memcpy(memory.at(rec+0x6C),&g,4);memory[rec+0x4A]=41;memory[flag]=1;
            int32_t lancer=30;std::memcpy(memory.at(0x1A7398),&lancer,4);
            game.progression();require(memory[0x139568+30]==40);
            flag_watched=flag;progress();require(flag_seen==0&&memory[flag]==1);
            memory[flag]=3;progress();require(flag_seen==3);game.progression();require(memory[0x139568+30]>40);
            memory[0x139568+30]=40;memory[flag]=1;int32_t none=0;std::memcpy(memory.at(0x1A7398),&none,4);
            progress();require(flag_seen==1);game.progression();require(memory[0x139568+30]>40);
            // ...a RaC1 weapon's third version the game's level-up got, held: its own text...
            int32_t rac1=12;std::memcpy(memory.at(0x1A7398),&rac1,4);
            memory[0x139568+12]=0x72;memory[0x239BA0+0x72*0xE0+0x4A]=0;game.progression();
            message_text=-1;memory[0x139568+12]=0x73;game.progression();require(message_text==0x268C+0x73);
            std::memcpy(memory.at(0x1A7398),&none,4);flag_watched=0;}
        {   // ...the Synthenoid's the game's though not held (its animation plays all the same): not the mod's
            // too, which went past its orange version; and one levelled up meanwhile is not again.
            auto progress=(void(*)())hooks.at("Hero_UpdateCollectionProgress");auto level_up=(void(*)(int32_t))hooks.at("Weapon_LevelUp");
            const uint32_t rec=0x239BA0+31*0xE0;const auto kept=memory;
            memory[0x1A7AF8+31]=1;memory[0x139568+31]=31;int32_t g=1200,xp31=1200*32;
            std::memcpy(memory.at(rec+0x6C),&g,4);memory[rec+0x4A]=61;memory[rec+4]=1;
            std::memcpy(memory.at(0x139868+31*4),&xp31,4);
            game.progression();require(memory[0x139568+31]==31);
            flag_watched=rec+4;progress();require(flag_seen==0&&memory[rec+4]==1);flag_watched=0;
            g=3200;std::memcpy(memory.at(rec+30*0xE0+0x6C),&g,4);memory[rec+30*0xE0+0x4A]=93;
            level_up(31);const int next=memory[0x139568+31];require(next!=31);
            memory[0x139568+31]=61;level_up(31);require(memory[0x139568+31]==61);
            memory=kept;}
        // ...and its experience bar is red while its version has experience to reach, else blue.
        const int keep=memory[0x139568+22];memory[0x139568+22]=22;
        int32_t on=1;std::memcpy(memory.at(0x239BA0+22*0xE0),&on,4);
        auto colors=(void(*)(int32_t,uint32_t,uint32_t,uint32_t))hooks.at("Item_Colors");
        colors(22,0x100000,0x100004,0x100008);require(word(0x100000)==(int)0x6049C1FFu&&word(0x100004)==(int)0x60001EFFu);
        int32_t none=0;std::memcpy(memory.at(0x239BA0+22*0xE0+0x6C),&none,4);
        colors(22,0x100000,0x100004,0x100008);require(word(0x100000)==(int)0x55F0C070u&&word(0x100004)==(int)0x55F0C070u);
        memory[0x139568+22]=keep;memory[0x1A7AF8+30]=0;memory[0x1A7AF8+12]=0;
    }
    memory[0x1A7AF8+22]=1;
    // Oozla's slots are for sale only once Oozla is on the ship's map (its coordinates had): not
    // because the game's own stock sells them on a later planet.
    {int32_t planets[25];std::memcpy(planets,memory.at(0x139948),sizeof planets);
     for(int p:planets)require(p!=1);
     game.vendor(0);require(word(0x21F240+0x740)==1&&word(0x21F240+0x144)==1); // the ammo alone
     int at=0;while(planets[at]>0)++at;
     // The vendor on screen (menu 5) when Oozla's coordinates arrive: listed again at once, on the
     // Ship Shack, Oozla's slots with it; and without them again when Oozla is off the map.
     int32_t five=5;std::memcpy(memory.at(0x1A8BB0),&five,4);
     int32_t oozla=1;std::memcpy(memory.at(0x139948+at*4),&oozla,4);
     game.vendor_refresh();require(word(0x21F240+0x740)==3);
     int32_t gone=0;std::memcpy(memory.at(0x139948+at*4),&gone,4);
     game.vendor_refresh();require(word(0x21F240+0x740)==1);
     std::memcpy(memory.at(0x139948+at*4),&oozla,4);
     int32_t none=0;std::memcpy(memory.at(0x1A8BB0),&none,4);}
    game.vendor(0);require(word(0x21F240+0x740)==3); // two slots, then the owned weapon's ammo
    require(word(0x21F240+0x140)==22&&word(0x21F240+0x144)==0);
    require(word(0x21F240+0x148)==0xCDB); // the slot weapon's own model, not its reward's
    require(word(0x21F240+0x140+2*24)==22&&word(0x21F240+0x144+2*24)==1);
    memory[0x139568+22]=0x40;require(game.vendor_price()==2200&&memory[0x139568+22]==0x40);
    // The vendor open (menu 5): its purchase's equip puts nothing in his hand.
    {int32_t five=5;std::memcpy(memory.at(0x1A8BB0),&five,4);require(game.item_equip(22)==0);
     int32_t none=0;std::memcpy(memory.at(0x1A8BB0),&none,4);}
    game.item_give(22);game.vendor(0);require(word(0x21F240+0x740)==2);
    require(word(0x21F240+0x144+24)==1); // the ammo still listed after the slot
    require(word(0x21F240+0x140)==26); // Ownership did not hide its independent purchase check.
    {   // Armor Upgrades: each the armor after the one worn, up to Carbonox.
        const auto items=state["items"];const std::string kept_metadata=metadata;
        static const char* const kArmors[]={"Tetrafiber","Duraplate","Electrosteel","Carbonox","Carbonox"};
        for(int k=0;k<5;++k){
            state["items"].push_back({{"item",402}});game.step(state,status);
            require(memory[0x1A7A18]==std::min(4,k+1));
            for(int i=0;i<2000&&notice_text!=std::string("Received Armor Upgrade: ")+kArmors[k]+" Armor";++i)game.step(state,status);
            require(notice_text==std::string("Received Armor Upgrade: ")+kArmors[k]+" Armor");
        }
        state["items"]=items;metadata=kept_metadata;memory[0x1A7A18]=0;game.changed_save();game.step(state,status);
    }
    {   // Items received together are all named: in one line, the rest in the next.
        const auto items=state["items"];const std::string kept_metadata=metadata;const auto kept_memory=memory;
        const auto quiet=[&]{for(int i=0;i<4000&&!notice_text.empty();++i)game.step(state,status);require(notice_text.empty());};
        const json rows=json::parse(kNativeData)["items"];
        const auto name=[&](int id){for(const auto& row:rows)if(row["id"]==id)return row["name"].get<std::string>();return std::string("?");};
        quiet();
        state["items"].push_back({{"item",115}});state["items"].push_back({{"item",120}});game.step(state,status);
        require(notice_text=="Received "+name(115)+", "+name(120));
        // A lost connection's line does not lose them.
        state["connected"]=false;state["error"]="lost";game.step(state,status);require(notice_text=="Archipelago: lost");
        state["connected"]=true;state["error"]="";game.step(state,status);
        for(int i=0;i<400&&notice_text.rfind("Received ",0)!=0;++i)game.step(state,status);
        require(notice_text=="Received "+name(115)+", "+name(120));
        quiet();
        std::vector<int> many={301,301};for(int id=101;id<=120;++id)if(name(id)!="?")many.push_back(id);
        for(int id:many)state["items"].push_back({{"item",id}});
        std::string all;
        for(int i=0;i<8000;++i){game.step(state,status);if(notice_text.empty())break;
            require(notice_text.size()<=90);if(all.find(notice_text)==std::string::npos)all+=notice_text+", ";}
        require(all.find(name(301)+" x2")!=std::string::npos);
        for(int id:many)require(all.find(name(id))!=std::string::npos);
        state["items"]=items;metadata=kept_metadata;memory=kept_memory;game.changed_save();game.step(state,status);quiet();
    }
    {   // With the game's message box: what was found, received and sent, in the items' colours.
        const auto items=state["items"],scouts=state["scouts"];const std::string kept_metadata=metadata;const auto kept_memory=memory;
        const uint32_t screen=0x1C00000;
        std::memcpy(memory.data()+(pal_fixture?0x1A8DAC:ntsc2_fixture?0x1A8D04:0x1A8CFC),&screen,4);
        box_at=screen+0x36F28+(pal_fixture||ntsc2_fixture?0x1D8C:0x1D6C);box_on=true;
        const auto tick=[&](int n){for(int i=0;i<n;++i){box_left=std::max(0,box_left-2);std::memcpy(memory.data()+box_at+0x1B8,&box_left,4);game.step(state,status);std::memcpy(&box_left,memory.data()+box_at+0x1B8,4);}};
        const auto flat=[&]{std::string t=box_text;for(char& c:t)if(c==1)c=' ';return t;};
        const int three=pal_fixture?150:180;
        tick(1);notice_text.clear();
        const auto row=[&](int item,int location,int player,int flags,const char* who){
            state["items"].push_back({{"item",item},{"location",location},{"player",player},{"flags",flags},{"player_name",who}});};
        // The start's come without flags: the coordinates are progression, the weapon useful.
        row(1,-2,0,0,"Archipelago");row(115,-2,0,0,"Archipelago");tick(1);
        require(flat()=="Received \x0cHeli-Pack\x08, \x09Lancer\x08"&&box_left==three+three/3&&notice_text.empty());
        // Another's, this player's own, the same twice: each its own message, after the one before it.
        row(304,55,2,0,"Friend");row(301,31,1,2,"Tester");row(301,32,1,2,"Tester");tick(1);require(flat().rfind("Received \x0cHeli",0)==0);
        tick(three+three/3-9);require(flat().rfind("Received \x0cHeli",0)==0);tick(18);require(flat()=="Received \x0a" "Bolt Pack\x08 from Friend"&&box_left>three-40);
        tick(three+10);require(flat()=="Found \x09Platinum Bolt\x08 x2");tick(three+10);
        // A message of the game's own is waited for, and one that takes the box early has ours again after it.
        box_text="Skill point";box_left=100;tick(1);row(304,56,2,0,"Friend");tick(40);require(box_text=="Skill point");
        tick(12);require(flat()=="Received \x0a" "Bolt Pack\x08 from Friend");
        tick(10);std::strcpy(reinterpret_cast<char*>(memory.data()+box_at+0xA8),"Skill point");box_text="Skill point";box_left=120;
        tick(50);require(box_text=="Skill point");tick(12);require(flat()=="Received \x0a" "Bolt Pack\x08 from Friend");tick(three+10);
        // A level loaded over it: the same.
        row(304,58,2,0,"Friend");tick(20);box_text.clear();box_left=0;tick(2);require(flat()=="Received \x0a" "Bolt Pack\x08 from Friend"&&box_left>0);tick(three+10);
        // Long ones are broken into lines, the colour begun again on each.
        row(304,57,2,1,"A friend with a rather long name");tick(1);
        require(box_text=="Received \x0c" "Bolt Pack\x08 from A friend\x01with a rather long name");tick(three+10);
        // A location with another player's item: "Sent", but not where the game's text has named it.
        int open=-1,other=-1;for(int id:state["active_locations"].get<std::vector<int>>())if(!game.journal.checks.count(id)){other=open;open=id;}
        require(open>=0&&other>=0);{
            for(int id:{open,other})state["scouts"][std::to_string(id)]={{"item",77},{"location",id},{"player",2},{"flags",2},{"item_name","Hookshot"},{"player_name","Friend"}};
            tick(1);box_text.clear();game.check(open);tick(10);require(box_text.empty());tick(25);
            require(flat()=="Sent \x09Hookshot\x08 to Friend");tick(three+10);
            box_text.clear();game.check(other);tick(5);game.got_text(other);tick(60);require(box_text.empty());
        }
        box_on=false;state["items"]=items;state["scouts"]=scouts;metadata=kept_metadata;memory=kept_memory;game.changed_save();game.step(state,status);
        for(int i=0;i<4000&&!notice_text.empty();++i)game.step(state,status);
    }
    auto saved=metadata;
    state["items"].push_back({{"item",304}});game.step(state,status);require(bolts()==20000);
    // The "Received ..." line stays three seconds of frames, then goes.
    require(notice_text.rfind("Received ",0)==0);
    {const int frames=pal_fixture?150:180;for(int i=1;i<frames;++i)game.step(state,status);
     require(!notice_text.empty());game.step(state,status);require(notice_text.empty());}
    // SDK restore loads both original game memory and its matching mod metadata.
    metadata=saved;int32_t old=10000;std::memcpy(memory.at(0x1A79F8),&old,4);game.changed_save();
    // The save's own level loads before its first tick in play binds it: the revisit rewards are the
    // room's option's by then (the title's ticks), for that room's save alone.
    {auto title=status;title.level=-1;game.step(state,title);require(!game.active());
     require(decision(OPENRAC_PLAY_QUERY_REVISIT_XP,10,100)==100&&decision(OPENRAC_PLAY_QUERY_REVISIT_XP,47,0)==47);
     require(decision(OPENRAC_PLAY_QUERY_CHALLENGE_AVAILABLE,0,1)==0);
     auto other=state;other["identity"]["slot"]=99;game.step(other,title);
     require(decision(OPENRAC_PLAY_QUERY_REVISIT_XP,10,100)==10);}
    game.step(state,status);require(bolts()==20000&&game.journal.cursor==7);
    // Raritanium Multiplier: each Raritanium the game adds counts that many times; spending, a load
    // and the setting at 1 are left as the game has them.
    {auto rar=[]{int32_t v;std::memcpy(&v,memory.at(0x1A79F8+4),4);return v;};
     auto set=[](int32_t v){std::memcpy(memory.at(0x1A79F8+4),&v,4);};
     set(5);game.step(state,status);set(6);game.step(state,status);require(rar()==6); // 1: the game's own
     game.raritanium_multiplier=10;game.step(state,status);require(rar()==6);       // the first frame reads it
     set(7);game.step(state,status);require(rar()==16);                              // 1 picked up: 10
     set(19);game.step(state,status);require(rar()==46);                             // 3 at once: 30
     set(5);game.step(state,status);require(rar()==5);                               // spent: as it is
     set(100);++status.loads;game.step(state,status);require(rar()==100);            // a save loaded
     set(0x7FFFFFF0);--status.loads;game.step(state,status);
     set(0x7FFFFFF2);game.step(state,status);require(rar()==0x7FFFFFFF);             // no overflow
     game.raritanium_multiplier=99;set(0);game.step(state,status);
     set(1);game.step(state,status);require(rar()==30);                              // past the end: 30
     game.raritanium_multiplier=1;set(0);}
    // Item puzzles win when started: a board playing (state 6, here while the port says menu, as it
    // does for the Electrolyzer's) is put in its win (8), a ball waiting for a move (2) in its (5),
    // each with its last state kept; off, they are the game's.
    {const uint32_t table=relocate(disc_version=="ntsc2"?0x1B1ADCu:0x1B1B5Cu),first=0x600000,board=first+5*0x100,ball=first+6*0x100;
     uint8_t keep[4];std::memcpy(keep,memory.at(table),4);const uint32_t at=first;std::memcpy(memory.at(table),&at,4);
     const int16_t board_class=2198,ball_class=2856;
     std::memcpy(memory.at(board+0xAA),&board_class,2);std::memcpy(memory.at(ball+0xAA),&ball_class,2);
     memory[board+0x20]=6;memory[ball+0x20]=2;puzzles_listed=true;
     const auto phase=status.phase;status.phase=OPENRAC_PLAY_MENU;
     game.step(state,status);require(memory[board+0x20]==6&&memory[ball+0x20]==2); // off
     game.item_puzzles_on=true;game.step(state,status);
     require(memory[board+0x20]==8&&memory[board+0x94]==6&&memory[ball+0x20]==5&&memory[ball+0x94]==2);
     game.item_puzzles_on=false;puzzles_listed=false;status.phase=phase;
     std::memset(memory.at(board),0,0x200);std::memcpy(memory.at(table),keep,4);}
    // Maktar's taxi to the arena: with a bridge's puzzle unsolved it has no mission (-1), with both
    // solved its own (1); still hidden (state 4), the level's other taxi and another level left be.
    {const uint32_t table=relocate(disc_version=="ntsc2"?0x1B1ADCu:0x1B1B5Cu),first=0x600000,taxi=first+5*0x100,other=first+6*0x100;
     const uint32_t vars=first+7*0x100,other_vars=first+8*0x100,nibbles=0x19B4A8u+(2<<10),one=nibbles+20,two=nibbles+296;
     uint8_t keep[4];std::memcpy(keep,memory.at(table),4);const uint8_t kept_one=memory[one],kept_two=memory[two];
     const auto put=[&](uint32_t a,uint32_t v){std::memcpy(memory.at(a),&v,4);};
     const int16_t taxi_class=3215,uid=642,other_uid=1;put(table,first);
     std::memcpy(memory.at(taxi+0xAA),&taxi_class,2);std::memcpy(memory.at(other+0xAA),&taxi_class,2);
     std::memcpy(memory.at(taxi+0xB2),&uid,2);std::memcpy(memory.at(other+0xB2),&other_uid,2);
     put(taxi+0x68,vars);put(other+0x68,other_vars);put(vars+0x78,1);put(other_vars+0x78,7);
     memory[taxi+0x20]=4;memory[other+0x20]=1;memory[one]=memory[two]=0;taxis_listed=true;
     const int level=status.level;status.level=2;
     game.step(state,status);require(word(vars+0x78)==1); // hidden: the arena not seen yet
     memory[taxi+0x20]=1;status.level=3;game.step(state,status);require(word(vars+0x78)==1);
     status.level=2;game.step(state,status);require(word(vars+0x78)==-1);
     memory[one]=0x01;memory[two]=0x01;game.step(state,status);require(word(vars+0x78)==-1); // the second's count is the high half
     memory[two]=0x11;game.step(state,status);require(word(vars+0x78)==1&&word(other_vars+0x78)==7);
     memory[one]=kept_one;memory[two]=kept_two;taxis_listed=false;status.level=level;
     std::memset(memory.at(taxi),0,0x400);std::memcpy(memory.at(table),keep,4);game.step(state,status);}
    // Skip Clank sections: Clank on Endako, then Aranos Prison's two, goes to each section's end;
    // off, Ratchet, a scene or Endako's done, he stays.
    {const int level=status.level;const uint32_t pos=relocate(0x189EA0u);
     auto at_x=[&]{float x;std::memcpy(&x,memory.at(pos),4);return x;};
     auto clear=[&]{std::memset(memory.at(pos),0,12);};
     clear();status.level=3;hero_state=63;game.step(state,status);require(at_x()==0.0f); // off
     game.skip_clank_on=true;hero_state=0;game.step(state,status);require(at_x()==0.0f); // Ratchet
     hero_state=64;game.step(state,status);require(at_x()==212.3f);
     for(int k=0;k<3;++k){clear();game.step(state,status);}require(at_x()==0.0f); // 3 ticks, then left
     hero_state=0;game.step(state,status);memory[0x1395C0]=1;hero_state=63;game.step(state,status);require(at_x()==0.0f); // done
     memory[0x1395C0]=0;status.level=14;game.step(state,status);require(at_x()==344.7f);
     hero_state=0;game.step(state,status);memory[0x1395E1]=1;clear();hero_state=63;game.step(state,status);require(at_x()==344.8f);
     game.skip_clank_on=false;hero_state=0;memory[0x1395E1]=0;clear();status.level=level;game.step(state,status);}
    // Endako's apartment: its location (31 here; 30 is the game's) checked here with no Swingshot,
    // playing for 30 ticks, puts the hero on the Swingshot course's end pad for 3 ticks; with the
    // Swingshot (a new visit), he stays.
    {const int level=status.level;const uint32_t pos=relocate(0x189EA0u);
     auto at_x=[&]{float x;std::memcpy(&x,memory.at(pos),4);return x;};
     auto clear=[&]{std::memset(memory.at(pos),0,12);};
     const uint8_t swing=memory[0x1A7AF8+13];
     status.level=3;hero_state=0;clear();game.step(state,status);
     game.item_give(20);
     for(int k=0;k<30;++k){game.step(state,status);require(at_x()==0.0f);}
     memory[0x1A7AF8+13]=0;
     game.step(state,status);require(at_x()==356.66f);
     for(int k=0;k<2;++k){clear();game.step(state,status);require(at_x()==356.66f);}
     clear();game.step(state,status);require(at_x()==0.0f); // 3 ticks, then left
     status.loads++;game.step(state,status);memory[0x1A7AF8+13]=1;game.item_give(20);            // a new visit, the Swingshot owned
     for(int k=0;k<40;++k){game.step(state,status);require(at_x()==0.0f);}
     memory[0x1A7AF8+13]=swing;status.level=level;game.step(state,status);}
    // Ship Shack buttons: the text read as the item randomizer's; hold L1+R1+L2+R2, press Start,
    // and the next step flies to the Ship Shack, Start kept from the game until let go.
    {rac2ap::ShackButtons keys;
     require(keys.parse("L1+R1+L2+R2+Start")&&keys.held==0x0F00&&keys.press==0x0008);
     require(keys.parse(" l1 + Cross ")&&keys.held==0x0400&&keys.press==0x4000);
     require(keys.parse("Off")&&keys.press==0&&keys.parse("")&&keys.press==0);
     require(!keys.parse("Start")&&!keys.parse("L1+L1")&&!keys.parse("L1+Jump")&&!keys.parse("L1+")&&keys.press==0);
     const int level=status.level;status.level=3;game.step(state,status);travel=-1;
     auto report=[&](uint16_t down,uint8_t* out){uint16_t raw=static_cast<uint16_t>(~down);out[0]=static_cast<uint8_t>(raw);out[1]=static_cast<uint8_t>(raw>>8);};
     uint8_t pad[20]={};std::memset(pad,0xFF,sizeof pad);
     report(0x0F00,pad);game.shack_pad(pad,20);                  // held
     report(0x0F08,pad);pad[6]=0xFF;game.shack_pad(pad,20);      // Start pressed
     require((pad[0]&0x08)!=0); // Start hidden from the game
     report(0x0F08,pad);game.shack_pad(pad,20);require((pad[0]&0x08)!=0); // still held: still hidden
     game.step(state,status);require(travel==24);travel=-1;
     report(0x0F00,pad);game.shack_pad(pad,20);report(0x0F08,pad);game.shack_pad(pad,20);
     report(0x0008,pad);game.shack_pad(pad,20);game.step(state,status);require(travel==24);travel=-1; // a second press
     report(0x0000,pad);game.shack_pad(pad,20);report(0x0008,pad);game.shack_pad(pad,20);require((pad[0]&0x08)==0); // Start alone: the game's
     game.step(state,status);require(travel==-1);
     report(0x0F00,pad);game.shack_pad(pad,20);report(0x0F01,pad);game.shack_pad(pad,20); // the old Select: nothing
     game.step(state,status);require(travel==-1);
     status.level=24;game.step(state,status);report(0x0F00,pad);game.shack_pad(pad,20);report(0x0F08,pad);game.shack_pad(pad,20);
     game.step(state,status);require(travel==-1); // at the Ship Shack: nothing
     status.level=level;game.step(state,status);}
    // Clank's part of Endako done here with neither pack: on the pad by Slim Cognito's ship for 3 ticks,
    // not in a scene; done before this visit, or with
    // the Thruster-Pack then the Heli-Pack received (the inventory is the receipts'), he stays.
    {const int level=status.level;const uint32_t pos=relocate(0x189EA0u),done=0x1395C0u;
     auto at_x=[&]{float x;std::memcpy(&x,memory.at(pos),4);return x;};
     auto clear=[&]{std::memset(memory.at(pos),0,12);};
     const uint8_t was=memory[done];
     status.level=3;
     for(int c=0;c<4;++c){
        if(c==2)state["items"].push_back({{"item",2}});
        if(c==3)state["items"].push_back({{"item",1}});
        memory[done]=c==1;status.loads++;hero_state=97;clear();
        for(int k=0;k<3;++k)game.step(state,status);
        require((memory[0x1A7AF8+3]!=0)==(c>=2)&&(memory[0x1A7AF8+2]!=0)==(c==3));
        memory[done]=1;
        for(int k=0;k<40;++k){game.step(state,status);require(at_x()==0.0f);}
        hero_state=0;
        for(int k=0;k<30;++k){game.step(state,status);require(at_x()==0.0f);}
        for(int k=0;k<3;++k){clear();game.step(state,status);require(at_x()==(c==0?295.79f:0.0f));}
        clear();game.step(state,status);require(at_x()==0.0f);
     }
     memory[done]=was;status.level=level;game.step(state,status);}
    {   // The connection lost in play: said for three seconds, and again once it is back.
        const int frames=pal_fixture?150:180;
        for(int i=0;i<4000&&!notice_text.empty();++i)game.step(state,status); // the items named before it
        state["connected"]=false;state["error"]="The connection to the server was lost; reconnecting";
        game.step(state,status);require(game.active());
        require(notice_text=="Archipelago: The connection to the server was lost; reconnecting");
        for(int i=0;i<frames;++i)game.step(state,status);
        require(notice_text.empty());
        state["connected"]=true;state["error"]="";game.step(state,status);
        require(notice_text.rfind("Archipelago: connected as",0)==0);
    }
    int health=10;std::memcpy(memory.at(0x18C2EC),&health,4);
    state["death_events"]=json::array({{{"time",123.0}}});game.step(state,status);
    require(word(0x18C2EC)==0&&game.journal.deaths.count(123.0));
    std::memcpy(memory.at(0x18C2EC),&health,4);game.step(state,status);require(word(0x18C2EC)==10);
    {   // The victory conditions: all of the seed's. The Protopet beaten is kept in the save.
        const auto fresh=metadata;const auto items=state["items"];
        const auto again=[&](const json& goals){metadata=fresh;state["items"]=items;state["options"]["victory_conditions"]=goals;
            game.changed_save();status.level=20;victory=false;game.step(state,status);require(!game.journal.goal);};
        const auto give=[&](int id){state["items"].push_back({{"item",id}});game.step(state,status);};
        const json native=json::parse(kNativeData);
        const auto count_of=[&](int id){const auto& got=game.journal.applied;return static_cast<int>(std::count(got.begin(),got.end(),id));};
        again({"Get all Platinum Bolts"});
        for(int have=count_of(301);have<40;++have){require(!game.journal.goal);give(301);}
        require(game.journal.goal&&!game.journal.protopet);
        for(const char* goal:{"Get all Weapons","Get all Gadgets"}){
            again({goal});
            for(const auto& id:native["goals"][goal])if(!count_of(id)){require(!game.journal.goal);give(id);}
            require(game.journal.goal&&!game.journal.protopet);
        }
        {   // An item only the Protopet holds: given once he is beaten, once, and kept in the save.
            again({"Get all Weapons"});
            const auto kept_scouts=state["scouts"],kept_active=state["active_locations"];
            const int lost=[&]{for(const auto& id:native["goals"]["Get all Weapons"])if(!count_of(id))return id.get<int>();return 0;}();
            require(lost>0);
            json pool=json::array();
            for(const char* all:{"Get all Weapons","Get all Gadgets"})for(const auto& id:native["goals"][all])if(id!=lost)pool.push_back(id);
            for(int id=201;id<=220;++id)pool.push_back(id);
            for(int k=0;k<20;++k)pool.push_back(301);
            for(int k=0;k<10;++k)pool.push_back(302);
            for(int id:{303,303,303,401,401})pool.push_back(id);
            for(const auto& id:native["goals"]["Get all Weapons"])if(id!=lost&&!count_of(id))give(id);
            for(std::size_t k=0;k<pool.size();++k){
                const std::string at=std::to_string(1000+k);
                state["scouts"][at]={{"item",pool[k]},{"location",1000+k},{"player",1}};}
            json only=json::object(),active=json::array();
            for(std::size_t k=0;k<pool.size();++k){only[std::to_string(1000+k)]=state["scouts"][std::to_string(1000+k)];active.push_back(1000+k);}
            state["scouts"]=only;state["active_locations"]=active;state["solo"]=true;
            game.step(state,status);require(!count_of(lost)&&game.journal.extra.empty()&&!game.journal.goal);
            victory=true;game.step(state,status);victory=false;game.step(state,status);
            require(game.journal.protopet&&game.journal.extra==std::vector<int>{lost}&&game.journal.goal);
            int32_t weapon=0;for(const auto& row:native["items"])if(row["id"]==lost)weapon=row["game_value"];
            require(memory[0x1A7AF8+weapon]==1);
            const auto after=metadata;for(int k=0;k<5;++k)game.step(state,status);require(game.journal.extra.size()==1);
            game.changed_save();game.step(state,status);require(game.journal.extra==std::vector<int>{lost}&&metadata==after);
            state["scouts"]=kept_scouts;state["active_locations"]=kept_active;state.erase("solo");
        }
        again({"Defeat the Mutated Protopet","Get all Platinum Bolts"});
        victory=true;game.step(state,status);require(game.journal.protopet&&!game.journal.goal);
        victory=false;game.changed_save();game.step(state,status);require(game.journal.protopet&&!game.journal.goal);
        for(int have=count_of(301);have<40;++have)give(301);
        require(game.journal.goal);
        again({"Defeat the Mutated Protopet"});
    }
    victory=true;game.step(state,status);require(game.journal.goal);
    state["connected"]=true;state["identity"]["seed"]="foreign";
    bool rejected=false;try{game.step(state,status);}catch(const std::exception&){rejected=true;}
    require(rejected&&!game.active());require(decision(OPENRAC_PLAY_QUERY_CHALLENGE_AVAILABLE,0,1)==0);require(decision(OPENRAC_PLAY_QUERY_ITEM_RESPAWN,1,0)==1);int before=grants;game.item_give(36);require(grants==before);
    std::cout<<"actual adapter: receipts, currency, virtual counts, NPC saves, rollback and foreign saves passed\n";
}

