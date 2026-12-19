#include <ASGE/Game/Design/Quests/QuestManager.hpp>


// ---- ids: small strong types, one per kind of thing -----------------------
struct EntityTypeId { std::uint32_t mValue = 0; bool operator==( EntityTypeId const& ) const = default; };
struct AreaId       { std::uint32_t mValue = 0; bool operator==( AreaId const& )       const = default; };
struct ItemId       { std::uint32_t mValue = 0; bool operator==( ItemId const& )       const = default; };
struct DialogueId   { std::uint32_t mValue = 0; bool operator==( DialogueId const& )   const = default; };

// ---- game events: plain structs with real types ---------------------------
struct EnemyKilled     { EntityTypeId m_Target; };
struct AreaEntered     { AreaId       m_Target; };
struct ItemPickedUp    { ItemId       m_Target; };
struct DialogueFinished{ DialogueId   m_Target; };
struct NpcDied         { EntityTypeId m_Target; };

// ---- actions and conditions: their fields are the XML attributes ------------
struct GiveReward : asge::game::quest::Action    {};
struct MinLevel   : asge::game::quest::Condition { int m_Value{}; };

ASGE_REFLECT_DERIVED( GiveReward, asge::game::quest::Action );
ASGE_REFLECT_DERIVED( MinLevel,   asge::game::quest::Condition, &T::m_Value );

ASGE_REFLECT( EnemyKilled,      &T::m_Target );
ASGE_REFLECT( AreaEntered,      &T::m_Target );
ASGE_REFLECT( ItemPickedUp,     &T::m_Target );
ASGE_REFLECT( DialogueFinished, &T::m_Target );
ASGE_REFLECT( NpcDied,          &T::m_Target );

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

    NameTable<EntityTypeId> entityTypes { { "wolf", { 1 } }, { "bear", { 2 } }, { "hunter", { 3 } } };
    NameTable<AreaId>       areas       { { "wolf_den", { 1 } } };
    NameTable<ItemId>       items       { { "wolf_pelt", { 1 } } };
    NameTable<DialogueId>   dialogues   { { "hunter_report", { 1 } }, { "hunter_verdict", { 2 } } };

    EventBus bus;
    QuestManager quests( vfs, bus );
    QuestEventRegistry& registry = quests.Registry();

    registry.RegisterNameFilter( entityTypes );
    registry.RegisterNameFilter( areas );
    registry.RegisterNameFilter( items );
    registry.RegisterNameFilter( dialogues );

    auto const check = []( auto const& inResult ) { if ( !inResult ) inResult.LogError(); };

    check( registry.Register<EnemyKilled>     ( "EnemyKilled" ) );
    check( registry.Register<AreaEntered>     ( "AreaEntered" ) );
    check( registry.Register<ItemPickedUp>    ( "ItemPickedUp" ) );
    check( registry.Register<DialogueFinished>( "DialogueFinished" ) );

    check( registry.Register<NpcDied>         ( "NpcDied" ) );

    check( registry.RegisterAction<GiveReward>( []( GiveReward const&, QuestContext const& ) { LOG_INFO( "Reward given" ); } ) );

    // Conditions answer questions about game state
    int playerLevel = 3;
    check( registry.RegisterCondition<MinLevel>(
        [&playerLevel]( MinLevel const& inArgs, QuestContext const& ) { return playerLevel >= inArgs.m_Value; } ) );

    quests.ConnectOnQuestStageEntered( []( QuestContext const& inCtx ) {
        LOG_INFO( "[{}] new stage '{}': {}", inCtx.QuestId(), inCtx.StageName(), inCtx.m_StageDef.m_Description );
    } );
    quests.ConnectOnQuestStageCompleted( []( QuestContext const& inCtx ) {
        LOG_INFO( "[{}] stage '{}' completed", inCtx.QuestId(), inCtx.StageName() );
    } );
    quests.ConnectOnQuestCompleted( []( QuestContext const& inCtx ) {
        LOG_INFO( "[{}] quest completed", inCtx.QuestId() );
    } );
    quests.ConnectOnQuestFailed( []( QuestContext const& inCtx ) {
        LOG_INFO( "[{}] quest failed", inCtx.QuestId() );
    } );

    if ( auto r = quests.LoadQuestSet( "assets/questset.xml" ); !r )
    {
        r.LogError();
        return 1;
    }

    auto const start = [&quests]( asge::str::StringView inId ) {
        if ( auto r = quests.Start( inId ); !r ) r.LogError();
    };
    auto const report = [&quests]( asge::str::StringView inId ) {
        LOG_INFO( "[{}] state: {}, can start: {}", inId, StateName( quests.Find( inId )->m_State ),
            quests.CanStart( inId ) ? "yes" : "no" );
    };

    // 1. The hunter's quest is gated behind the wolves one
    report( "the_hunters_trust" );

    // Play the first quest through, as gameplay code would
    start( "wolves_of_the_forest" );
    bus.Emit( AreaEntered{ { 1 } } );                                 // wolf_den (optional)
    for ( int i = 0; i < 5; ++i ) bus.Emit( EnemyKilled{ { 1 } } );   // wolf
    for ( int i = 0; i < 3; ++i ) bus.Emit( ItemPickedUp{ { 1 } } );  // wolf_pelt
    bus.Emit( DialogueFinished{ { 1 } } );                            // hunter_report

    // 2. Siding with the hunter locks the poacher's quest
    report( "the_hunters_trust" );
    report( "the_poachers_deal" );
    start( "the_hunters_trust" );
    report( "the_poachers_deal" );
    bus.Emit( AreaEntered{ { 1 } } );                                 // wolf_den

    // 3. Save, let the hunter die, then load the save
    auto const save = quests.SaveProgress();
    bus.Emit( NpcDied{ { 3 } } );                                     // hunter
    report( "the_hunters_trust" );

    if ( auto r = quests.LoadProgress( save ); !r )
    {
        r.LogError();
        return 1;
    }
    report( "the_hunters_trust" );

    // 4. The choice picks the ending
    quests.Flags().Set( quests.Flags().Find( "spared_pup" ), true );
    bus.Emit( DialogueFinished{ { 2 } } );                            // hunter_verdict
    LOG_INFO( "The hunter trusts you: {}", quests.Flags().GetByName( "hunter_trusts_you" ) ? "yes" : "no" );

    return 0;
}
