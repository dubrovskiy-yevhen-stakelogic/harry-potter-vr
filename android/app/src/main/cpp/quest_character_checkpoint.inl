// True when a CHALLENGE_WORLD bank still holds a trailing optional field.
// A bank written before that field existed may end in a bare number: the stream is then
// at eof already, and one more `>> std::ws` would set failbit and refuse the whole save.
inline bool HasOptionalCheckpointField(std::istream& input){
    if(input.fail()||input.eof())return false;
    input>>std::ws;return !input.eof();
}
bool ReadCheckpointCharacters(std::istream& input,std::vector<CharacterDraw>& actors,bool allow_restored_students){
    unsigned count=0;
    if(!(input>>count)||count>actors.size())return false;
    const auto restored_student=[](const auto& actor){
        const auto name=AsciiFold(actor.class_name);
        return name.starts_with("harrypotter.gen_fem_")||name.starts_with("harrypotter.gen_male_")||
            // Lev_Tut3's back bench and Lev3_Intro's DADA class joined after saves existed.
            name=="harrypotter.e3draco"||name=="harrypotter.e3crabbe"||name=="hog1.h202draco"||
            name=="hub2.h2neville"||name=="hub2.h2crabbe"||name=="hub2.h2goyle";
    };
    std::set<std::int32_t> seen;
    auto next=actors;
    for(unsigned i=0;i<count;++i){
        std::int32_t ref=0;bool enabled=false;float yaw=0;std::array<float,3> offset{};
        if(!(input>>ref>>enabled>>yaw>>offset[0]>>offset[1]>>offset[2])||!seen.insert(ref).second||
            !std::isfinite(yaw)||!std::ranges::all_of(offset,[](float v){return std::isfinite(v);}))return false;
        const auto actor=std::ranges::find_if(next,[&](const auto& a){return a.actor_reference==ref;});
        if(actor==next.end())return false;
        actor->enabled=enabled;actor->yaw=actor->desired_yaw=yaw;actor->cutscene_offset=offset;
    }
    // Mesh variants (withered bushes, rows 6, 7, 11), swapped meshes (rows 12, 28)
    // and spawner props (the Stone) are cook additions at 0x38000000 and up: an older bank has none. They start
    // hidden and the bush, swap or finale state shows the ones it needs.
    for(auto& actor:next)if(!seen.contains(actor.actor_reference)){
        if(bush_wither::IsVariantReference(actor.actor_reference)){actor.enabled=false;actor.cutscene_offset={};continue;}
        if(!allow_restored_students||!restored_student(actor))return false;
    }
    actors=std::move(next);return true;
}
