// TriggerChangeActorMesh glue (hpvr/quest_mesh_variants.h):
// the cook side appends the hidden variant actors, the scene side exchanges
// geometry. Included by quest_scene.cpp before LoadOwnedCharacters.

bool AppendMeshSwapVariants(const std::filesystem::path& data_root,const wand::Hp1ActorVisualCensus& census,
    std::vector<wand::Hp1CharacterActor>* actors){
    meshswap::Table table;if(!table.Load(census))return false;
    for(const auto& v:mesh_variants::Plan(table,mesh_variants::FiredTags(census))){
        const auto target=std::ranges::find(*actors,v.target,&wand::Hp1CharacterActor::actor_reference);
        const auto dot=v.mesh.find('.');
        if(target==actors->end()||dot==std::string::npos)continue;
        const auto package=data_root/"System"/(v.mesh.substr(0,dot)+".u");
        const auto links=wand::inspect_hp1_package_link_table(package);
        const auto mesh=std::ranges::find_if(links.exports,[&](const auto& e){return AsciiFold(e.qualified_class_name)=="engine.skeletalmesh"&&
            !e.object_path.empty()&&AsciiFold(e.object_path.back())==v.mesh.substr(v.mesh.rfind('.')+1);});
        if(mesh==links.exports.end()){HPVR_LOGE("[hpvr.quest.characters] status=SWAP_MESH_MISSING mesh=%s",v.mesh.c_str());return false;}
        auto variant=*target;variant.actor_reference=v.reference;variant.object_name=target->object_name+"_"+v.mesh.substr(dot+1);
        variant.mesh_package=package;variant.mesh_reference=mesh->reference;variant.mesh_object_path=v.mesh;
        variant.skins.clear();variant.hidden_by_default=true;
        actors->push_back(std::move(variant));
    }
    return true;
}

struct MeshVariantRuntime {
    std::vector<mesh_variants::Variant> plan;
    meshswap::Table table;  // rows without fire1::Level, which keeps its own saved table
};
// A restored row shows the swaps its save remembers (activated_events holds the trigger, as the finale
// writes it); every other target gets its authored mesh back.
void RestoreMeshSwaps(meshswap::Table& table,const ProgressSave& progress){
    (void)table.Restore("MS1 0");
    for(const auto& swap:std::vector<meshswap::Swap>(table.swaps()))
        if(std::ranges::binary_search(progress.activated_events,swap.actor))(void)table.Trigger(swap.actor);
}
