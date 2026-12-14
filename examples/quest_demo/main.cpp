#include <ASGE/ASGE.hpp>
#include <ASGE/Game/Design/Quests/QuestLoader.hpp>

// ---- ids: small strong types, one per kind of thing -----------------------
struct EntityTypeId { std::uint32_t mValue = 0; bool operator==( EntityTypeId const& ) const = default; };
struct AreaId       { std::uint32_t mValue = 0; bool operator==( AreaId const& )       const = default; };
struct ItemId       { std::uint32_t mValue = 0; bool operator==( ItemId const& )       const = default; };
struct DialogueId   { std::uint32_t mValue = 0; bool operator==( DialogueId const& )   const = default; };

// ---- game events: plain structs with real types ---------------------------
struct EnemyKilled     { EntityTypeId mTarget; };
struct AreaEntered     { AreaId       mTarget; };
struct ItemPickedUp    { ItemId       mTarget; };
struct DialogueFinished{ DialogueId   mTarget; };

int main()
{
    using namespace asge::filesystem;
    using namespace asge::game::quest;
    using namespace asge::events;

    VirtualFileSystem vfs;
    if ( auto r = vfs.Mount( "assets", ASGE_QUEST_DEMO_ASSET_DIR ); !r )
    {
        r.LogError();
        return 1;
    }

    NameTable<EntityTypeId> entityTypes { { "wolf", { 1 } }, { "bear", { 2 } } };
    NameTable<AreaId>       areas       { { "wolf_den", { 1 } } };
    NameTable<ItemId>       items       { { "wolf_pelt", { 1 } } };
    NameTable<DialogueId>   dialogues   { { "hunter_report", { 1 } } };

    EventBus bus;
    QuestEventRegistry registry(bus);

    registry.RegisterNameFilter( entityTypes );
    registry.RegisterNameFilter( areas );
    registry.RegisterNameFilter( items );
    registry.RegisterNameFilter( dialogues );

    registry.Register<EnemyKilled>     ( "EnemyKilled",      {asge::reflect::FieldInfo::Make<&EnemyKilled::mTarget>("target")} );
    registry.Register<AreaEntered>     ( "AreaEntered",      {asge::reflect::FieldInfo::Make<&AreaEntered::mTarget>("target")} );
    registry.Register<ItemPickedUp>    ( "ItemPickedUp",     {asge::reflect::FieldInfo::Make<&ItemPickedUp::mTarget>("target")} );
    registry.Register<DialogueFinished>( "DialogueFinished", {asge::reflect::FieldInfo::Make<&DialogueFinished::mTarget>("target")} );

    registry.RegisterAction( "give_reward", [&]( QuestContext const& ) { LOG_INFO( "Reward given" ); } );

    QuestLoaderContext ctx{ .m_Registry = registry, .m_Vfs = vfs };
    auto result = QuestSetLoader( "assets/questset.xml", ctx );
    if ( !result )
    {
        result.LogError();
        return 1;
    }

    return 0;
}