#include <ASGE/ASGE.hpp>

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
    QuestManager quests( vfs, bus );
    QuestEventRegistry& registry = quests.Registry();

    registry.RegisterNameFilter( entityTypes );
    registry.RegisterNameFilter( areas );
    registry.RegisterNameFilter( items );
    registry.RegisterNameFilter( dialogues );

    registry.Register<EnemyKilled>     ( "EnemyKilled",      {asge::reflect::FieldInfo::Make<&EnemyKilled::mTarget>("target")} );
    registry.Register<AreaEntered>     ( "AreaEntered",      {asge::reflect::FieldInfo::Make<&AreaEntered::mTarget>("target")} );
    registry.Register<ItemPickedUp>    ( "ItemPickedUp",     {asge::reflect::FieldInfo::Make<&ItemPickedUp::mTarget>("target")} );
    registry.Register<DialogueFinished>( "DialogueFinished", {asge::reflect::FieldInfo::Make<&DialogueFinished::mTarget>("target")} );

    registry.RegisterAction( "give_reward", [&]( QuestContext const& ) { LOG_INFO( "Reward given" ); } );

    registry.ConnectOnQuestStageEntered( []( QuestContext const& inCtx ) {
        LOG_INFO( "[{}] new stage '{}': {}", inCtx.QuestId(), inCtx.StageName(), inCtx.m_StageDef.m_Description );
    } );
    registry.ConnectOnQuestStageCompleted( []( QuestContext const& inCtx ) {
        LOG_INFO( "[{}] stage '{}' completed", inCtx.QuestId(), inCtx.StageName() );
    } );
    registry.ConnectOnQuestCompleted( []( QuestContext const& inCtx ) {
        LOG_INFO( "[{}] quest completed", inCtx.QuestId() );
    } );

    if ( auto r = quests.LoadQuestSet( "assets/questset.xml" ); !r )
    {
        r.LogError();
        return 1;
    }

    if ( auto r = quests.Start( "wolves_of_the_forest" ); !r )
    {
        r.LogError();
        return 1;
    }

    // Play the quest through, as gameplay code would
    bus.Emit( AreaEntered{ { 1 } } );                       // wolf_den (optional)
    for ( int i = 0; i < 5; ++i ) bus.Emit( EnemyKilled{ { 1 } } );   // wolf
    for ( int i = 0; i < 3; ++i ) bus.Emit( ItemPickedUp{ { 1 } } );  // wolf_pelt
    bus.Emit( DialogueFinished{ { 1 } } );                  // hunter_report

    return 0;
}
