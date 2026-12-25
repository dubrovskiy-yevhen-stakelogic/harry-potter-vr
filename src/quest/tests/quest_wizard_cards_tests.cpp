#include "hpvr/quest_wizard_cards.h"
#include "hpvr/quest_campaign_progress.h"
#include "hpvr/quest_chest.h"
#include "hpvr/quest_frontend.h"
#include "hpvr/hp1_gesture.h"

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

// Wizard card database: portable table checks, save persistence and the
// folio viewer, plus an owned-data pass (argv[1] or HPVR_TEST_HP1_DATA_ROOT)
// proving every card any story map references resolves in the database.
namespace {
using namespace hpvr::quest;
unsigned checks=0;
void Check(bool condition,const std::string& message){++checks;if(!condition)throw std::runtime_error(message);}
std::string Fold(std::string value){
    for(auto& c:value)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return value;
}
std::string Joined(const std::vector<std::string>& path){
    std::string out;for(const auto& part:path){if(!out.empty())out+='.';out+=part;}
    return out;
}

void TableTests(){
    Check(campaign::kCardIds.size()==cards::kCardCount&&campaign::kCardBits==0x1ffffffU,"folio holds 25 save bits");
    for(unsigned slot=0;slot<cards::kCardCount;++slot){
        const auto& card=cards::kWizardCards[slot];
        Check(campaign::kCardIds[slot]==card.id&&cards::FolioSlot(card.id)==slot,"folio slot order is the table order");
        Check(campaign::CardMask(card.id)==(1U<<slot)&&cards::CollectedCount(1U<<slot)==1,"each card owns one save bit");
        Check(cards::FindCardById(card.id)==&card&&cards::FindCardByClass(card.class_name)==&card,"id and class find the row");
        Check(cards::CardIdForClass("hprops."+std::string(card.class_name))==card.id,"package-qualified class resolves");
        Check(chest::RewardCardId("hprops."+std::string(card.class_name))==card.id,"chest rewards use the database");
        if(!card.award.actor.empty())
            Check(cards::FindCardAward(card.award.map_stem,card.award.actor)==&card,"award actor finds its card");
    }
    Check(cards::CardIdForClass("HProps.WCMerlin")==1&&cards::CardIdForClass("WCToke")==28&&
          cards::CardIdForClass("hprops.WcDumbldore")==101,"lookups ignore case and the package prefix");
    Check(!cards::CardIdForClass("hprops.bluejellybean")&&!cards::CardIdForClass("hprops.wizzardcardicon")&&
          !cards::CardIdForClass("")&&!cards::CardIdForClass("hprops.")&&!cards::FindCardById(0)&&!cards::FindCardById(3),
          "non-card classes and unknown ids stay unresolved");
    Check(cards::FolioSlot(12345)==cards::kCardCount&&!cards::SlotMask(12345)&&!campaign::CardMask(0),"unknown ids own no bit");
    // The expected rows of the database.
    for(const auto& [name,id]:std::array<std::pair<const char*,unsigned>,8>{{{"hprops.wcmuldoon",10},{"hprops.wcwaffling",24},
        {"hprops.wcshimpling",8},{"hprops.wcoddball",18},{"hprops.wcagrippa",2},{"hprops.wcgriffindor",41},{"hprops.wcmerlin",1},{"hprops.wctoke",28}}})
        Check(chest::RewardCardId(name)==id,std::string("legacy card id kept: ")+name);
    Check(chest::CardId(2918)==28&&chest::CardId(chest::RewardActor(2846,0))==10&&chest::CardId(1)==0,"Charms Training card references");
    // Shipped maps keep exactly the cards their presets and cook checks used.
    Check(cards::MapCardMask(0U)==campaign::CardMask(101)&&cards::MapPickupCardMask(0U)==0,"introduction grants Dumbledore by lesson");
    Check(cards::MapCardMask(1U)==0,"Flipendo Challenge has no card");
    Check(cards::MapPickupCardMask(2U)==campaign::CardMask(1),"broom lesson Merlin");
    Check(cards::MapPickupCardMask(3U)==(campaign::CardMask(28)|campaign::CardMask(10)),"Charms Training Toke and Muldoon");
    Check(cards::MapPickupCardMask(4U)==(campaign::CardMask(24)|campaign::CardMask(8)|campaign::CardMask(18)),"return map three cards");
    Check(cards::MapPickupCardMask(5U)==(campaign::CardMask(2)|campaign::CardMask(41)),"grounds Agrippa and Gryffindor");
    Check(cards::MapCardMask("Lev_Tut3b")==cards::MapCardMask(4U)&&cards::MapCardMask("lev2_fire1")==(campaign::CardMask(17)|campaign::CardMask(48)),
          "stem lookups match map ids");
    std::uint32_t all=0;
    for(unsigned map=0;map<30;++map){
        Check((all&cards::MapCardMask(map))==0,"each card is awarded by one map");all|=cards::MapCardMask(map);
    }
    Check(all==cards::kCardBits,"every folio card has an award map");
    for(const auto& map:kQuestMaps)for(const auto& card:cards::kWizardCards)
        if(card.award.campaign_map==map.id){
            std::string stem(map.package_path.substr(5));stem.resize(stem.size()-4);
            Check(cards::EqualFold(stem,card.award.map_stem),"card award stem matches the campaign table");
        }
    const auto secret=campaign::CardMask(100);
    const auto others=cards::kCardBits&~secret;
    Check(cards::StoryBookGrantsSecretCard(others,250)&&cards::StoryBookGrantsSecretCard(others,900)&&
          !cards::StoryBookGrantsSecretCard(others&~campaign::CardMask(83),900),"story book 6 needs 24 cards");
    Check(!cards::StoryBookGrantsSecretCard(others,249)&&!cards::StoryBookGrantsSecretCard(others,0),"story book 6 needs 250 beans");
    Check(cards::FindCardById(100)->award.campaign_map==28&&cards::MapPickupCardMask(28U)==0&&cards::MapCardMask("Lev5_Final")==secret,
          "secret card is awarded by the Lev5_Final story book, not as a pickup");
    Check(cards::EndGameSelectsSecretCard(cards::kCardBits)&&!cards::EndGameSelectsSecretCard(others),"end game preselects only a full folio");
    Check(cards::ValidCardMask(cards::kCardBits)&&!cards::ValidCardMask(1U<<25)&&!cards::ValidCardMask(~0U),"save mask bounds");
    Check(cards::SourceName(cards::CardSource::merchant)=="merchant","source names");
}

void SaveTests(){
    const auto dir=std::filesystem::temp_directory_path()/("hpvr-cards-test-"+std::to_string(std::random_device{}()));
    std::filesystem::create_directories(dir);
    struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code ec;std::filesystem::remove_all(p,ec);}} cleanup{dir};
    ProgressSave save;save.map_id=kHogwartsGroundsMapId;save.phase=2;save.page=14;save.completed_maps=31;
    save.card_awarded=save.card_taken=true;save.earned_cards=cards::kCardBits;
    Check(WriteProgress(dir,0,&save),"full folio saves");
    ProgressSave read;Check(ReadProgress(dir,0,&read)&&read.earned_cards==cards::kCardBits,"every card round-trips");
    save.earned_cards=campaign::CardMask(83)|campaign::CardMask(11)|campaign::CardMask(19);
    Check(WriteProgress(dir,1,&save)&&ReadProgress(dir,1,&read)&&read.earned_cards==save.earned_cards,"late-map cards round-trip");
    save.earned_cards=cards::kCardBits|(1U<<25);
    Check(!WriteProgress(dir,2,&save),"bits outside the folio are rejected");
}

// FEFolioPage: pages do not wrap, a small card opens its large art and biography, card 101 has page 7.
void ViewerTests(){
    QuestFrontEnd front;
    for(unsigned slot=0;slot<cards::kCardCount;++slot){front.assets.card_big[slot]=100+slot;front.assets.card_bio[slot]="A WIZARD "+std::to_string(slot);}
    front.assets.harry_card_objective="FIND ALL";
    for(unsigned slot=0;slot<cards::kHarryCardSlot;++slot){
        const auto quads=front.FolioCardQuads(slot);
        Check(quads.size()==1&&quads[0].texture==100+slot&&quads[0].w==128,"folio page draws one small card");
    }
    Check(front.FolioCardQuads(cards::kHarryCardSlot).empty(),"Harry's page has no small cards");
    for(unsigned slot=0;slot<cards::kCardCount;++slot){
        const auto quads=front.FolioLargeQuads(slot);
        std::size_t glyphs=0;for(const char c:front.assets.card_bio[slot])glyphs+=c!=' ';
        Check(quads.size()==1+glyphs&&quads[0].w==256&&quads[0].texture==100+slot,"large card carries its biography");
        for(const auto& quad:quads)Check(quad.x>=0&&quad.y>=0&&quad.x+quad.w<=640&&quad.y+quad.h<=480,"biography stays on the page");
    }
    Check(front.FolioLargeQuads(cards::kCardCount).empty(),"no card past the folio");
    std::set<std::string> baked;for(const auto& [name,quads]:front.FolioBakes())baked.insert(name);
    const auto press=[&](float move,bool select){(void)front.Input(0,false,false);return front.Input(move,select,false);};
    front.screen=FrontScreen::Cards;front.progress.earned_cards=cards::SlotMask(cards::kWizardCards[0].id)|cards::SlotMask(cards::kWizardCards[5].id);
    Check(front.FolioOverlayKeys()==std::vector<std::string>{"folio_card_0"},"only owned cards are drawn");
    front.selection=0;(void)press(0,true);
    Check(front.folio_selected==0&&front.FolioOverlayKeys().back()=="folio_large_0","selecting a card shows it large");
    front.selection=1;(void)press(0,true);
    Check(front.folio_selected==-1,"an empty frame clears the large card");
    front.selection=cards::kFolioPageSize;(void)press(0,true);Check(front.card_page==1,"next page");
    front.selection=cards::kFolioPageSize+1;for(int i=0;i<3;++i){front.selection=cards::kFolioPageSize+1;(void)press(0,true);}
    Check(front.card_page==0,"the previous button stops at the first page");
    for(int i=0;i<10;++i){front.selection=cards::kFolioPageSize;(void)press(0,true);}
    Check(front.card_page==cards::kFolioPageCount-1,"the next button stops at Harry's page");
    Check(front.FolioOverlayKeys()==std::vector<std::string>{"folio_objective"},"Harry's page asks for the other cards");
    front.progress.earned_cards=cards::kCardBits;
    Check(front.FolioOverlayKeys()==std::vector<std::string>{"folio_large_24"},"the Harry card fills its page");
    for(unsigned page=0;page<cards::kFolioPageCount;++page){
        front.card_page=page;front.folio_selected=page<6?static_cast<int>(page*cards::kFolioPageSize):-1;
        for(const auto& key:front.FolioOverlayKeys())Check(baked.contains(key),"every overlay is baked: "+key);
    }
}

void OwnedTests(const std::filesystem::path& root){
    namespace wand=hpvr::wand;
    // 1. Classes: every WizzardCardIcon subclass in HProps.u is a row, with its skin.
    const auto props=root/"System/HProps.u";
    const auto table=wand::inspect_hp1_package_link_table(props);
    Check(table.status==wand::Hp1ProfileStatus::ok,"owned HProps link table");
    std::set<std::string> classes;
    for(const auto& entry:table.exports){
        if(entry.qualified_class_name!="Core.Class"||entry.object_path.size()!=1)continue;
        const auto defaults=wand::inspect_hp1_class_visual_defaults(props,entry.reference);
        if(defaults.status!=wand::Hp1ProfileStatus::ok||defaults.super_object_path.empty()||
           Fold(defaults.super_object_path.back())!="wizzardcardicon")continue;
        const auto name=Fold(entry.object_path[0]);
        const auto* card=cards::FindCardByClass(name);
        Check(card!=nullptr,"owned wizard card class is in the database: "+name);
        std::string skin;
        for(const auto& property:defaults.serialized_properties)if(Fold(property.name)=="skin")skin=Joined(property.object_path);
        Check(Fold(skin)==Fold("Skins.WizardCard"+std::string(card->skin_stem)+"Tex0"),"card skin matches: "+name+" "+skin);
        classes.insert(name);
    }
    Check(classes.size()==cards::kCardCount,"owned HProps holds exactly the 25 card classes");
    // 2. Folio: baseHarry.WizardCards is the id order, and each slot's art exists.
    {
        const auto base=root/"System/HPBase.u";
        const auto base_table=wand::inspect_hp1_package_link_table(base);
        const auto harry=std::ranges::find_if(base_table.exports,[](const auto& e){
            return e.qualified_class_name=="Core.Class"&&e.object_path.size()==1&&Fold(e.object_path[0])=="baseharry";});
        Check(harry!=base_table.exports.end(),"owned baseHarry class");
        const auto defaults=wand::inspect_hp1_class_visual_defaults(base,harry->reference);
        Check(defaults.status==wand::Hp1ProfileStatus::ok,"owned baseHarry defaults");
        std::array<unsigned,cards::kCardCount> folio{};
        for(const auto& property:defaults.serialized_properties)if(property.name=="WizardCards"&&property.value.size()>=4){
            const auto slot=static_cast<unsigned>(std::max<std::int64_t>(0,property.array_index));
            Check(slot<folio.size(),"folio slot in range");
            folio[slot]=unsigned(property.value[0])|(unsigned(property.value[1])<<8U)|(unsigned(property.value[2])<<16U)|(unsigned(property.value[3])<<24U);
        }
        Check(folio==campaign::kCardIds,"database ids are the owned folio order");
        const auto menu=wand::inspect_hp1_package_link_table(root/"System/HPMenu.u");
        for(const auto& card:cards::kWizardCards){
            for(const auto* size:{"SmallTexture","BigTexture"}){
                const auto texture=Fold("WizCard"+std::string(card.folio_stem)+size);
                Check(std::ranges::any_of(menu.exports,[&](const auto& e){return e.qualified_class_name=="Engine.Texture"&&
                    !e.object_path.empty()&&Fold(e.object_path.back())==texture;}),"folio art exists: "+texture);
            }
            Check(!cards::BiographySuffix(card.id).empty(),"every card has a biography key");
        }
    }
    // 3. Maps: every card a map places, ejects or spawns resolves and matches its award row.
    std::map<const cards::WizardCard*,unsigned> found;
    unsigned maps=0,references=0;
    for(const auto& file:std::filesystem::directory_iterator(root/"Maps")){
        if(Fold(file.path().extension().string())!=".unr")continue;
        const auto stem=Fold(file.path().stem().string());
        const auto census=wand::inspect_hp1_actor_visuals(file.path());
        Check(census.status==wand::Hp1ProfileStatus::ok,"owned map census: "+stem);
        ++maps;
        const auto note=[&](const wand::Hp1ActorVisual& actor,const std::string& card_class,cards::CardSource kind){
            ++references;
            const auto* card=cards::FindCardByClass(card_class);
            Check(card!=nullptr,"map card resolves: "+stem+" "+actor.object_name+" "+card_class);
            Check(card->award.map_stem==stem&&cards::EqualFold(card->award.actor,actor.object_name),
                  "card award row matches owned map: "+stem+" "+actor.object_name+" "+card_class);
            const bool spawner=kind==cards::CardSource::spawn;
            const auto source=card->award.source;
            Check(spawner?(source==cards::CardSource::spawn||source==cards::CardSource::merchant||source==cards::CardSource::lesson_reward):source==kind,
                  "card award source matches owned map: "+stem+" "+actor.object_name);
            ++found[card];
        };
        for(const auto& actor:census.actors){
            const auto cls=Fold(actor.qualified_class_name);
            if(cls.starts_with("hprops.wc")&&cls!="hprops.wcarryingactor")note(actor,cls,cards::CardSource::placed);
            for(const auto& property:actor.serialized_properties){
                const auto object=Fold(Joined(property.object_path));
                if(!object.starts_with("hprops.wc"))continue;
                const auto key=Fold(property.name);
                if(chest::IsChest(cls)&&key=="ejectedobjects")note(actor,object,cards::CardSource::chest);
                else if(cls=="hpbase.spawnthingy"&&key=="spawnclass")note(actor,object,cards::CardSource::spawn);
                else Check(false,"unclassified card reference: "+stem+" "+actor.object_name+" "+property.name+"="+object);
            }
        }
    }
    for(const auto& card:cards::kWizardCards)
        Check(found[&card]==(card.award.source==cards::CardSource::story_book?0U:1U),
              "card awarded exactly once in the owned maps: "+std::string(card.class_name));
    std::cout<<"WIZARD_CARDS_OWNED=PASS classes="<<classes.size()<<" maps="<<maps<<" references="<<references<<'\n';
}
} // namespace

int main(int argc,char** argv){try{
    TableTests();SaveTests();ViewerTests();
    std::filesystem::path root;
    if(argc>=2)root=argv[1];
    else if(const char* env=std::getenv("HPVR_TEST_HP1_DATA_ROOT");env&&*env)root=env;
    if(!root.empty()){hpvr::wand::Hp1PackageReadScope cache;OwnedTests(root);}
    std::cout<<"WIZARD_CARDS_TESTS=PASS checks="<<checks<<(root.empty()?" owned=skipped":" owned=checked")<<'\n';
    return 0;
}catch(const std::exception& error){std::cerr<<"WIZARD_CARDS_TESTS=FAIL "<<error.what()<<'\n';return 1;}}
