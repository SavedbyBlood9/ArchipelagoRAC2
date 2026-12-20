// SPDX-License-Identifier: MIT
#pragma once
#include <cctype>
#include <cstdint>
#include <string>

namespace rac2ap {
// The Ship Shack buttons (ship_shack_buttons): "L1+R1+L2+R2+Start" holds every button but the last
// and travels when the last is pressed; "Off" or nothing turns the shortcut off. A pad report's first
// two bytes are the buttons, a bit each, 0 while held; its bytes 6 to 17 their pressures.
struct ShackButtons{
    uint16_t held=0,press=0; // press 0: off
    uint16_t last=0;         // the buttons down at the last report
    bool swallow=false;      // the press is kept from the game until it is let go

    // False for text that names no buttons (an unknown name, one twice, a single button).
    bool parse(const std::string& text){
        static const char* const names[16]={"SELECT","L3","R3","START","UP","RIGHT","DOWN","LEFT",
                                            "L2","R2","L1","R1","TRIANGLE","CIRCLE","CROSS","SQUARE"};
        held=press=last=0;swallow=false;
        std::string word;uint16_t all=0,newest=0;int count=0;
        auto take=[&]()->bool{
            if(word.empty())return false;
            uint16_t bit=0;for(int i=0;i<16;++i)if(word==names[i])bit=static_cast<uint16_t>(1u<<i);
            if(!bit||(all&bit))return false;
            all|=bit;newest=bit;++count;word.clear();return true;
        };
        for(char c:text){
            if(c=='+'){if(!take())return false;continue;}
            if(!std::isspace(static_cast<unsigned char>(c)))word+=static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        if(count==0&&(word.empty()||word=="OFF"))return true; // off
        if(!take()||count<2)return false;
        press=newest;held=static_cast<uint16_t>(all&~newest);
        return true;
    }
    // One report of pad 1: true once when the last button is pressed with the others held, as
    // `allowed` lets it; that press and its pressure are then hidden from the game until let go.
    bool report(uint8_t* bytes,int size,bool allowed){
        if(size<2){last=0;swallow=false;return false;}
        const uint16_t down=static_cast<uint16_t>(~(bytes[0]|(bytes[1]<<8)));
        const bool now=allowed&&press&&(down&held)==held&&(last&held)==held&&(down&press)&&!(last&press);
        last=down;
        if(now)swallow=true;
        if(!(down&press))swallow=false;
        if(swallow){
            bytes[0]|=static_cast<uint8_t>(press);bytes[1]|=static_cast<uint8_t>(press>>8);
            // The pressure bytes, in the report's order: Right, Left, Up, Down, Triangle, Circle,
            // Cross, Square, L1, R1, L2, R2.
            static const int order[12]={5,7,4,6,12,13,14,15,10,11,8,9};
            for(int i=0;i<12&&6+i<size;++i)if(press==(1u<<order[i]))bytes[6+i]=0;
        }
        return now;
    }
};
}
