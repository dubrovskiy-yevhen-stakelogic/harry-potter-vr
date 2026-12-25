#define HPVR_QUEST_CPU_ONLY
#include "../../../android/app/src/main/cpp/quest_scene.cpp"
namespace hpvr::quest {
#include "../../../android/app/src/main/cpp/quest_pickup_landing.inl"  // runtime-only in quest_scene.cpp
}  // namespace hpvr::quest
#include <iostream>
#include <stdexcept>

using namespace hpvr::quest;
namespace {
void Check(bool value,const char* message){if(!value)throw std::runtime_error(message);}
CollisionTriangle Triangle(std::array<float,3> a,std::array<float,3> b,std::array<float,3> c){
    CollisionTriangle result;result.vertices={a,b,c};result.minimum=result.maximum=a;
    for(const auto& point:result.vertices)for(unsigned axis=0;axis<3;++axis){
        result.minimum[axis]=std::min(result.minimum[axis],point[axis]);result.maximum[axis]=std::max(result.maximum[axis],point[axis]);
    }
    NormalizeVector(CrossVector(SubtractVector(b,a),SubtractVector(c,a)),&result.normal);
    return result;
}
}
int main(){try{
    ChallengeProp vase;vase.reference=12;vase.first=10;vase.count=30;vase.breakable=true;vase.broken_first=100;vase.broken_count=18;
    Check(ChallengePropDrawRange(vase,false,0)==std::pair<std::uint32_t,std::uint32_t>{10,30},"unbroken vase uses intact mesh");
    Check(ChallengePropDrawRange(vase,true,0)==std::pair<std::uint32_t,std::uint32_t>{100,18},"broken vase leaves original remaining model");
    ChallengeProp cauldron;cauldron.reference=14;cauldron.first=20;cauldron.count=60;cauldron.cauldron=true;
    cauldron.animation_first=200;cauldron.animation_frames=68;cauldron.animation_duration=68.0F/30;
    cauldron.settled_first=5000;cauldron.settled_frames=5;cauldron.settled_duration=5.0F/30;
    cauldron.activation_time=0;
    ProgressSave progress;std::vector<ChallengeProp> sources{cauldron};
    Check(!ChallengeRewardsReady(sources,14,progress),"unhit cauldron has no rewards");
    RememberChallengeEvent(progress,14);
    Check(!ChallengeRewardsReady(sources,14,progress),"reward waits for cauldron finish animation");
    Check(ChallengePropDrawRange(cauldron,true,0).first==200,"cauldron begins at first tip frame");
    cauldron.activation_time=cauldron.animation_duration*.5F;
    Check(ChallengePropDrawRange(cauldron,true,0).first==200+34*60,"cauldron tips through authored frames");
    cauldron.activation_time=cauldron.animation_duration;sources[0]=cauldron;
    Check(ChallengeRewardsReady(sources,14,progress),"beans release only after tipover completes");
    Check(ChallengePropDrawRange(cauldron,true,0).first==5000,"completed cauldron stays tipped");
    Check(ChallengePropDrawRange(cauldron,true,1.0F/30).first==5060,"settled cauldron loops authored tipped clip");
    ChallengeProp book;book.reference=16;book.savebook=true;book.first=90;book.count=30;
    Check(ChallengePropDrawRange(book,false,0).second==30&&ChallengePropDrawRange(book,true,0).second==0,"touched book is consumed in completed checkpoint state");
    Check(std::abs(ChallengePropOffset(book,0)[1]-.10F)<.00001F,"savebook preserves authored bob baseline");
    Check(std::abs(ChallengePropOffset(book,3.1415926535F/16)[1]-.13F)<.00001F,"savebook uses original bob amplitude and speed");

    ChallengeProp source;source.minimum={-.5F,0,-.5F};source.maximum={.5F,1,.5F};
    std::vector<CollisionTriangle> collision{
        Triangle({.4F,0,-.4F},{.4F,1,-.4F},{.4F,0,.4F}), // Source's own shell.
        Triangle({1,-5,-5},{1,5,-5},{1,-5,5}),Triangle({1,5,-5},{1,5,5},{1,-5,5})};
    Check(ChallengeBeanSweepFraction(collision,source,{0,.5F,0},{.7F,.5F,0})==1,"reward escapes its source collider");
    const auto fraction=ChallengeBeanSweepFraction(collision,source,{0,.5F,0},{2,.5F,0});
    Check(fraction>0&&fraction<.5F,"pickup-radius sweep stops before the world wall");
    BeanDraw bean;bean.source_actor=20;bean.emission={0,.5F,0};bean.position={2,.18F,0};
    PrepareChallengeBeanEmission(bean,source,collision);
    Check(bean.emission_points==17&&bean.position[0]<1,"reward's destination remains on reachable side");
    for(unsigned step=0;step<=100;++step){bean.emission_time=float(step)/100;Check(BeanWorldPosition(bean)[0]<1,"rendered reward path never crosses wall");}
    const std::vector<CollisionTriangle> floors{
        Triangle({-10,0,-10},{10,0,10},{10,0,-10}),Triangle({-10,0,-10},{-10,0,10},{10,0,10}),
        Triangle({-10,5,-10},{10,5,10},{10,5,-10}),Triangle({-10,5,-10},{-10,5,10},{10,5,10})};
    for(const auto* name:{"hprops.woodchest","hprops.hunchbackwitch","hprops.knight","hprops.gregorysmarmy"}){
        ChallengeProp elevated; elevated.name=name;elevated.minimum={-.4F,5,-.4F};elevated.maximum={.4F,7,.4F};
        BeanDraw reward;reward.actor_reference=65;reward.emission={0,6.8F,0};reward.position={0,.18F,0};
        const std::array<float,3> player{0,5.84F,2};
        PrepareChallengeBeanEmission(reward,elevated,floors,&player);
        Check(reward.position[1]>5&&reward.position[1]<5.3F,"reward lands on source storey, not cached lower floor");
        if(RewardStatue(name)||chest::IsChest(name))
            Check(std::hypot(reward.position[0],reward.position[2])>.6F,"statue and chest rewards leave their source");
        for(const auto& point:reward.emission_path)Check(point[1]>=5,"reward path cannot cross the upper floor");
    }
    // A SpawnThingy inside a mesh prop (a closed shell round the spawn
    // point) drops to the floor in front, wherever Harry stands; the floor at the prop's foot is kept.
    {
        const auto box=[](std::array<float,3> lo,std::array<float,3> hi){
            std::vector<CollisionTriangle> out;
            const std::array<std::array<float,3>,8> c{{{lo[0],lo[1],lo[2]},{hi[0],lo[1],lo[2]},{hi[0],hi[1],lo[2]},{lo[0],hi[1],lo[2]},
                {lo[0],lo[1],hi[2]},{hi[0],lo[1],hi[2]},{hi[0],hi[1],hi[2]},{lo[0],hi[1],hi[2]}}};
            for(const auto& f:std::array<std::array<int,4>,6>{{{0,1,2,3},{4,5,6,7},{0,1,5,4},{3,2,6,7},{0,3,7,4},{1,2,6,5}}}){
                out.push_back(Triangle(c[f[0]],c[f[1]],c[f[2]]));out.push_back(Triangle(c[f[0]],c[f[2]],c[f[3]]));}
            return out;};
        auto world=box({-.2F,.8F,-.2F},{.2F,1.2F,.2F});  // the bush mouth round the spawn point
        const auto ground=box({-10,-1.5F,-10},{10,-1,10});world.insert(world.end(),ground.begin(),ground.end());
        ChallengeProp bush;bush.reference=30;bush.name="hprops.dragonbush";bush.minimum={-1,0,-1};bush.maximum={1,2,1};
        BeanDraw bean;bean.actor_reference=chest::SpawnedPickup(31);bean.source_actor=bean.actor_reference;
        bean.emission={0,1,0};bean.position={.6F,-.82F,0};
        const auto source=BeanSpawnerSource(bean,{bush});
        Check(source.spawner_inside&&source.reference==30,"a spawn point inside a mesh prop takes that prop as its source");
        for(const auto& stand:std::array<std::array<float,3>,3>{{{7.5F,0,0},{2.5F,-.2F,0},{-3,1,4}}}){
            auto copy=bean;PrepareChallengeBeanEmission(copy,source,world,&stand);
            Check(std::abs(copy.position[1]-(-1+.18F))<.01F&&std::abs(copy.position[0]-.6F)<.05F,"the bean leaves the shell and lands on the floor");
            Check(copy.emission_path.front()==bean.emission,"it starts at the spawner's Location, not on Harry's line");
        }
        auto lone=BeanSpawnerSource(bean,{});auto copy=bean;PrepareChallengeBeanEmission(copy,lone,world);
        Check(copy.position[1]>.5F,"without the prop the shell still holds it (the old behaviour, now only for real geometry)");
        // A floor at the prop's foot stays solid.
        auto low=bean;low.emission={0,.5F,0};low.position={.3F,.18F,0};
        const auto foot=box({-.9F,-.5F,-.9F},{.9F,0,.9F});  // wholly inside the prop box but for its height
        auto copy2=low;PrepareChallengeBeanEmission(copy2,BeanSpawnerSource(low,{bush}),foot);
        Check(std::abs(copy2.position[1]-.18F)<.01F,"the floor under the prop still holds the bean");
    }
    // A reward thrown off a pillar clears the pillar top before it drops.
    {
        const props::Point start{0,6,0},landing{1.4F,.18F,0};
        const auto pillar=[](const props::Point& a,const props::Point& b){
            for(int i=1;i<=20;++i){const auto p=props::Lerp(a,b,float(i)/20);if(p[0]<.5F&&p[1]<5)return float(i-1)/20;}
            return 1.0F;};
        const auto path=props::BuildEmissionPath(start,landing,pillar,[](const props::Point& p){return props::Point{p[0],.18F,p[2]};});
        Check(std::abs(path.back()[0]-1.4F)<1e-3F&&std::abs(path.back()[1]-.18F)<1e-3F,"the dropped reward reaches the floor beyond the pillar");
    }
    // Jellybean beano, vsize(Location-PlayerHarry.Location)<60 (1.2 m) takes the bean,
    // with no trace; frogs keep their own touch. The vault's ground line also touches.
    {
        BeanDraw bean;bean.kind=0;bean.position={0,-.62F,0};bean.reach=.85F;bean.reach_height=.9F;
        const std::vector<CollisionTriangle> pedestal{Triangle({.3F,-2,-2},{.3F,2,-2},{.3F,-2,2}),Triangle({.3F,2,-2},{.3F,2,2},{.3F,-2,2})};
        const std::array<float,3> beside{.81F,.04F,.0F};  // 0.81 m across, 0.66 m up
        Check(!CanCollectBean(pedestal,beside,BeanWorldPosition(bean),bean.reach,bean.reach_height),"the old cylinder missed the slot bean");
        Check(CanTouchPickup(pedestal,beside,std::nullopt,bean),"a bean 1.04 m from Harry's centre is taken");
        Check(!CanTouchPickup(pedestal,{1.25F,-.62F,0},std::nullopt,bean),"a bean 1.25 m away is not");
        auto frog=bean;frog.kind=1;
        Check(!CanTouchPickup(pedestal,beside,std::nullopt,frog),"frogs keep their own touch");
        const std::optional<std::array<float,3>> lip{std::array<float,3>{.0F,.3F,.5F}};
        Check(!CanTouchPickup({},{0,1.9F,.5F},std::nullopt,bean)&&CanTouchPickup({},{0,1.9F,.5F},lip,bean),"the vault ground line takes a lip bean");
    }
    {   // bronzechest.generateobject: each slot keeps its own retail landing (Lev5_fluffy WoodChest0:
        // card and two frogs), whatever side Harry opens it from; a slot inside the footprint is pushed to radius + .5 m.
        ChallengeProp chest;chest.name="hprops.woodchest";chest.minimum={-.4F,0,-.3F};chest.maximum={.4F,.8F,.3F};
        const std::vector<CollisionTriangle> floor{Triangle({-10,0,-10},{10,0,10},{10,0,-10}),Triangle({-10,0,-10},{-10,0,10},{10,0,10})};
        const std::array<std::array<float,3>,3> cooked{{{-2.1F,.18F,.06F},{-1.4F,.18F,-1.1F},{-.68F,.18F,0}}};
        for(const auto& player:std::array<std::array<float,3>,2>{{{-3,0,0},{0,0,3}}}){
            std::vector<BeanDraw> slots(3);
            for(unsigned i=0;i<3;++i){slots[i].actor_reference=0x20000000+1930*16+int(i);slots[i].kind=i?1U:2U;
                slots[i].emission={0,.6F,0};slots[i].position=cooked[i];PrepareChallengeBeanEmission(slots[i],chest,floor,&player);}
            // Footprint radius .5 m (ring R 1 m): every slot keeps its retail direction at max(d, R + d / 2).
            for(unsigned i=0;i<3;++i){
                const float d=std::hypot(cooked[i][0],cooked[i][2]),reach=std::max(d,1+.5F*d);
                Check(std::abs(slots[i].position[0]-cooked[i][0]*reach/d)<.01F&&std::abs(slots[i].position[2]-cooked[i][2]*reach/d)<.01F,
                      "every slot lands along its retail direction at max(d, R + d / 2)");
            }
            Check(std::abs(slots[0].position[0]+2.1F)<.01F&&std::abs(slots[0].position[2]-.06F)<.01F,"a slot beyond 2 R is its cooked point");
            for(unsigned i=0;i<3;++i)for(unsigned j=i+1;j<3;++j)
                Check(std::hypot(slots[i].position[0]-slots[j].position[0],slots[i].position[2]-slots[j].position[2])>.5F,"chest slots land apart");
            Check(std::abs(slots[1].position[1])<.01F&&std::abs(slots[0].position[1]-.18F)<.01F,"frog sits on the floor, the card hovers");
        }
        {   // the distance grows with d: no slot inside R overtakes one outside it.
            float last=0;
            for(float d=.1F;d<3.F;d+=.1F){
                BeanDraw slot;slot.actor_reference=0x20000000+1930*16;slot.emission={0,.6F,0};slot.position={-d,.18F,0};
                const std::array<float,3> player{0,0,3};PrepareChallengeBeanEmission(slot,chest,floor,&player);
                const float reach=std::hypot(slot.position[0],slot.position[2]);
                Check(reach>last&&reach>=1-.01F,("slot distance is monotonic in d and never inside R: d "+std::to_string(d)).c_str());last=reach;
            }
        }
        auto walled=floor;walled.push_back(Triangle({-1.2F,-5,-5},{-1.2F,-5,5},{-1.2F,5,-5}));walled.push_back(Triangle({-1.2F,5,-5},{-1.2F,-5,5},{-1.2F,5,5}));
        BeanDraw blocked;blocked.actor_reference=0x20000000+1930*16;blocked.emission={0,.6F,0};blocked.position=cooked[0];
        const std::array<float,3> beside{0,0,3};
        PrepareChallengeBeanEmission(blocked,chest,walled,&beside);
        Check(blocked.position[0]>-1.2F&&blocked.position[2]>.5F,"a slot behind a wall falls back to the player's side");
        ChallengeProp ledge=chest;ledge.minimum[1]=2;ledge.maximum[1]=2.8F;
        auto shelf=floor;shelf.push_back(Triangle({-.6F,2,-.6F},{.6F,2,.6F},{.6F,2,-.6F}));shelf.push_back(Triangle({-.6F,2,-.6F},{-.6F,2,.6F},{.6F,2,.6F}));
        BeanDraw off;off.actor_reference=0x20000000+1930*16;off.emission={0,2.6F,0};off.position=cooked[0];
        const std::array<float,3> on_shelf{.5F,2,0};
        PrepareChallengeBeanEmission(off,ledge,shelf,&on_shelf);
        Check(!(std::abs(off.position[0]+2.1F)<.01F),"a slot off the chest's storey is not used");
        {   // a slot on the lip of a ledge is pulled back onto the storey with room around it.
            std::vector<CollisionTriangle> lip{Triangle({-2,0,-10},{10,0,10},{10,0,-10}),Triangle({-2,0,-10},{-2,0,10},{10,0,10}),
                Triangle({-20,-10,-10},{-2,-10,10},{-2,-10,-10}),Triangle({-20,-10,-10},{-20,-10,10},{-2,-10,10})};
            BeanDraw edge;edge.actor_reference=0x20000000+1930*16;edge.emission={0,.6F,0};edge.position={-1.95F,.18F,.06F};
            const std::array<float,3> player{0,0,3};PrepareChallengeBeanEmission(edge,chest,lip,&player);
            const float reach=std::hypot(edge.position[0],edge.position[2]);
            Check(edge.position[0]>=-2+.35F-.01F&&reach>=1-.01F&&std::abs(edge.position[2]/edge.position[0]-.06F/-1.95F)<.01F,
                  "a lip slot keeps its direction, 0.35 m back from the edge and outside the ring");
            BeanDraw open;open.actor_reference=edge.actor_reference;open.emission={0,.6F,0};open.position={-1.95F,.18F,.06F};
            PrepareChallengeBeanEmission(open,chest,floor,&player);
            Check(std::abs(open.position[0]+1.975F)<.01F,"on open floor the same slot is unchanged");
        }
    }
    {   // A released reward keeps its place over any number of restores and over the save.
        const std::vector<CollisionTriangle> floor{Triangle({-10,0,-10},{10,0,10},{10,0,-10}),Triangle({-10,0,-10},{-10,0,10},{10,0,10})};
        const std::array<float,3> player{0,0,3},origin{0,.6F,0};
        for(const auto* name:{"hprops.bronzechest","hprops.knight","hprops.vase","hprops.bronzecauldron"}){
            ChallengeProp source;source.reference=300;source.name=name;source.minimum={-.4F,0,-.3F};source.maximum={.4F,.8F,.3F};
            if(source.name=="hprops.bronzecauldron"){source.cauldron=source.cauldron_tip_valid=true;source.cauldron_mouth={.5F,.4F,0};source.cauldron_direction={1,0,0};}
            ProgressSave p;RememberChallengeEvent(p,300);
            std::vector<BeanDraw> beans(3);
            for(unsigned i=0;i<3;++i){beans[i].actor_reference=0x20000000+300*16+int(i);beans[i].source_actor=300;beans[i].kind=i;
                beans[i].emission=origin;beans[i].position={-.3F*float(i+1),.18F,.2F};}
            const auto cooked=beans;
            Check(resting_rewards::RestingField(beans,p,0).empty(),"nothing thrown yet, nothing written");
            for(auto& bean:beans)PrepareChallengeBeanEmission(bean,source,floor,&player);
            const auto rested=beans;
            for(auto& bean:beans){PrepareChallengeBeanEmission(bean,source,floor,&player);
                Check(bean.position==rested[&bean-beans.data()].position,"the same throw lands on the same spot");}
            // Five faints, then LOAD GAME into freshly cooked pickups.
            for(int restore=0;restore<6;++restore){
                std::istringstream in(resting_rewards::RestingField(beans,p,100));std::string field;in>>std::quoted(field);
                Check(resting_rewards::IsRestingField(field)&&!HasOptionalCheckpointField(in),"one quoted field");
                const auto kept=resting_rewards::ReadResting(field);Check(kept.size()==3,"every released reward is kept");
                if(restore==5)beans=cooked;
                for(unsigned i=0;i<3;++i){Check(resting_rewards::Settle(beans[i],kept,floor),"the bank knows it");beans[i].emission_time=1;
                    Check(beans[i].position==rested[i].position&&BeanWorldPosition(beans[i])==rested[i].position,"it lies exactly where it came to rest");}
                Check(beans[2].card_floor==0,"the card knows its floor");
            }
            // Released after the checkpoint: the container is shut again and throws the reward as the first time.
            for(unsigned i=0;i<3;++i){beans[i].ToSpawn();Check(beans[i].position==cooked[i].position&&beans[i].emission==cooked[i].emission,"back in its slot");
                PrepareChallengeBeanEmission(beans[i],source,floor,&player);Check(beans[i].position==rested[i].position,"thrown again to the same spot");}
            // A taken reward and one whose container is shut are not written; a full bank drops the field, never the save.
            p.collected_beans={beans[0].actor_reference};
            {std::istringstream in(resting_rewards::RestingField(beans,p,0));std::string field;in>>std::quoted(field);const auto kept=resting_rewards::ReadResting(field);
             Check(kept.size()==2&&!kept.contains(beans[0].actor_reference)&&!resting_rewards::Settle(beans[0],kept,floor),"a taken reward is not kept");}
            Check(resting_rewards::RestingField(beans,p,resting_rewards::kBankLimit-10).empty(),"the field never makes the bank too long");
            Check(resting_rewards::RestingField(beans,ProgressSave{},0).empty(),"a shut container keeps nothing");
        }
        for(const auto* bad:{"RESTING1","RESTING1 1","RESTING1 1 5 0 0","RESTING1 1 5 nan 0 0","RESTING1 1 5 9000 0 0","RESTING1 2 5 0 0 0 5 1 1 1","RESTING1 99999 5 0 0 0","OBJECTS1 0 0"})
            Check(resting_rewards::ReadResting(bad).empty(),"a damaged field is ignored as a whole");
        Check(!resting_rewards::IsRestingField("OBJECTS1 0 0")&&!resting_rewards::IsRestingField("RESTING10 0"),"other fields are told apart");
        // The frog of a container opened again after a faint takes the cooked slot, not the bean's last place.
        std::vector<BeanDraw> beans(2);beans[0].actor_reference=random_frogs::FirstSlot(300);beans[0].source_actor=300;beans[0].emission=origin;beans[0].position={-.6F,.18F,.2F};
        beans[1].actor_reference=random_frogs::kModel;beans[1].kind=1;beans[1].position={7,7,7};beans[1].ToSpawn();
        auto fresh=beans;Check(AddRandomFrog(fresh,300),"frog");
        ChallengeProp chest;chest.reference=300;chest.name="hprops.bronzechest";chest.minimum={-.4F,0,-.3F};chest.maximum={.4F,.8F,.3F};
        PrepareChallengeBeanEmission(beans[0],chest,floor,&player);Check(AddRandomFrog(beans,300),"frog again");
        PrepareChallengeBeanEmission(beans[2],chest,floor,&player);PrepareChallengeBeanEmission(fresh[2],chest,floor,&player);
        Check(beans[2].position==fresh[2].position,"the frog lands where it did the first time");
    }
    // Map 5, DragonStatue2: a bDirectional SpawnThingy bean flies the retail throw. It passes through a
    // decoration (props are not BSP: Jellybean has no bBlockActors), lands on the BSP floor in front along the
    // spawner yaw, bounces off a mover, and the same pickup id always lands on the same spot.
    {
        const auto box=[](std::array<float,3> lo,std::array<float,3> hi){
            std::vector<CollisionTriangle> out;
            const std::array<std::array<float,3>,8> c{{{lo[0],lo[1],lo[2]},{hi[0],lo[1],lo[2]},{hi[0],hi[1],lo[2]},{lo[0],hi[1],lo[2]},
                {lo[0],lo[1],hi[2]},{hi[0],lo[1],hi[2]},{hi[0],hi[1],hi[2]},{lo[0],hi[1],hi[2]}}};
            for(const auto& f:std::array<std::array<int,4>,6>{{{0,1,2,3},{4,5,6,7},{0,1,5,4},{3,2,6,7},{0,3,7,4},{1,2,6,5}}}){
                out.push_back(Triangle(c[f[0]],c[f[1]],c[f[2]]));out.push_back(Triangle(c[f[0]],c[f[2]],c[f[3]]));}
            return out;};
        std::vector<CollisionTriangle> world{Triangle({-20,0,-20},{20,0,20},{20,0,-20}),Triangle({-20,0,-20},{-20,0,20},{20,0,20})};
        const std::size_t bsp=world.size();
        const auto statue=box({-.3F,0,-.3F},{.3F,2,.3F});world.insert(world.end(),statue.begin(),statue.end());
        const std::size_t movers=world.size();
        RetailSpawnThrows throws;throws.bsp_triangles=bsp;throws.enabled=true;throws.source_yaw=0;
        spawn_visuals::Spawner thrower;thrower.actor=31;thrower.kind=spawn_visuals::SpawnKind::bean;thrower.directional=true;
        spawn_visuals::Spawner dropper=thrower;dropper.actor=32;dropper.directional=false;
        spawn_visuals::Spawner card=thrower;card.actor=33;card.kind=spawn_visuals::SpawnKind::card;card.directional=false;
        throws.spawners={thrower,dropper,card};
        const auto make=[](std::int32_t spawner,unsigned kind,std::array<float,3> at){
            BeanDraw b;b.kind=kind;b.actor_reference=chest::SpawnedPickup(spawner);b.source_actor=b.actor_reference;b.emission=at;b.position=at;return b;};
        auto bean=make(31,0,{0,1,0});
        RetailThrowFlight flight;
        Check(ThrowSpawnedPickup(bean,throws,world,movers,&flight)&&flight.rested,"a directional SpawnThingy bean is thrown");
        // Yaw 0 = Unreal +X = scene -z; 64..127 uu/s along it, 40 up: it clears the 0.3 m statue and lands on the floor.
        Check(std::abs(bean.position[1]-.18F)<.01F&&bean.position[2]<-.4F&&std::abs(bean.position[0])<.05F,"the bean passes the statue and rests on the floor ahead");
        Check(bean.emission_path.front()==std::array<float,3>{0,1,0}&&bean.emission_path.back()==bean.position,"its path starts at the spawner and ends at rest");
        // The path spans the retail flight (bounces included) and plays over its real time.
        Check(flight.bounces>=2&&flight.seconds>.5F&&bean.emission_seconds==flight.seconds,"the throw plays over its retail flight time, not 1 s");
        {   // emission_path[i] is the flight at span*i/16: the midpoint sample matches the simulated sample.
            const float mid=flight.seconds*.5F*120.0F;const auto j=static_cast<std::size_t>(mid);
            const auto expect=props::Lerp(flight.samples[j],flight.samples[std::min(flight.samples.size()-1,j+1)],mid-float(j));
            Check(std::abs(bean.emission_path[8][0]-expect[0])<1e-4F&&std::abs(bean.emission_path[8][1]-expect[1])<1e-4F&&
                  std::abs(bean.emission_path[8][2]-expect[2])<1e-4F,"the emission path is sampled over the real flight time");
        }
        auto again=make(31,0,{0,1,0});(void)ThrowSpawnedPickup(again,throws,world,movers);
        Check(again.position==bean.position&&RetailThrowRandom(bean.actor_reference)<64,"the same pickup always lands on the same spot");
        auto drop=make(32,0,{2,1,0});
        Check(ThrowSpawnedPickup(drop,throws,world,movers)&&std::abs(drop.position[0]-2)<1e-3F&&std::abs(drop.position[2])<1e-3F&&
              std::abs(drop.position[1]-.18F)<.01F,"a non-directional spawner's bean falls straight down");
        auto gate=world;const auto door=box({-2,0,-.45F},{2,3,-.4F});gate.insert(gate.end(),door.begin(),door.end());
        auto blocked=make(31,0,{0,1,0});
        Check(ThrowSpawnedPickup(blocked,throws,gate,movers)&&blocked.position[2]>-.4F&&std::abs(blocked.position[1]-.18F)<.01F,
              "a mover stops the throw and the bean rests on the floor on this side");
        auto low=make(33,4,{5,.34F,0});
        Check(ThrowSpawnedPickup(low,throws,world,movers)&&std::abs(low.position[1]-30*kMetersPerUnrealUnit)<.01F&&
              std::abs(low.position[0]-5)<1e-3F&&low.card_floor==0,"a card spawned 17 uu over the floor rests on it at its 30 uu baseProps extent");
        auto high=make(33,4,{6,2,0});RetailThrowFlight drop_flight;
        Check(ThrowSpawnedPickup(high,throws,world,movers,&drop_flight)&&std::abs(high.position[1]-30*kMetersPerUnrealUnit)<.01F,
              "a card dropped from 2 m rests at its 30 uu extent");
        // Retail fall time from 2 m to the 0.6 m rest centre: sqrt(2*1.4/19) = 0.38 s, then the bounces.
        Check(drop_flight.seconds>.37F&&std::abs(high.emission_seconds-drop_flight.seconds)<1e-6F,"the card's emission plays over its real flight time");
        auto frog=make(31,1,{0,1,0});auto chest_bean=bean;chest_bean.source_actor=0;
        Check(!ThrowSpawnedPickup(frog,throws,world,movers)&&!ThrowSpawnedPickup(chest_bean,throws,world,movers),
              "frogs and non-SpawnThingy rewards keep the old emission");
        RetailSpawnThrows off=throws;off.enabled=false;auto stays=make(31,0,{0,1,0});
        Check(!ThrowSpawnedPickup(stays,off,world,movers),"maps without castle rewards keep the old emission");
    }
    std::cout<<"CHALLENGE_PROPS_TESTS=PASS\n";return 0;
}catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}}
