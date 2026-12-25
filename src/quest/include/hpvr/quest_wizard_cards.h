#pragma once

#include <array>
#include <bit>
#include <cstdint>
#include <string_view>

// Wizard card database for HP1 (US PC 2001). One row per HProps.WC* class in
// folio order. The folio slot order is baseHarry.WizardCards[25] (owned
// HPBase.u defaults) and is the bit order of ProgressSave::earned_cards, so
// rows are never reordered. Class names, skins and award sources are checked
// against the owned packages by hpvr_quest_wizard_cards_owned_tests; the
// numeric IDs are checked against the folio defaults slot by slot.
// No game text is stored here: labels are short folio captions only.
namespace hpvr::quest::cards {

enum class CardSource : std::uint8_t {
    placed,        // HProps.WC* actor placed in the map.
    chest,         // EjectedObjects of a bronze/wood/gold chest.
    spawn,         // HPBase.SpawnThingy fired by a map event (secret, counter).
    merchant,      // SpawnThingy fired by a bean sale or trade cutscene.
    lesson_reward, // SpawnThingy fired by the introduction bean reward.
    story_book,    // HPMenu FEStoryBookPage.GotoNextPage grants it (StoryBook 6, page StoryBook31).
};

struct CardAward {
    unsigned campaign_map;      // Retail campaign order id.
    std::string_view map_stem;  // Lower-case Maps/<stem>.unr.
    CardSource source;
    std::string_view actor;     // Owned object name of the placed card, chest or spawner (empty for story_book).
};

struct WizardCard {
    unsigned id;                   // WizzardCardIcon ID, as stored in baseHarry.WizardCards.
    std::string_view class_name;   // Lower-case HProps class without the package prefix.
    std::string_view skin_stem;    // Skins.WizardCard<stem>Tex0 (3D pickup skin).
    std::string_view folio_stem;   // HPMenu.WizCard<stem>BigTexture / SmallTexture (folio art).
    std::string_view label;        // Short name (logs and tests; the owned art carries its own plate).
    std::string_view location;     // Retail level title of the award map.
    CardAward award;
};

inline constexpr std::array<WizardCard,25> kWizardCards{{
    {101,"wcdumbldore","Dumbledore","Dumbledore","DUMBLEDORE","HOGWARTS MAIN ENTRANCE",{0,"lev_tut1",CardSource::lesson_reward,"SpawnThingy0"}},
    {1,"wcmerlin","Merlin","Merlin","MERLIN","FLYING LESSON",{2,"lev_tut2",CardSource::placed,"WCMerlin0"}},
    {28,"wctoke","Tilly","Tilly","TILLY TOKE","CHARMS CLASS",{3,"lev_tut3",CardSource::placed,"WCToke0"}},
    {10,"wcmuldoon","Burdock","Burdock","BURDOCK","CHARMS CLASS",{3,"lev_tut3",CardSource::chest,"bronzechest8"}},
    {24,"wcwaffling","Adalbert","Adalbert","ADALBERT","SECOND FLOOR LANDING",{4,"lev_tut3b",CardSource::chest,"bronzechest2"}},
    {18,"wcoddball","Ulric","Uric","URIC","SECOND FLOOR LANDING",{4,"lev_tut3b",CardSource::spawn,"SpawnThingy18"}},
    {8,"wcshimpling","Derwent","Derwent","DERWENT","SECOND FLOOR LANDING",{4,"lev_tut3b",CardSource::chest,"WoodChest0"}},
    {2,"wcagrippa","Cornlius","Cornelius","CORNELIUS","HOGWARTS GROUNDS",{5,"lev2_hogfront",CardSource::spawn,"SpawnThingy22"}},
    {19,"wcscamander","Newt","Newt","NEWT","HERBOLOGY CLASS",{6,"lev2_inc_a",CardSource::spawn,"SpawnThingy20"}},
    {47,"wcstroulger","Edgar","Edgar","EDGAR","INCENDIO CHALLENGE",{7,"lev2_inc_b",CardSource::chest,"WoodChest0"}},
    {35,"wcwright","Bowman","Bowman","BOWMAN","FOREST EDGE",{11,"lev2_fire2",CardSource::chest,"WoodChest3"}},
    {41,"wcgriffindor","Godric","Godric","GODRIC","HOGWARTS GROUNDS",{5,"lev2_hogfront",CardSource::merchant,"SpawnThingy0"}},
    {17,"wcfay","Morgan","Morgan","MORGAN","FIRE SEED CAVES",{12,"lev2_fire1",CardSource::placed,"WCFay0"}},
    {69,"wcbott","Bertie","Bertie","BERTIE BOTT","HOGWARTS MAIN ENTRANCE",{14,"lev3_intro",CardSource::merchant,"SpawnThingy0"}},
    {48,"wcslytherin","Salazar","Salizar","SALAZAR","FIRE SEED CAVES",{12,"lev2_fire1",CardSource::spawn,"SpawnThingy2"}},
    {37,"wcvablatsky","Cassandra","Cassandra","CASSANDRA","LUMOS CHALLENGE",{15,"lev3_lumos",CardSource::placed,"WCVablatsky0"}},
    {62,"wcwildsmith","Ignatia","Ignatia","IGNATIA","FIRST FLOOR LANDING",{16,"lev3_predungeon",CardSource::merchant,"SpawnThingy0"}},
    {57,"wcollerton","Gifford","Gifford","GIFFORD","FIRST FLOOR LANDING",{16,"lev3_predungeon",CardSource::chest,"bronzechest0"}},
    {49,"wcketteridge","Elladora","Elladora","ELLADORA","POTIONS LESSON",{17,"lev3_dungeon",CardSource::placed,"WCKetteridge0"}},
    {96,"wcwoodcroft","Hengist","Hengist","HENGIST","POTIONS CHALLENGE",{18,"lev3_dungeonb",CardSource::placed,"WCWoodcroft0"}},
    {72,"wchufflepuff","Helga","Helga","HELGA","SNEAK UP TO THE TOWER",{22,"lev4_sneak",CardSource::chest,"GoldChest0"}},
    {82,"wcravenclaw","Rowena","Rowena","ROWENA","SNEAK DOWN FROM THE TOWER",{23,"lev4_sneak2",CardSource::merchant,"SpawnThingy0"}},
    {83,"wcplumpton","Roderic","Roderic","RODERIC","THE FORBIDDEN CORRIDOR",{24,"lev5_fluffy",CardSource::chest,"WoodChest0"}},
    {11,"wcherpo","Herpo","Herpo","HERPO","FOREST EDGE",{11,"lev2_fire2",CardSource::chest,"bronzechest0"}},
    {100,"wcpotter","Harry","Harry","HARRY POTTER","THE FINAL ENCOUNTER",{28,"lev5_final",CardSource::story_book,""}},
}};

// FEFolioPage.GetWizardText: hpmenu.int [text] wizard_card_new_<suffix> by card ID.
constexpr std::string_view BiographySuffix(unsigned id){
    switch(id){
    case 1:return "01";case 2:return "10";case 8:return "25";case 10:return "02";case 11:return "05";
    case 17:return "07";case 18:return "08";case 19:return "09";case 24:return "11";case 28:return "12";
    case 35:return "14";case 37:return "15";case 41:return "17";case 47:return "18";case 48:return "19";
    case 49:return "20";case 57:return "21";case 62:return "22";case 69:return "23";case 72:return "24";
    case 82:return "26";case 83:return "27";case 96:return "28";case 100:return "03";case 101:return "04b";
    default:return {};
    }
}
inline constexpr unsigned kHarryCardSlot=24;               // baseHarry.WizardCards[24], alone on page 7

inline constexpr unsigned kCardCount=static_cast<unsigned>(kWizardCards.size());
inline constexpr std::uint32_t kCardBits=(1U<<kCardCount)-1U;
inline constexpr unsigned kFolioPageSize=4;
inline constexpr unsigned kFolioPageCount=(kCardCount+kFolioPageSize-1)/kFolioPageSize;

constexpr char Lower(char c){return c>='A'&&c<='Z'?static_cast<char>(c-'A'+'a'):c;}
constexpr bool EqualFold(std::string_view a,std::string_view b){
    if(a.size()!=b.size())return false;
    for(std::size_t i=0;i<a.size();++i)if(Lower(a[i])!=Lower(b[i]))return false;
    return true;
}
// Accepts "HProps.WCMerlin", "hprops.wcmerlin" or the bare "WCMerlin".
constexpr std::string_view BareClass(std::string_view name){
    constexpr std::string_view prefix="hprops.";
    return name.size()>prefix.size()&&EqualFold(name.substr(0,prefix.size()),prefix)?name.substr(prefix.size()):name;
}

constexpr const WizardCard* FindCardById(unsigned id){
    for(const auto& card:kWizardCards)if(card.id==id)return &card;
    return nullptr;
}
constexpr const WizardCard* FindCardByClass(std::string_view name){
    const auto bare=BareClass(name);
    for(const auto& card:kWizardCards)if(EqualFold(card.class_name,bare))return &card;
    return nullptr;
}
constexpr unsigned CardIdForClass(std::string_view name){
    const auto* card=FindCardByClass(name);return card?card->id:0U;
}
// Folio slot of an owned card id, or kCardCount.
constexpr unsigned FolioSlot(unsigned id){
    for(unsigned i=0;i<kCardCount;++i)if(kWizardCards[i].id==id)return i;
    return kCardCount;
}
constexpr std::uint32_t SlotMask(unsigned id){
    const auto slot=FolioSlot(id);return slot<kCardCount?1U<<slot:0U;
}
constexpr unsigned CollectedCount(std::uint32_t mask){return static_cast<unsigned>(std::popcount(mask&kCardBits));}
// Saved earned_cards values: any bit outside the folio is corrupt.
constexpr bool ValidCardMask(std::uint32_t mask){return (mask&~kCardBits)==0;}

// Every card a campaign map awards, as folio bits.
constexpr std::uint32_t MapCardMask(unsigned campaign_map){
    std::uint32_t mask=0;
    for(unsigned i=0;i<kCardCount;++i)if(kWizardCards[i].award.campaign_map==campaign_map)mask|=1U<<i;
    return mask;
}
constexpr std::uint32_t MapCardMask(std::string_view map_stem){
    std::uint32_t mask=0;
    for(unsigned i=0;i<kCardCount;++i)if(EqualFold(kWizardCards[i].award.map_stem,map_stem))mask|=1U<<i;
    return mask;
}
// A card the map scene loads as a collectible pickup (kind 4). The intro
// reward is granted by the lesson flow and the secret card by StoryBook 6.
constexpr bool IsPickupSource(CardSource source){
    return source!=CardSource::lesson_reward&&source!=CardSource::story_book;
}
constexpr std::uint32_t MapPickupCardMask(unsigned campaign_map){
    std::uint32_t mask=0;
    for(unsigned i=0;i<kCardCount;++i)
        if(kWizardCards[i].award.campaign_map==campaign_map&&IsPickupSource(kWizardCards[i].award.source))mask|=1U<<i;
    return mask;
}
// The card a named map actor (placed card, chest, spawner) awards, if any.
constexpr const WizardCard* FindCardAward(std::string_view map_stem,std::string_view actor){
    for(const auto& card:kWizardCards)
        if(!card.award.actor.empty()&&EqualFold(card.award.map_stem,map_stem)&&EqualFold(card.award.actor,actor))return &card;
    return nullptr;
}
// Retail StoryBook 6 (after the Lev5_Final boss), leaving page StoryBook31:
// `numBeans < 250 || getNumCards() < 24` skips Dumbledore's secret-card pages,
// otherwise addcard(100). current_beans is retail numBeans (banked minus spent).
inline constexpr unsigned kSecretCardStoryBook=6;
inline constexpr std::string_view kSecretCardStoryPage="StoryBook31";
inline constexpr unsigned kSecretCardMinCards=24;
inline constexpr unsigned kSecretCardMinBeans=250;
constexpr bool StoryBookGrantsSecretCard(std::uint32_t mask,unsigned current_beans){
    return CollectedCount(mask)>=kSecretCardMinCards&&current_beans>=kSecretCardMinBeans;
}
// Retail FEBook.EndGame never grants a card (its addcard(100) is commented out);
// it only preselects card 100 on folio page 6 when all 25 cards are held.
constexpr bool EndGameSelectsSecretCard(std::uint32_t mask){
    return CollectedCount(mask)==kCardCount;
}
constexpr std::string_view SourceName(CardSource source){
    switch(source){
    case CardSource::placed:return "placed";
    case CardSource::chest:return "chest";
    case CardSource::spawn:return "spawn";
    case CardSource::merchant:return "merchant";
    case CardSource::lesson_reward:return "lesson_reward";
    case CardSource::story_book:return "story_book";
    }
    return "unknown";
}

constexpr bool ValidCardTable(){
    for(unsigned i=0;i<kCardCount;++i){
        const auto& a=kWizardCards[i];
        if(!a.id||a.class_name.empty()||a.label.empty()||a.location.empty()||a.location.size()>29)return false;
        if((a.award.source==CardSource::story_book)!=a.award.actor.empty())return false;
        for(unsigned j=i+1;j<kCardCount;++j){
            const auto& b=kWizardCards[j];
            if(a.id==b.id||EqualFold(a.class_name,b.class_name))return false;
            if(!a.award.actor.empty()&&EqualFold(a.award.map_stem,b.award.map_stem)&&EqualFold(a.award.actor,b.award.actor))return false;
        }
    }
    return true;
}
static_assert(ValidCardTable(),"wizard card ids, classes and award actors are unique");
static_assert(kCardCount==25&&kFolioPageCount==7,"the retail folio holds 25 cards on 7 pages");

} // namespace hpvr::quest::cards
