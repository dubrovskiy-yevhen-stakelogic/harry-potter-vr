#include "hpvr/quest_vertex_layout.h"
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>
struct Clip {unsigned first_vertex=0;float duration=1;unsigned frame_count=1;};
struct Actor {std::map<std::string,Clip> clips;std::string active_clip="idle";unsigned vertex_count=3;};
struct Pickup {unsigned first=0,count=3,frames=1;};
struct SpawnedPickup {int actor_reference=0;unsigned first=0,count=3,frames=1;};
struct Mirror {std::pair<unsigned,unsigned> water_draw{};};
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
int main(){try{
    using hpvr::quest::ValidateAnimatedVertexLayout;
    std::vector<Actor> actors{{{{"idle",{12,1,2}}},"idle",3}};
    std::vector<Pickup> pickups{{18,3,2}};
    Check(ValidateAnimatedVertexLayout(actors,pickups,12,24),"original cache layout");
    pickups.push_back(pickups[0]);
    Check(ValidateAnimatedVertexLayout(actors,pickups,12,24),"animated pickups may share one range");
    pickups[1].frames=1;pickups[1].count=6;
    Check(!ValidateAnimatedVertexLayout(actors,pickups,12,24),"a still pickup owns its range");
    {   // A repeated SpawnThingy bean draws its own spawner's first bean; nothing else still may share.
        namespace chest=hpvr::quest::chest;
        const std::vector<SpawnedPickup> cooked{{chest::SpawnedPickup(3941),18,3},{chest::SpawnedPickup(500),21,3}};
        const auto with=[&](std::initializer_list<SpawnedPickup> more){auto all=cooked;all.insert(all.end(),more);
            return ValidateAnimatedVertexLayout(actors,all,12,24);};
        Check(with({})&&with({{chest::SpawnedPickup(3941,1),18,3}}),"a repeated spawner bean shares its first bean's range");
        Check(with({{chest::SpawnedPickup(3941,1),18,3},{chest::SpawnedPickup(3941,2),18,3},{chest::SpawnedPickup(500,1),21,3}}),"several repeats");
        Check(!with({{chest::SpawnedPickup(3941,1),21,3}}),"a repeat cannot draw another spawner's bean");
        Check(!with({{chest::SpawnedPickup(3941,1),18,6}})&&!with({{chest::SpawnedPickup(3941,1),19,2}}),"a repeat draws the whole range");
        Check(!with({{chest::SpawnedPickup(600,1),18,3}}),"a repeat without its first bean");
        Check(!with({{chest::SpawnedPickup(3941),18,3}})&&!with({{77,18,3}}),"other still pickups own their range");
    }
    pickups.pop_back();
    actors[0].clips.emplace("knockback",Clip{24,2,3});
    Check(ValidateAnimatedVertexLayout(actors,pickups,12,33),"recovered clips after pickups");
    actors[0].active_clip="knockback";
    Check(ValidateAnimatedVertexLayout(actors,pickups,12,33),"active recovered clip");
    std::vector<Mirror> mirrors{{{0,0}},{{33,6144}}};
    Check(hpvr::quest::ValidateRuntimeVertexLayout(actors,pickups,mirrors,12,6177),"water tail after recovered animation clips");
    Check(!ValidateAnimatedVertexLayout(actors,pickups,12,6177),"reproduces previous water layout rejection");
    mirrors[1].water_draw={34,6144};
    Check(!hpvr::quest::ValidateRuntimeVertexLayout(actors,pickups,mirrors,12,6178),"water gap rejected");
    mirrors[1].water_draw={30,6144};
    Check(!hpvr::quest::ValidateRuntimeVertexLayout(actors,pickups,mirrors,12,6174),"water overlap rejected");
    mirrors[1].water_draw={33,6143};
    Check(!hpvr::quest::ValidateRuntimeVertexLayout(actors,pickups,mirrors,12,6176),"partial water triangle rejected");
    mirrors[1].water_draw={33,6144};
    Check(!hpvr::quest::ValidateRuntimeVertexLayout(actors,pickups,mirrors,12,6176),"water outside buffer rejected");
    mirrors.clear();
    Check(hpvr::quest::ValidateRuntimeVertexLayout(actors,pickups,mirrors,12,33),"levels without water unchanged");
    Check(!ValidateAnimatedVertexLayout(actors,pickups,12,32),"outside vertex buffer");
    Check(!ValidateAnimatedVertexLayout(actors,pickups,12,34),"unclaimed tail");
    actors[0].clips["knockback"].first_vertex=25;
    Check(!ValidateAnimatedVertexLayout(actors,pickups,12,34),"gap");
    actors[0].clips["knockback"].first_vertex=21;
    Check(!ValidateAnimatedVertexLayout(actors,pickups,12,30),"partial pickup overlap");
    actors[0].clips["knockback"].first_vertex=18;
    Check(!ValidateAnimatedVertexLayout(actors,pickups,12,33),"same start as pickup");
    actors[0].clips["knockback"]={24,2,3};
    actors[0].active_clip="missing";
    Check(!ValidateAnimatedVertexLayout(actors,pickups,12,33),"missing active clip");
    actors[0].active_clip="idle";
    actors[0].clips["knockback"].duration=std::numeric_limits<float>::quiet_NaN();
    Check(!ValidateAnimatedVertexLayout(actors,pickups,12,33),"invalid duration");
    actors[0].clips["knockback"]={24,2,0};
    Check(!ValidateAnimatedVertexLayout(actors,pickups,12,24),"empty clip");
    Check(!ValidateAnimatedVertexLayout(actors,pickups,33,12),"inverted bounds");
    std::cout<<"VERTEX_LAYOUT=PASS\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
