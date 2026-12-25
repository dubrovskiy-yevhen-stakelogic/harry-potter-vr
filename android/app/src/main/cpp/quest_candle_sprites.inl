// Candle flames of the original: every one is a placed Engine.Light with
// bHidden=False and Texture=HPParticle.hp_fx.General.CandleF, a translucent 64x64 camera
// sprite at DrawScale 0.2..0.6. The cook guesses the wicks from the
// fixture meshes instead: too few on the TwoTierChandalier, one on candles retail leaves unlit.
// Runtime only: replaces the cooked candle emitters after RestorePreparedCandleFixtures. The
// PlainCandle keeps its emitter, which stands in for the flame faces of that mesh.
struct CandleSpriteStats{std::size_t sprites=0,replaced=0,baked=0;};

inline bool IsCandleSprite(const wand::Hp1ActorVisual& a){
    if(!a.hidden_serialized||a.hidden||a.draw_type_serialized||AsciiFold(a.qualified_class_name)!="engine.light")return false;
    return std::ranges::any_of(a.serialized_properties,[](const auto& p){
        return AsciiFold(p.name)=="texture"&&!p.object_path.empty()&&AsciiFold(p.object_path.back())=="candlef";});
}

CandleSpriteStats PlaceCandleSprites(std::vector<FlameEmitter>& flames,const std::vector<std::array<float,3>>& baked,
    const wand::Hp1ActorVisualCensus& census,const hpvr_hp1_player_start_report& start,float yaw){
    constexpr float kTexels=64;
    CandleSpriteStats stats;std::vector<FlameEmitter> sprites;
    for(const auto& a:census.actors)if(IsCandleSprite(a)&&std::isfinite(a.draw_scale)&&a.draw_scale>0&&a.draw_scale<=4)
        sprites.push_back({ActorLocalPosition(a,start,yaw),float(a.actor_reference%71),.32F,kTexels*a.draw_scale*kMetersPerUnrealUnit});
    const auto within=[](const auto& p,const auto& q,float reach){const auto d=SubtractVector(p,q);return DotVector(d,d)<reach*reach;};
    stats.replaced=std::erase_if(flames,[&](const FlameEmitter& f){
        if(f.scale>=.5F)return false;  // torches
        const bool of_mesh=std::ranges::any_of(baked,[&](const auto& p){return within(p,f.position,.005F);});
        if(!of_mesh||std::ranges::any_of(sprites,[&](const auto& s){return within(s.position,f.position,.25F);}))return true;
        ++stats.baked;return false;
    });
    stats.sprites=sprites.size();
    flames.insert(flames.end(),sprites.begin(),sprites.end());
    return stats;
}
