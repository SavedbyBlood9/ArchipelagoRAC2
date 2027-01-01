// SPDX-License-Identifier: MIT
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>
#include "openrac/openrac_mod.h"
#include "bridge.hpp"
#include "journal.hpp"
#include "ship_shack_buttons.hpp"

namespace rac2ap {
class Runtime {
public:
    Runtime(const openrac_api* api,openrac_mod* mod,Bridge& bridge);
    // Show what locations give (show_rewards): off, the game's own words (Text_ById not taken).
    bool show_rewards=true;
    // Boldan Nanotech at any hour (boldan_nanotech_any_hour): the boost by Boldan's clock tower shown
    // on an odd hour too.
    bool boldan_any_hour=false;
    // The launcher's Remove Arena Rewards Degradation and Challenge Mode Bolt Rewards.
    bool arena_rewards_full=false,challenge_bolts=false;
    // Reward models (reward_models): the model of what a location gives at its pickup and in the
    // vendors' menus (reward_models.h); off, the game's own models.
    bool reward_models=true;
    // Item puzzles (item_puzzles): an Electrolyzer or Infiltrator puzzle the player starts is won at once.
    bool item_puzzles_on=false;
    // Skip Clank sections (skip_clank_sections): Clank, on Endako or Aranos Prison, is put at his section's end.
    bool skip_clank_on=false;
    // Raritanium Multiplier (raritanium_multiplier, 1 to 30): each Raritanium the game adds counts
    // that many times; 1, the game's own.
    int raritanium_multiplier=1;
    // Ship Shack buttons (ship_shack_buttons, as the item randomizer's): hold all but the last, press
    // the last, to fly to the Ship Shack; "Off" turns it off.
    std::string ship_shack_buttons="L1+R1+L2+R2+Start";
    void shack_pad(uint8_t* report,int size);
    void raritanium_tick(const openrac_play_status& st);
    int reward_model(int kind,int level,int key);
    void boldan_show();
    void (*boldan_clock_)(uint32_t)=nullptr;
    // The arenas' prize (Arena_Prize) and the item in their menu's times won's box (extra_arena_challenge_locations).
    int32_t (*arena_prize_)(int32_t)=nullptr;
    int32_t arena_prize(int32_t challenge);
    int arena_location(int challenge)const;
    void arena_win_back();
    std::string box_scroll(const std::string& name,uint32_t font,unsigned ticks)const;
    void prize_uncut();
    void prize_cut(uint32_t first,uint32_t second);
    int arena_words_=0,arena_box_=-1,box_location_=-1;uint32_t arena_win_=0;unsigned box_seen_=0,box_since_=0;
    ~Runtime();
    void fault(const std::string& reason);
    std::string server_name,slot_name; // the settings, for the connection's line
    void install();
    void tick();
    void step(const json& state,const openrac_play_status& status);
    void changed_save();
    void item_give(int id);
    int item_equip(int id);
    void planet_unlock(int level);
    bool planet_open(int planet)const;
    uint32_t open_planets()const;
    void vendor_refresh();
    uint32_t vendor_planets_=0;
    void reward_trigger(uint32_t moby);
    void arena_pad(const uint8_t* report,int size);
    void item_colors(int32_t id,uint32_t first,uint32_t second,uint32_t tint);
    void hero_update();
    // Checks not in the pool yet (check_hooks.cpp): their hooks only say in the log what they saw.
    void checks_install();
    void checks_tick(const openrac_play_status& st);
    void check_seen(const std::string& what);
    void check_race(int32_t course);
    void check_arena(const char* where,int32_t challenge);
    uint32_t check_crystals()const;
    void check_crystal(uint32_t before);
    void check_mods(uint8_t* out)const;
    void check_mod_bought(const uint8_t* before);
    void check_ship_bought(uint32_t before);
    int check_record(int32_t item)const;
    void check_upgrade(int32_t item,int before);
    void check_nanotech();
    int nanotech_levels_=-1;
    unsigned nanotech_loads_=~0u;
    void thruster_worn();
    // The texts of what a location gives (Text_ById): a vendor's slot, a giver's sale, a spaceship
    // challenge's reward, named as its scouted item.
    int32_t text(int32_t id);
    int32_t (*text_)(int32_t)=nullptr;
    int32_t (*text_game_)(int32_t)=nullptr;
    int text_slot_=0,challenge_case_=-1,won_location_=-1,won_level_=-1;
    unsigned arena_seen_=~0u; // the frame an arena's challenge menu was last on screen
    const std::vector<int>* text_giving_=nullptr;
    const char* text_of(int32_t id);
    int32_t armor_text(int32_t id);
    int32_t text_put(const std::string& text);
    int32_t text_put_long(const std::string& text);
    std::string box_lines(const std::string& text,const std::string& next)const;
    const uint8_t* box_glyphs()const;
    int32_t text_put_wide(const std::string& text,int slots);
    int32_t item_text_id(int item,int field)const;
    bool location_open(int location)const;
    // `painted`: the item in its colour (item_color); without, as it is.
    std::string location_reward(int location,bool painted=true);
    char item_color(int id,int flags,bool own)const;
    int32_t got_text(int location);
    void check(int location);
    struct Elevator{uint32_t base=0,moby=0,vars=0,count=0;int uid=-1;uint8_t state=0,a=0,b=0,nibble=0;int32_t x9c=0;
        bool same(const Elevator& o)const{return state==o.state&&x9c==o.x9c&&a==o.a&&b==o.b&&nibble==o.nibble;}};
    std::vector<uint8_t> triggers_take(uint32_t base,uint32_t count)const;
    bool moby_pool(uint32_t& first,uint32_t& count)const;
    bool elevator_of(uint32_t inventor,Elevator& e)const;
    void elevator_read(Elevator& e)const;
    void elevator_put(const Elevator& e);
    void (*hero_)(void)=nullptr;
    void progression();
    bool upgrade_due(int item);
    void collection_progress();
    int platinum_count();
    void serialize(unsigned out);
    void new_game();
    void dynamo_scene_ready(uint32_t pickup);
    void giver(void(*original)(uint32_t),uint32_t moby,const std::vector<int>& items,bool parts=false,int mode=0);
    void count_kill(uint32_t moby,int32_t type);
    void vendor(int32_t hide_unowned);
    int vendor_price();
    // The armor worn, and the Armor Upgrades received.
    int armor_worn()const;
    int next_armor()const;
    void wear_armor(int armor);
    void play_query(openrac_play_query& query);
    Journal journal;
    bool active() const { return enabled_; }
    // Each tick, after step: an arena's item hidden from Maktar's and Joba's level starts.
    void landing_hide(const openrac_play_status& st);
    void platinum_quick(int level);
private:
    ShackButtons shack_;bool shack_pending_=false;int phase_=-1;
    const openrac_api* api_;
    openrac_mod* mod_;
    Bridge& bridge_;
    json data_,options_,identity_;
    json waiting_identity_;bool waiting_revisit_=false; // the room's, while no save is bound
    bool enabled_=false, fresh_=false, giving_=false, error_=false;
    unsigned loads_=~0u,frames_=0;
    int level_=-1;
    // Maktar's arena: the tick count, when Triangle and Cross went down, the last buttons, and the
    // Electrolyzer challenge's win byte while it reads 0 (-1: not held).
    unsigned arena_ticks_=0,arena_triangle_=0x80000000u,arena_cross_=0x80000000u;
    uint8_t arena_buttons_=0xFF,arena_moves_=0xFF;
    int arena_held_=-1;
    unsigned arena_told_=~0u;
    int arena_state();
    void arena_release();
    void arena_check();
    // Joba's Infiltrator locks, open (the level's moby array as a giver's update in this load had it).
    void joba_locks(const openrac_play_status& st);
    void item_puzzles(const openrac_play_status& st);
    // Maktar's taxi to the arena, kept until both bridges' Electrolyzer puzzles are solved.
    bool maktar_bridges_solved();
    void maktar_taxi(const openrac_play_status& st);
    bool hero_dying();
    void clank_skip(const openrac_play_status& st);
    int clank_skip_ticks_=0,clank_skip_level_=-1;
    void endako_apartment(const openrac_play_status& st);
    bool endako_done_=false;int endako_ticks_=-1;
    void endako_clank_end(const openrac_play_status& st);
    void pad_tick(const openrac_play_status& st,int& ticks,int a,int b,const float* pad,const char* line);
    int clank_end_done_=-1,clank_end_ticks_=-1;uint32_t clank_end_loads_=0xFFFFFFFFu;
    int32_t raritanium_last_=-1;unsigned raritanium_loads_=~0u;
    bool planet_listed(int planet)const;
    void map_unique();
    void thief_trip(const openrac_play_status& st);int thief_from_=-1;
    void parts_tick(const openrac_play_status& st);unsigned parts_loads_=~0u;int parts_level_=-1;bool parts_playing_=false;
    int got_location(const char* text);std::set<int> got_here_;int got_bolt_=-1,got_boost_=-1;
    uint32_t moby_base_=0;unsigned moby_base_loads_=~0u;
    void arena_restore();
    uint32_t race_cut_[2]={};int race_cut_level_=-1;bool arena_cut_=false;
    bool landing_hidden_=false;uint8_t landing_real_=0;int landing_item_=-1,landing_from_=-1,landing_ticks_=0;uint32_t landing_loads_=~0u;
    std::string last_status_;
    int notice_frames_=0; // frames left before the line at the top of the screen is cleared
    // The room's line there, as the Ratchet & Clank Archipelago mod's: connected, refused, lost. While the
    // campaign cannot be played for it, it stays.
    std::string connection_line_,fault_;bool notice_held_=false;
    void notice(const std::string& line);
    // The items received, still to be named there (each with how many), and the ones named now.
    // `verb`: Received, Found or Sent. `who`: the other player, or empty. `location`: the one a found or
    // sent item was at, which the game's own text may have named already (announced_).
    struct Note{std::string verb,name,who;char color;int count,location;unsigned from;};
    std::vector<Note> got_items_,got_shown_;std::set<int> announced_;
    void got_item(const std::string& name,int id);
    void sent_item(int location);
    void add_note(const Note& note);
    std::string note_line(std::size_t& taken,std::size_t most,bool painted)const;
    // The game's own message box (its skill points'): its text and the frames it has left.
    uint32_t message_box()const;bool message_put(const std::string& text,int frames);
    std::string message_text_,message_now_;int message_frames_=0,message_again_=0;unsigned message_tick_=0;
    json receiving_; // the room's row of the item being given
    void show_received(int phase);
    void protopet_gives(const json& state);bool protopet_looked_=false;
    void connection_notice(const json& state);
    std::set<int> active_locations_;
    std::map<int,json> items_;
    std::map<int,int> item_locations_,planet_locations_;
    struct View { uint32_t address; uint8_t real,shown; int location; };
    std::vector<View> views_;
    void (*give_)(int32_t)=nullptr;
    int32_t (*equip_)(int32_t)=nullptr;
    void (*unlock_)(int32_t)=nullptr;
    void (*progress_)(void)=nullptr;
    void (*trigger_)(uint32_t)=nullptr;
    void (*colors_)(int32_t,uint32_t,uint32_t,uint32_t)=nullptr;
    void (*upgrade_message_)(int32_t)=nullptr;     // help_show_message_for_id
    void (*set_message_)(int32_t,int32_t)=nullptr;  // value_set_entry_by_index
    void upgrade_message(int item);
    int32_t (*platinum_)(void)=nullptr;
    void (*serialize_)(uint32_t)=nullptr;
    void (*new_game_)(void)=nullptr;
    void (*kill_)(uint32_t,int32_t)=nullptr;
    void (*levelup_)(int32_t)=nullptr;
    int decoy_ammo_=-1;
    bool record_due(int item,int record);int held_upgrade();bool game_upgrade(int item); // Extended Weapon Progression's held weapon
    int held_item_=-1,held_record_=-1;
    std::set<double> seen_deaths_;
    bool was_alive_=true,remote_death_=false;
    unsigned death_id_=0;
    void (*vendor_)(int32_t)=nullptr;
    int32_t (*price_)(void)=nullptr;
    json scouts_;
    uint32_t address(const char* key) const;
    uint32_t memory_address(uint32_t primary) const;
    uint8_t read8(uint32_t addr) const;
    void write8(uint32_t addr,uint8_t value);
    int32_t read32(uint32_t addr) const;
    void write32(uint32_t addr,int32_t value);
    void checkpoint();
    void status(const std::string& text);
    int count(int item) const;
    void coords_hold(int level);void terminal_hold(int level);bool in_terminal_room();bool terminal_room_=false;
    void jamming_hold(int level);
    void booth_hold(int level);bool by_booth();
#ifdef OPENRAC_UI_LIST
public:
    void item_log(int page);
private:
#endif
    void silo_hold(const openrac_play_status& st);int silo_from_=-1,silo_ticks_[4]={};uint32_t silo_loads_=~0u;
    void give(int item);
    void receive(const json& state);
    void scan();
    void initialize();
    void apply_options();
    void victory();
    bool prizes_raised() const;
    void raise_prizes();
    void crystal_sale(const openrac_play_status& st);
    int32_t crystal_offer(int32_t id);
    int sale_crystals_=0;int32_t sale_bolts_=0;unsigned sale_loads_=~0u;
    void publish();
    void deaths(const json& state,const openrac_play_status& status);
    void view(uint32_t addr,uint8_t shown,int location=-1);
    void restore_views(std::size_t base);
};
}
