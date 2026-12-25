// Desk bench command `play finale`: an ideal player for Lev5_Final (the policy of
// quest_playthrough_lev5_final.cpp) on the running game. It only says where to walk, where to look and when to
// cast Flipendo; walking, collision, aim, projectiles, hits and damage are the shipped code.
// `play finale fed` also hands him a frog whenever Voldemort has taken 60 health: it shows the end of the
// fight, not that it can be survived.
// Developer builds only: quest_scene.cpp includes this under HPVR_DEVELOPER_MAPS.
QuestScene::BenchIntent QuestScene::BenchPlayFinale(float step,const std::array<float,3>& body,bool fed){
    auto& s=*state_;auto& f=s.finale;BenchIntent out;
    static std::int64_t aimed=-1;static float held=0,cooldown=0,report=0,rested=0;static int phase_shown=-1;static unsigned casts=0;
    if(!f.active||s.death_time>=0||IsCutscenePlaying()||IsFrontEndVisible()){aimed=-1;held=0;rested=0;return out;}
    const auto& r=f.runtime;cooldown-=step;report-=step;
    const auto local=[&](const finale::Vec3& p){return FinaleToLocal(p,f.start,f.yaw);};
    const auto harry=FinaleToUnreal(body,f.start,f.yaw);
    const auto walk=[&](const finale::Vec3& goal,float near_units){
        auto to=SubtractVector(local({goal[0],goal[1],harry[2]}),body);to[1]=0;const float d=std::sqrt(DotVector(to,to));
        if(d>near_units*kMetersPerUnrealUnit)out.move=ScaleVector(to,std::clamp(d*3,.35F,1.F)/d);
        return d<=near_units*kMetersPerUnrealUnit*1.5F;
    };
    // Look at a target; the head needs a few frames there before a cast counts.
    const auto look=[&](std::int64_t id,const finale::Vec3& at){
        held=id==aimed?held+step:0;aimed=id;out.aim=true;out.target=local(at);return held>.1F;};
    const auto cast=[&](float wait){if(cooldown<=0){out.cast=true;cooldown=wait;++casts;}};
    if(fed&&r.encounter&&s.frontend.progress.health>0&&s.frontend.progress.health<=40){
        s.frontend.progress.health=100;HPVR_LOGI("[hpvr.bench.play] fed: health back to 100");}
    int phase=0,task=-1;std::array<float,2> block_at{};
    if(r.encounter&&r.boss.state!=finale::BossState::Dead&&r.boss.state!=finale::BossState::Idle){
        phase=3;
        const auto mirror=r.mirror.position;finale::Vec3 threat=r.boss.position;float nearest=1e9F;
        for(const auto& b:r.spells)if(b.alive&&b.kind==finale::VoldSpellKind::Tracking)
            if(const float d=finale::Length2d(finale::Sub(b.position,mirror));d<nearest){nearest=d;threat=b.position;}
        // Keep the mirror between Harry and Voldemort (or his homing orb).
        const int want=finale::YawOf(finale::Sub(mirror,threat)),now=finale::YawOf(finale::Sub(harry,mirror));
        const int next=finale::WrapYaw(now+std::clamp(finale::NormalizeDelta(want-now),-4096,4096));
        // A player also dodges. Voldemort's straight bolts fly at where Harry stood (no lead), so a step across
        // the line clears one that the mirror will not stop; his homing orb burns out after 3 s (fuse 250 u/s x 3 s), so
        // Harry runs from it while it is near. Otherwise he keeps the mirror between himself and Voldemort.
        finale::Vec3 dodge{};bool flee=false;float soonest=1e9F;
        // The mirror stops a bolt only by reflecting it: its front face (Mirror.TakeSpellEffect, velocity against the
        // normal) within the face box (InsideMirrorBox: 80 uu half width). A back or edge hit flies on.
        const auto blocked_by_mirror=[&](const finale::Vec3& from,const finale::Vec3& v,float t_harry){
            const auto n=finale::YawVector(r.mirror.yaw);const float vn=finale::Dot(v,n);if(vn>=-1)return false;
            const float t=finale::Dot(finale::Flat(finale::Sub(mirror,from)),n)/vn;if(t<0||t>t_harry)return false;
            const auto cross=finale::Sub(finale::Add(finale::Flat(from),finale::Scale(v,t)),finale::Flat(mirror));
            return std::abs(finale::Dot(cross,finale::Vec3{-n[1],n[0],0}))<80+finale::kSpellRadius-10;};
        for(const auto& b:r.spells){
            if(!b.alive)continue;
            const auto rel=finale::Flat(finale::Sub(harry,b.position));
            if(b.kind==finale::VoldSpellKind::Tracking){
                if(finale::Length2d(rel)<520){flee=true;dodge=finale::Normal(rel);}
                continue;}
            const auto v=finale::Flat(b.velocity);const float vv=finale::Dot(v,v);if(vv<1)continue;
            const float t=finale::Dot(rel,v)/vv;if(t<0||t>1.2F||t>soonest)continue;
            const auto miss=finale::Sub(rel,finale::Scale(v,t));
            if(finale::Length2d(miss)>50||blocked_by_mirror(b.position,v,t))continue;
            soonest=t;finale::Vec3 side{-v[1],v[0],0};side=finale::Normal(side);
            if(finale::Dot(side,miss)<0)side=finale::Scale(side,-1);
            dodge=side;}
        if(soonest<1e8F||flee){
            const auto keep_clear=[&](finale::Vec3 d){  // not into the mirror's shell, not out of the ring
                const auto ahead=finale::Add(harry,finale::Scale(d,90));const auto from_mirror=finale::Flat(finale::Sub(ahead,mirror));
                const float rm=finale::Length2d(from_mirror);
                if(rm<130||rm>620){const finale::Vec3 t{-from_mirror[1],from_mirror[0],0};d=finale::Normal(finale::Dot(t,d)>=0?t:finale::Scale(t,-1));
                    if(rm<130)d=finale::Normal(finale::Add(d,finale::Scale(finale::Normal(from_mirror),.5F)));
                    else d=finale::Normal(finale::Add(d,finale::Scale(finale::Normal(from_mirror),-.5F)));}
                return d;};
            const auto d=keep_clear(dodge);(void)walk(finale::Add(harry,finale::Scale(d,150)),1);
        }else (void)walk(finale::Add(mirror,finale::Scale(finale::YawVector(next),140)),6);
        const finale::Column* pillar=nullptr;int index=-1;
        for(std::size_t i=0;i<r.columns.size();++i){const auto& c=r.columns[i];if(c.state!=finale::ColumnState::Wobbling)continue;
            const auto to=finale::Flat(finale::Sub(r.boss.position,c.position));
            if(finale::Length(to)<r.column_timing.hit_range&&finale::Dot(finale::Normal(to),finale::ColumnFallDirection(c))>r.column_timing.hit_cos){pillar=&c;index=static_cast<int>(i);}}
        const int turned=std::abs(finale::NormalizeDelta(finale::YawOf(finale::Sub(r.boss.position,mirror))-r.mirror.yaw));
        // Turn the mirror once Voldemort stands (or is about to stop): it eases to where he is when hit, and a
        // turning mirror lets his bolts through.
        const bool stopping=r.boss.state!=finale::BossState::Run||std::abs(finale::NormalizeDelta(r.boss.destination_yaw-r.boss.current_yaw))<4500;
        if(pillar){if(look(100+index,pillar->position))cast(.8F);}
        else if(look(50,mirror)&&!r.mirror.rotating&&turned>700&&stopping)cast(.8F);
    }else if(r.flip.active){
        phase=2;
        std::vector<finale::Vec3> blocks=r.level.flip_blocks;
        std::vector<bool> settled(blocks.size(),true);
        for(std::size_t i=0;i<blocks.size();++i)if(const int d=f.block_doors[i];d>=0){
            const auto& door=s.doors[static_cast<std::size_t>(d)];
            blocks[i]=FinaleToUnreal(AddVector(local(blocks[i]),door.grid_offset),f.start,f.yaw);
            settled[i]=std::hypot(door.grid_target[0]-door.grid_offset[0],door.grid_target[2]-door.grid_offset[2])<.01F;}
        // A grid planner on the 96 uu block squares. The floor of every square is read from the world collision
        // (the raised squares stop a block; Harry walks over them). BossQuirrelFlip flips back the most advanced block that is
        // still short of ClosestBlockPos (Hub5 BossQuirrelFlip.stateShootBlock), so both blocks are parked past it: the tall
        // one at the foot of the exit ledge, the low one in front of it (stairs). Each push is replanned once the blocks stand.
        constexpr int kI0=-2,kJ0=-3,kNI=13,kNJ=16;constexpr float kCell=96;
        float gx0=1e9F;for(const auto& b:r.level.flip_blocks)gx0=std::min(gx0,b[0]);
        const float gy0=r.flip.config.block_start_y;
        const auto cell_x=[&](int i){return gx0+kCell*static_cast<float>(i);};
        const auto cell_y=[&](int j){return gy0-kCell*static_cast<float>(j);};
        const auto in_grid=[&](int i,int j){return i>=kI0&&i<kI0+kNI&&j>=kJ0&&j<kJ0+kNJ;};
        const auto at=[&](int i,int j){return static_cast<std::size_t>((i-kI0)+kNI*(j-kJ0));};
        const auto cell_of=[&](const finale::Vec3& p){return std::array<int,2>{static_cast<int>(std::lround((p[0]-gx0)/kCell)),static_cast<int>(std::lround((gy0-p[1])/kCell))};};
        // 0 unknown, 1 block floor (level, free), 2 Harry only (raised square, side aisle), 3 wall
        static std::vector<std::uint8_t> kind;static float kind_key=0;
        const float key=f.start.position_m[0]+gx0;
        if(kind.empty()||kind_key!=key){
            kind.assign(static_cast<std::size_t>(kNI*kNJ),3);kind_key=key;
            const float base=local({r.level.flip_blocks[0][0],r.level.flip_blocks[0][1],r.level.flip_blocks[0][2]+f.block_boxes[0].min[2]})[1];
            const auto floor_at=[&](float x,float y,float* h){
                const auto q=local({x,y,0});bool any=false;
                for(std::size_t t=0;t<s.challenge.collision_base&&t<s.collision_triangles.size();++t){
                    const auto& tri=s.collision_triangles[t];float v=0;
                    if(tri.normal[1]<kWalkableNormalY||!CollisionTriangleHeightAtXZ(tri,q[0],q[2],&v))continue;
                    if(v<base-.3F||v>base+1.F)continue;
                    if(!any||v>*h){*h=v;any=true;}}
                return any;};
            for(int j=kJ0;j<kJ0+kNJ;++j){std::string row;
                for(int i=kI0;i<kI0+kNI;++i){
                    float h=0;std::uint8_t k=3;
                    if(floor_at(cell_x(i),cell_y(j),&h)){
                        k=h-base<.45F?2:3;
                        if(std::abs(h-base)<.06F){k=1;
                            for(const auto& o:std::array<std::array<float,2>,4>{{{-30,-30},{30,-30},{-30,30},{30,30}}}){
                                float g=0;if(!floor_at(cell_x(i)+o[0],cell_y(j)+o[1],&g)||std::abs(g-base)>=.06F){k=2;break;}}}
                    }
                    kind[at(i,j)]=k;row+=k==1?'.':k==2?'^':'#';}
                HPVR_LOGI("[hpvr.bench.play] grid y=%.0f x0=%.0f %s",cell_y(j),cell_x(kI0),row.c_str());}
        }
        std::vector<std::array<int,2>> cells;for(const auto& b:blocks)cells.push_back(cell_of(b));
        const auto occupied=[&](int i,int j,int except){for(std::size_t k=0;k<cells.size();++k)if(static_cast<int>(k)!=except&&cells[k][0]==i&&cells[k][1]==j)return true;return false;};
        const auto block_ok=[&](int i,int j,int self){return in_grid(i,j)&&kind[at(i,j)]==1&&!occupied(i,j,self);};
        const auto harry_ok=[&](int i,int j,int ignore){return in_grid(i,j)&&kind[at(i,j)]<=2&&!occupied(i,j,ignore);};
        // The exit lane is the one of the tall block that starts furthest east (the stairs); park squares at the ledge's foot.
        std::size_t tall=0,low=0;const auto height=[&](std::size_t i){return f.block_boxes[i].max[2]-f.block_boxes[i].min[2];};
        for(std::size_t i=1;i<blocks.size();++i){
            if(height(i)>height(tall)+1||(std::abs(height(i)-height(tall))<=1&&r.level.flip_blocks[i][0]>r.level.flip_blocks[tall][0]))tall=i;
            if(height(i)<height(low)-1||(std::abs(height(i)-height(low))<=1&&r.level.flip_blocks[i][0]>r.level.flip_blocks[low][0]))low=i;}
        const int lane=cell_of(r.level.flip_blocks[tall])[0];int foot=0;
        for(int j=0;j<kJ0+kNJ-1;++j)if(kind[at(lane,j)]==1&&kind[at(lane,j+1)]!=1&&cell_y(j)<r.flip.config.block_end_y)foot=j;
        const std::array<int,2> goal_tall{lane,foot},goal_low{lane,foot-1};
        const bool tall_done=cells[tall]==goal_tall,low_done=cells[low]==goal_low;
        static float push_wait=0;push_wait-=step;
        const auto hcell=cell_of(harry);
        // Harry's way to a square: 8-neighbour search over walkable squares (no corner cutting), first waypoint.
        const auto path_to=[&](const std::array<int,2>& to,std::array<int,2>* next){
            if(hcell==to){*next=to;return true;}
            std::vector<int> prev(static_cast<std::size_t>(kNI*kNJ),-2);std::vector<std::array<int,2>> q{to};
            if(!in_grid(to[0],to[1]))return false;
            prev[at(to[0],to[1])]=-1;
            for(std::size_t h=0;h<q.size();++h){const auto c=q[h];
                for(int di=-1;di<=1;++di)for(int dj=-1;dj<=1;++dj){if(!di&&!dj)continue;const int ni=c[0]+di,nj=c[1]+dj;
                    if(!in_grid(ni,nj)||prev[at(ni,nj)]!=-2)continue;
                    const bool start=std::array<int,2>{ni,nj}==hcell;
                    if(!start&&!harry_ok(ni,nj,-1))continue;
                    if(di&&dj&&(!harry_ok(c[0]+di,c[1],-1)||!harry_ok(c[0],c[1]+dj,-1)))continue;
                    prev[at(ni,nj)]=static_cast<int>(at(c[0],c[1]));
                    if(start){*next=c;return true;}
                    q.push_back({ni,nj});}}
            return false;};
        const auto go=[&](const std::array<int,2>& to,float near_units){
            std::array<int,2> next{};
            if(!path_to(to,&next)){(void)walk({cell_x(to[0]),cell_y(to[1]),0},near_units);return false;}
            if(next==to)return walk({cell_x(to[0]),cell_y(to[1]),0},near_units);
            (void)walk({cell_x(next[0]),cell_y(next[1]),0},4);return false;};
        if(harry[2]>10)(void)walk({r.flip.config.position[0],-1680,0},8);  // on the ledge: into CutScene13
        else if(tall_done&&(low_done||harry[2]>-200)){
            const std::array<int,2> below{lane,goal_low[1]-1};
            if(harry[2]<-200&&hcell!=below&&(hcell[0]!=lane||hcell[1]<below[1]-1||hcell[1]>below[1]))(void)go(below,10);
            else (void)walk({cell_x(lane),-1680,0},8);  // walking on climbs low block, tall block, ledge
        }else{
            const std::size_t b=tall_done?low:tall;task=static_cast<int>(b);block_at={blocks[b][0],blocks[b][1]};
            const auto goal=tall_done?goal_low:goal_tall;
            bool all_settled=true;for(bool v:settled)all_settled&=v;
            if(all_settled){
                // Fewest pushes from here to the goal (breadth-first over the block's square); the first push must have a
                // stand square Harry can stand on.
                const int self=static_cast<int>(b);static std::array<int,2> plan_from{-99,-99};static int plan_dir=-1;
                constexpr std::array<std::array<int,2>,4> kDir{{{0,1},{0,-1},{1,0},{-1,0}}};  // south, north, east, west
                if(plan_from!=cells[b]||plan_dir<0){
                    plan_from=cells[b];plan_dir=-1;
                    std::vector<int> first(static_cast<std::size_t>(kNI*kNJ),-2);std::vector<std::array<int,2>> q{cells[b]};
                    first[at(cells[b][0],cells[b][1])]=-1;
                    for(std::size_t h=0;h<q.size()&&plan_dir<0;++h){const auto c=q[h];
                        for(int d=0;d<4;++d){const int ni=c[0]+kDir[d][0],nj=c[1]+kDir[d][1],si=c[0]-kDir[d][0],sj=c[1]-kDir[d][1];
                            if(!block_ok(ni,nj,self)||first[at(ni,nj)]!=-2)continue;
                            if(!harry_ok(si,sj,self)||(si==ni&&sj==nj))continue;
                            first[at(ni,nj)]=first[at(c[0],c[1])]<0?d:first[at(c[0],c[1])];
                            if(std::array<int,2>{ni,nj}==goal){plan_dir=first[at(ni,nj)];break;}
                            q.push_back({ni,nj});}}
                    HPVR_LOGI("[hpvr.bench.play] plan block=%zu cell=%d,%d goal=%d,%d dir=%d",b,cells[b][0],cells[b][1],goal[0],goal[1],plan_dir);
                }
                if(plan_dir>=0){
                    const std::array<int,2> stand{cells[b][0]-kDir[plan_dir][0],cells[b][1]-kDir[plan_dir][1]};
                    const bool there=go(stand,6);
                    finale::Vec3 centre=blocks[b];centre[2]+=(f.block_boxes[b].max[2]+f.block_boxes[b].min[2])*.5F;
                    if(look(20+self,centre)&&there&&push_wait<=0){cast(.9F);if(out.cast){push_wait=1.4F;plan_dir=-1;}}
                }
            }
        }
    }else if(!r.encounter&&r.boss.state==finale::BossState::Idle&&harry[0]>-1750&&harry[0]<-1320&&harry[1]<-2150&&harry[1]>-2440){
        // After a faint the checkpoint puts Harry back at savepoint3 with CutScene16 armed again: walk into it,
        // as a player retries (CutScene16/15/1 then start the fight).
        phase=4;(void)walk({-1533,-2478,0},6);
    }else if(r.potion.phase!=finale::PotionPhase::Won&&r.potion.phase!=finale::PotionPhase::Lost&&
        (r.potion.level>1||r.potion.phase!=finale::PotionPhase::Idle)){
        phase=1;
        // Two staggered rows: stand straight in front of the real bottle, or a front one takes the spell.
        const auto start=r.potion.config.bottle_start[finale::BottleIndex(finale::Bottle::Magic)],magic=r.potion.position[finale::BottleIndex(finale::Bottle::Magic)];
        const bool there=walk({r.potion.phase==finale::PotionPhase::Idle?magic[0]:start[0],start[1]+170,0},5);
        const bool ready=look(1,magic);
        rested=r.potion.phase==finale::PotionPhase::Idle?rested+step:0;
        if(ready&&there&&rested>1)cast(1.5F);
    }
    if(phase!=phase_shown||report<=0){
        phase_shown=phase;report=1;unsigned bolts=0,own=0;for(const auto& b:r.spells){bolts+=b.alive;own+=b.alive&&!b.from_boss;}
        HPVR_LOGI("[hpvr.bench.play] phase=%s health=%u potion_level=%d potion_phase=%d boss_state=%d boss_health=%d phase_one=%d columns_left=%d bolts=%u reflected=%u casts=%u harry_u=%.0f,%.0f,%.0f boss_u=%.0f,%.0f mirror_yaw=%d block=%d block_u=%.0f,%.0f",
            phase==1?"POTION":phase==2?"CORRIDOR":phase==3?"BOSS":phase==4?"RETRY":"IDLE",s.frontend.progress.health,r.potion.level,static_cast<int>(r.potion.phase),
            static_cast<int>(r.boss.state),r.boss.health,r.boss.phase_one,r.boss.columns_left,bolts,own,casts,harry[0],harry[1],harry[2],
            r.boss.position[0],r.boss.position[1],r.mirror.yaw,task,block_at[0],block_at[1]);
    }
    return out;
}

// `waitboss [timeout]`: the script clock holds until Voldemort is beaten (BossQuirrel dead) on Lev5_Final.
bool QuestScene::BenchBossDefeated() const{
    const auto& f=state_->finale;return f.active&&f.runtime.boss.state==finale::BossState::Dead;
}
bool QuestScene::BenchCorridorActive() const{const auto& f=state_->finale;return f.active&&f.runtime.flip.active;}
