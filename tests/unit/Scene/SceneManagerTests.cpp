#include <ASGE/Game/Scene/SceneManager.hpp>
#include <ASGE/Game/Scene/SceneSerializer.hpp>
#include <ASGE/Core/ECS/Registry.hpp>
#include <ASGE/Core/ECS/Hierarchy.hpp>
#include <ASGE/Core/Filesystem/VirtualFileSystem.hpp>
#include <ASGE/Game/Components/Velocity.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <string>

namespace
{

using namespace asge::game::scene;
using asge::game::components::Velocity;
using asge::ecs::components::Hierarchy;
using asge::errors::EcsError;
using asge::errors::SceneError;

class SceneManagerTest : public ::testing::Test
{
protected:
    std::filesystem::path m_Root;
    std::filesystem::path m_ScenePath;
    asge::filesystem::VirtualFileSystem m_Vfs;

    void SetUp() override
    {
        auto const uniqueName = "asge_scene_manager_test_"
            + std::to_string(reinterpret_cast<std::uintptr_t>(this));
        m_Root = std::filesystem::temp_directory_path() / uniqueName;
        m_ScenePath = m_Root / "scene.toml";

        std::filesystem::create_directories(m_Root);
        ASSERT_TRUE(m_Vfs.Mount("scenes", m_Root.string()).IsOk());
    }

    void TearDown() override
    {
        std::error_code ec;
        std::filesystem::remove_all(m_Root, ec);
    }

    // Writes a minimal valid scene file (one entity with a Velocity) via
    // SceneSerializer::Save, so tests don't need to hand-author TOML.
    void WriteValidScene( std::filesystem::path const& inPath, float inDX = 1.0f )
    {
        asge::ecs::Registry seed;
        auto entity = seed.CreateEntity();
        ASSERT_TRUE(entity.IsOk());
        ASSERT_TRUE(seed.AddComponent( entity.Value(), Velocity{ inDX, 0.0f } ).IsOk());

        SceneSerializer serializer{ m_Vfs };
        ASSERT_TRUE(serializer.Save( seed, inPath ).IsOk());
    }

    // Entity in the active scene whose Velocity::m_DX is inMarker -- a stable
    // identity across snapshot/restore, which hands out brand new Entity ids.
    asge::ecs::Entity FindByMarker( SceneManager& inManager, float inMarker )
    {
        for ( auto entity : inManager.ActiveEntities() )
        {
            auto velocity = inManager.GetRegistry().GetComponent<Velocity>( entity );
            if ( velocity && velocity.Value().get().m_DX == inMarker ) return entity;
        }
        return asge::ecs::Entity::Null();
    }

    // Marker 1 is the root, 2 and 3 its children in that order.
    void BuildFamily( SceneManager& inManager )
    {
        auto& registry = inManager.GetRegistry();
        auto const root = FindByMarker( inManager, 1.0f );
        ASSERT_NE( root, asge::ecs::Entity::Null() );
        for ( float marker : { 2.0f, 3.0f } )
        {
            auto child = inManager.CreateEntity();
            ASSERT_TRUE( child.IsOk() );
            ASSERT_TRUE( registry.AddComponent( child.Value(), Velocity{ marker, 0.0f } ).IsOk() );
            asge::ecs::components::AttachChild( registry, root, child.Value() );
        }
    }

    void ExpectFamilyIntact( SceneManager& inManager )
    {
        auto& registry = inManager.GetRegistry();
        auto const root = FindByMarker( inManager, 1.0f );
        auto const first = FindByMarker( inManager, 2.0f );
        auto const second = FindByMarker( inManager, 3.0f );
        ASSERT_NE( root, asge::ecs::Entity::Null() );
        ASSERT_NE( first, asge::ecs::Entity::Null() );
        ASSERT_NE( second, asge::ecs::Entity::Null() );

        auto const& rootLinks = registry.GetComponent<Hierarchy>( root ).Value().get();
        EXPECT_EQ( rootLinks.m_Parent, asge::ecs::Entity::Null() );
        EXPECT_EQ( rootLinks.m_FirstChild, first );
        EXPECT_EQ( rootLinks.m_LastChild, second );

        auto const& firstLinks = registry.GetComponent<Hierarchy>( first ).Value().get();
        EXPECT_EQ( firstLinks.m_Parent, root );
        EXPECT_EQ( firstLinks.m_NextSibling, second );

        auto const& secondLinks = registry.GetComponent<Hierarchy>( second ).Value().get();
        EXPECT_EQ( secondLinks.m_Parent, root );
        EXPECT_EQ( secondLinks.m_PrevSibling, first );
    }
};

// ─── LoadScene ──────────────────────────────────────────────────────────────

TEST_F(SceneManagerTest, LoadScene_ValidFile_PopulatesActiveEntitiesAndRecordsPath)
{
    WriteValidScene(m_ScenePath, 5.0f);

    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());

    auto active = manager.ActiveEntities();
    ASSERT_EQ(active.size(), 1u);
    EXPECT_FLOAT_EQ(manager.GetRegistry().GetComponent<Velocity>(active[0]).Value().get().m_DX, 5.0f);

    ASSERT_TRUE(manager.CurrentScenePath().has_value());
    EXPECT_EQ(*manager.CurrentScenePath(), "scenes/scene.toml");
}

TEST_F(SceneManagerTest, LoadScene_InvalidPathLeavesActiveSceneUntouched)
{
    WriteValidScene(m_ScenePath, 5.0f);

    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());

    auto result = manager.LoadScene("scenes/does_not_exist.toml");
    EXPECT_FALSE(result.IsOk());

    // The failed load never touched the scene already active -- not even
    // by suspending it into a snapshot before finding out the new load fails.
    auto active = manager.ActiveEntities();
    ASSERT_EQ(active.size(), 1u);
    EXPECT_FLOAT_EQ(manager.GetRegistry().GetComponent<Velocity>(active[0]).Value().get().m_DX, 5.0f);
    ASSERT_TRUE(manager.CurrentScenePath().has_value());
    EXPECT_EQ(*manager.CurrentScenePath(), "scenes/scene.toml");
    EXPECT_EQ(manager.CachedSceneCount(), 0u); // never suspended
}

// ─── LoadSceneFromFile ──────────────────────────────────────────────────────

TEST_F(SceneManagerTest, LoadSceneFromFile_ValidFile_PopulatesActiveEntitiesAndRecordsPathAsString)
{
    WriteValidScene(m_ScenePath, 5.0f);

    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath).IsOk());

    auto active = manager.ActiveEntities();
    ASSERT_EQ(active.size(), 1u);
    EXPECT_FLOAT_EQ(manager.GetRegistry().GetComponent<Velocity>(active[0]).Value().get().m_DX, 5.0f);

    ASSERT_TRUE(manager.CurrentScenePath().has_value());
    EXPECT_EQ(*manager.CurrentScenePath(), m_ScenePath.string());
}

TEST_F(SceneManagerTest, LoadSceneFromFile_InvalidPathLeavesActiveSceneUntouched)
{
    WriteValidScene(m_ScenePath, 5.0f);

    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath).IsOk());

    auto result = manager.LoadSceneFromFile(m_Root / "does_not_exist.toml");
    EXPECT_FALSE(result.IsOk());

    // The failed load never touched the scene already active -- not even
    // by suspending it into a snapshot before finding out the new load fails.
    auto active = manager.ActiveEntities();
    ASSERT_EQ(active.size(), 1u);
    EXPECT_FLOAT_EQ(manager.GetRegistry().GetComponent<Velocity>(active[0]).Value().get().m_DX, 5.0f);
    ASSERT_TRUE(manager.CurrentScenePath().has_value());
    EXPECT_EQ(*manager.CurrentScenePath(), m_ScenePath.string());
    EXPECT_EQ(manager.CachedSceneCount(), 0u); // never suspended
}

TEST_F(SceneManagerTest, LoadSceneFromFile_AlreadyActiveSceneIsANoOp)
{
    WriteValidScene(m_ScenePath, 5.0f);
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath).IsOk());

    ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath).IsOk());
    EXPECT_EQ(manager.CachedSceneCount(), 0u); // never became "resident but inactive" against itself
}

TEST_F(SceneManagerTest, LoadSceneFromFile_SwapAwayAndBackPreservesLiveStateInsteadOfReloadingFromDisk)
{
    WriteValidScene(m_ScenePath, 5.0f); // on disk: m_DX == 5.0
    auto const otherPath = m_Root / "other.toml";
    WriteValidScene(otherPath, 1.0f);

    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath).IsOk());

    // Mutate the live entity to a value that exists only in memory, never
    // written back to scene.toml.
    auto entity = manager.ActiveEntities().at(0);
    manager.GetRegistry().GetComponent<Velocity>(entity).Value().get().m_DX = 999.0f;

    ASSERT_TRUE(manager.LoadSceneFromFile(otherPath).IsOk());
    EXPECT_EQ(manager.CachedSceneCount(), 1u); // scene.toml still resident, just not active

    ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath).IsOk());
    auto active = manager.ActiveEntities();
    ASSERT_EQ(active.size(), 1u);
    EXPECT_FLOAT_EQ(manager.GetRegistry().GetComponent<Velocity>(active[0]).Value().get().m_DX, 999.0f);
}

TEST_F(SceneManagerTest, LoadSceneFromFile_SameSceneLoadedViaVirtualPathIsATrackedAsADistinctScene)
{
    WriteValidScene(m_ScenePath, 5.0f);

    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk()); // tagged with the virtual path

    // Same file on disk, but requested by its real path -- a distinct
    // SceneId, so this is treated as a second, unrelated load rather than a
    // residency hit against the virtual-path scene.
    ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath).IsOk());

    EXPECT_EQ(manager.GetRegistry().AllEntities().size(), 1u); // scenes/scene.toml suspended, not live
    EXPECT_EQ(manager.CachedSceneCount(), 1u); // scenes/scene.toml resident-inactive, real path active
    ASSERT_TRUE(manager.CurrentScenePath().has_value());
    EXPECT_EQ(*manager.CurrentScenePath(), m_ScenePath.string());
}

// ─── The shared Registry holds only the active scene -- others are suspended ──

TEST_F(SceneManagerTest, GetRegistry_HoldsOnlyTheActiveScenesEntitiesNotOtherResidentOnes)
{
    WriteValidScene(m_ScenePath, 5.0f);
    auto const pathB = m_Root / "b.toml";
    WriteValidScene(pathB, 1.0f);

    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    ASSERT_TRUE(manager.LoadScene("scenes/b.toml").IsOk()); // scene.toml suspended, not live

    // Only b.toml's entity is actually live -- a consumer that just
    // enumerates the whole Registry (RenderSystem, AnimatorSystem, ...)
    // sees exactly one scene's entities, never a mix of two.
    EXPECT_EQ(manager.GetRegistry().AllEntities().size(), 1u);
    EXPECT_EQ(manager.ActiveEntities().size(), 1u);
    EXPECT_TRUE(manager.EntitiesInScene("scenes/scene.toml").empty()); // suspended, not live

    EXPECT_EQ(manager.CachedSceneCount(), 1u); // still resident, just as a snapshot
}

// ─── UnloadScene ────────────────────────────────────────────────────────────

TEST_F(SceneManagerTest, UnloadScene_DestroysActiveEntitiesAndClearsCurrentPath)
{
    WriteValidScene(m_ScenePath);
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());

    manager.UnloadScene();

    EXPECT_TRUE(manager.ActiveEntities().empty());
    EXPECT_TRUE(manager.GetRegistry().AllEntities().empty()); // nothing else was resident
    EXPECT_FALSE(manager.CurrentScenePath().has_value());
}

TEST_F(SceneManagerTest, UnloadScene_OnlyDestroysTheActiveScenesEntitiesLeavingOthersResident)
{
    WriteValidScene(m_ScenePath, 5.0f);
    auto const pathB = m_Root / "b.toml";
    WriteValidScene(pathB);

    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());

    // In-memory mutation that would survive a snapshot restore but not a
    // real reload -- proves scene.toml's suspended snapshot is untouched
    // below, not just that its entity count is unchanged.
    auto entity = manager.ActiveEntities().at(0);
    manager.GetRegistry().GetComponent<Velocity>(entity).Value().get().m_DX = 999.0f;

    ASSERT_TRUE(manager.LoadScene("scenes/b.toml").IsOk()); // b.toml active, scene.toml suspended

    manager.UnloadScene(); // unloads b.toml, the active one

    EXPECT_FALSE(manager.CurrentScenePath().has_value());
    EXPECT_EQ(manager.CachedSceneCount(), 1u); // scene.toml's snapshot untouched

    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk()); // restored from snapshot, not disk
    auto active = manager.ActiveEntities();
    ASSERT_EQ(active.size(), 1u);
    EXPECT_FLOAT_EQ(manager.GetRegistry().GetComponent<Velocity>(active[0]).Value().get().m_DX, 999.0f);
}

// ─── RenameActiveScene ──────────────────────────────────────────────────────

TEST_F(SceneManagerTest, RenameActiveScene_RetagsActiveEntitiesAndUpdatesCurrentPath)
{
    WriteValidScene(m_ScenePath);
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());

    manager.RenameActiveScene("scenes/renamed.toml");

    ASSERT_TRUE(manager.CurrentScenePath().has_value());
    EXPECT_EQ(*manager.CurrentScenePath(), "scenes/renamed.toml");
    EXPECT_EQ(manager.ActiveEntities().size(), 1u); // still findable, now under the new path
    EXPECT_TRUE(manager.EntitiesInScene("scenes/scene.toml").empty()); // nothing left under the old one
}

TEST_F(SceneManagerTest, RenameActiveScene_LeavesOtherResidentScenesUntouched)
{
    WriteValidScene(m_ScenePath);
    auto const pathB = m_Root / "b.toml";
    WriteValidScene(pathB);

    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    ASSERT_TRUE(manager.LoadScene("scenes/b.toml").IsOk()); // b.toml active, scene.toml resident-inactive

    manager.RenameActiveScene("scenes/renamed.toml");

    // b.toml is the (now-renamed) active scene, so EntitiesInScene sees it
    // directly in the live Registry.
    EXPECT_TRUE(manager.EntitiesInScene("scenes/b.toml").empty()); // nothing left tagged under the old identity
    EXPECT_EQ(manager.EntitiesInScene("scenes/renamed.toml").size(), 1u);

    // scene.toml is merely snapshotted (suspended, not active) at this point
    // -- EntitiesInScene only ever sees the live Registry, so it correctly
    // reports empty here (see its own doc comment); switching back to it is
    // what actually proves the unrelated rename didn't touch its snapshot.
    EXPECT_TRUE(manager.EntitiesInScene("scenes/scene.toml").empty());
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    EXPECT_EQ(manager.ActiveEntities().size(), 1u); // untouched
}

TEST_F(SceneManagerTest, RenameActiveScene_WithNothingActiveJustEstablishesThePath)
{
    SceneManager manager{ m_Vfs }; // nothing loaded -- the File > New case, nothing to retag

    manager.RenameActiveScene("scenes/untitled.toml");

    ASSERT_TRUE(manager.CurrentScenePath().has_value());
    EXPECT_EQ(*manager.CurrentScenePath(), "scenes/untitled.toml");
    EXPECT_TRUE(manager.ActiveEntities().empty());
}

// ─── SaveScene ──────────────────────────────────────────────────────────────

TEST_F(SceneManagerTest, SaveScene_SavesOnlyTheActiveScenesEntities)
{
    SceneManager manager{ m_Vfs }; // never loaded anything
    auto entity = manager.GetRegistry().CreateEntity();
    ASSERT_TRUE(entity.IsOk());
    ASSERT_TRUE(manager.GetRegistry().AddComponent( entity.Value(), Velocity{ 9.0f, 9.0f } ).IsOk());
    // Note: an entity added directly like this has no SceneId, so it's
    // resident but belongs to no scene -- ActiveEntities() (nullopt path)
    // correctly ignores it too; SaveScene below is really exercised by the
    // next test, which is the one that actually has an active scene.

    auto const outPath = m_Root / "saved.toml";
    ASSERT_TRUE(manager.SaveScene(outPath).IsOk()); // no active scene -> saves nothing

    SceneManager reloaded{ m_Vfs };
    ASSERT_TRUE(reloaded.LoadScene("scenes/saved.toml").IsOk());
    EXPECT_TRUE(reloaded.ActiveEntities().empty());
}

TEST_F(SceneManagerTest, SaveScene_DoesNotLeakOtherResidentScenesEntities)
{
    WriteValidScene(m_ScenePath, 5.0f);
    auto const pathB = m_Root / "b.toml";
    WriteValidScene(pathB, 1.0f);

    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    ASSERT_TRUE(manager.LoadScene("scenes/b.toml").IsOk()); // b.toml active, scene.toml resident-inactive

    auto const outPath = m_Root / "saved.toml";
    ASSERT_TRUE(manager.SaveScene(outPath).IsOk());

    SceneManager reloaded{ m_Vfs };
    ASSERT_TRUE(reloaded.LoadScene("scenes/saved.toml").IsOk());

    auto active = reloaded.ActiveEntities();
    ASSERT_EQ(active.size(), 1u); // only b.toml's entity, not scene.toml's too
    EXPECT_FLOAT_EQ(reloaded.GetRegistry().GetComponent<Velocity>(active[0]).Value().get().m_DX, 1.0f);
}

// ─── RequestLoad / RequestUnload / ApplyPendingTransition ──────────────────

TEST_F(SceneManagerTest, RequestLoad_DoesNotApplyUntilApplyPendingTransition)
{
    WriteValidScene(m_ScenePath, 5.0f);
    SceneManager manager{ m_Vfs };

    manager.RequestLoad("scenes/scene.toml");
    EXPECT_TRUE(manager.HasPendingTransition());
    EXPECT_TRUE(manager.ActiveEntities().empty()); // not applied yet

    ASSERT_TRUE(manager.ApplyPendingTransition().IsOk());
    EXPECT_FALSE(manager.HasPendingTransition());
    EXPECT_EQ(manager.ActiveEntities().size(), 1u);
}

TEST_F(SceneManagerTest, RequestUnload_DoesNotApplyUntilApplyPendingTransition)
{
    WriteValidScene(m_ScenePath);
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());

    manager.RequestUnload();
    EXPECT_TRUE(manager.HasPendingTransition());
    EXPECT_EQ(manager.ActiveEntities().size(), 1u); // not applied yet

    ASSERT_TRUE(manager.ApplyPendingTransition().IsOk());
    EXPECT_FALSE(manager.HasPendingTransition());
    EXPECT_TRUE(manager.ActiveEntities().empty());
    EXPECT_FALSE(manager.CurrentScenePath().has_value());
}

TEST_F(SceneManagerTest, ApplyPendingTransition_NothingPendingIsNoOp)
{
    SceneManager manager{ m_Vfs };
    EXPECT_FALSE(manager.HasPendingTransition());
    EXPECT_TRUE(manager.ApplyPendingTransition().IsOk());
}

TEST_F(SceneManagerTest, RequestLoad_OverwritesAnEarlierPendingRequest)
{
    WriteValidScene(m_ScenePath, 5.0f);
    SceneManager manager{ m_Vfs };

    manager.RequestUnload();
    manager.RequestLoad("scenes/scene.toml"); // supersedes the unload above

    ASSERT_TRUE(manager.ApplyPendingTransition().IsOk());
    EXPECT_EQ(manager.ActiveEntities().size(), 1u);
}

TEST_F(SceneManagerTest, ApplyPendingTransition_FailedLoadStillClearsPendingAndLeavesActiveSceneIntact)
{
    WriteValidScene(m_ScenePath, 5.0f);
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());

    manager.RequestLoad("scenes/does_not_exist.toml");
    auto result = manager.ApplyPendingTransition();

    EXPECT_FALSE(result.IsOk());
    EXPECT_FALSE(manager.HasPendingTransition()); // not stuck pending forever

    auto active = manager.ActiveEntities();
    ASSERT_EQ(active.size(), 1u);
    EXPECT_FLOAT_EQ(manager.GetRegistry().GetComponent<Velocity>(active[0]).Value().get().m_DX, 5.0f);
    EXPECT_EQ(manager.CachedSceneCount(), 0u); // never suspended
}

// ─── Residency: LoadScene() only reads from disk once per distinct path ───────

TEST_F(SceneManagerTest, LoadScene_AlreadyActiveSceneIsANoOp)
{
    WriteValidScene(m_ScenePath, 5.0f);
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());

    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    EXPECT_EQ(manager.CachedSceneCount(), 0u); // never became "resident but inactive" against itself
}

TEST_F(SceneManagerTest, LoadScene_SwapAwayAndBackPreservesLiveStateInsteadOfReloadingFromDisk)
{
    WriteValidScene(m_ScenePath, 5.0f); // on disk: m_DX == 5.0
    auto const otherPath = m_Root / "other.toml";
    WriteValidScene(otherPath, 1.0f);

    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());

    // Mutate the live entity to a value that exists only in memory, never
    // written back to scene.toml.
    auto entity = manager.ActiveEntities().at(0);
    manager.GetRegistry().GetComponent<Velocity>(entity).Value().get().m_DX = 999.0f;

    ASSERT_TRUE(manager.LoadScene("scenes/other.toml").IsOk());
    EXPECT_EQ(manager.CachedSceneCount(), 1u); // scene.toml still resident, just not active

    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    auto active = manager.ActiveEntities();
    ASSERT_EQ(active.size(), 1u);

    // 999.0, not 5.0 -- the same entity that was already resident, not a
    // fresh disk read.
    EXPECT_FLOAT_EQ(manager.GetRegistry().GetComponent<Velocity>(active[0]).Value().get().m_DX, 999.0f);
}

TEST_F(SceneManagerTest, CachedSceneCount_TracksResidentButInactiveScenes)
{
    WriteValidScene(m_ScenePath);
    auto const pathB = m_Root / "b.toml";
    auto const pathC = m_Root / "c.toml";
    WriteValidScene(pathB);
    WriteValidScene(pathC);

    SceneManager manager{ m_Vfs };
    EXPECT_EQ(manager.CachedSceneCount(), 0u);

    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    EXPECT_EQ(manager.CachedSceneCount(), 0u); // only one resident scene, and it's active

    ASSERT_TRUE(manager.LoadScene("scenes/b.toml").IsOk());
    EXPECT_EQ(manager.CachedSceneCount(), 1u); // scene.toml still resident, now inactive

    ASSERT_TRUE(manager.LoadScene("scenes/c.toml").IsOk());
    EXPECT_EQ(manager.CachedSceneCount(), 2u); // b.toml resident-inactive too now

    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    EXPECT_EQ(manager.CachedSceneCount(), 2u); // scene.toml active again, b.toml + c.toml resident-inactive
}

// ─── EvictCachedScene / ClearCache ──────────────────────────────────────────

TEST_F(SceneManagerTest, EvictCachedScene_ForcesTheNextLoadToReadFromDiskAgain)
{
    WriteValidScene(m_ScenePath, 5.0f);
    auto const otherPath = m_Root / "other.toml";
    WriteValidScene(otherPath);

    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());

    // In-memory mutation that would survive a residency hit but not a real reload.
    auto entity = manager.ActiveEntities().at(0);
    manager.GetRegistry().GetComponent<Velocity>(entity).Value().get().m_DX = 999.0f;

    ASSERT_TRUE(manager.LoadScene("scenes/other.toml").IsOk());
    ASSERT_EQ(manager.CachedSceneCount(), 1u);

    manager.EvictCachedScene("scenes/scene.toml");
    EXPECT_EQ(manager.CachedSceneCount(), 0u);

    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    auto active = manager.ActiveEntities();
    ASSERT_EQ(active.size(), 1u);
    EXPECT_FLOAT_EQ(manager.GetRegistry().GetComponent<Velocity>(active[0]).Value().get().m_DX, 5.0f); // disk value, not 999
}

TEST_F(SceneManagerTest, EvictCachedScene_NeverEvictsTheActiveScene)
{
    WriteValidScene(m_ScenePath, 5.0f);
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());

    manager.EvictCachedScene("scenes/scene.toml"); // it's active, not "cached"

    EXPECT_EQ(manager.ActiveEntities().size(), 1u); // untouched
    ASSERT_TRUE(manager.CurrentScenePath().has_value());
    EXPECT_EQ(*manager.CurrentScenePath(), "scenes/scene.toml");
}

TEST_F(SceneManagerTest, ClearCache_RemovesEveryResidentButInactiveScene)
{
    WriteValidScene(m_ScenePath);
    auto const pathB = m_Root / "b.toml";
    WriteValidScene(pathB);

    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    ASSERT_TRUE(manager.LoadScene("scenes/b.toml").IsOk());
    ASSERT_EQ(manager.CachedSceneCount(), 1u);

    manager.ClearCache();
    EXPECT_EQ(manager.CachedSceneCount(), 0u);
    EXPECT_EQ(manager.ActiveEntities().size(), 1u); // b.toml, still active, untouched
}

TEST_F(SceneManagerTest, UnloadScene_DoesNotLeaveTheUnloadedSceneResident)
{
    WriteValidScene(m_ScenePath, 5.0f);
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());

    // In-memory mutation that would survive residency but not a real reload.
    auto entity = manager.ActiveEntities().at(0);
    manager.GetRegistry().GetComponent<Velocity>(entity).Value().get().m_DX = 999.0f;

    manager.UnloadScene();
    EXPECT_EQ(manager.CachedSceneCount(), 0u); // discarded, not left resident

    // Reloading it has to hit disk again -- the mutation above is gone.
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    auto active = manager.ActiveEntities();
    ASSERT_EQ(active.size(), 1u);
    EXPECT_FLOAT_EQ(manager.GetRegistry().GetComponent<Velocity>(active[0]).Value().get().m_DX, 5.0f);
}

// ─── CreateEntity ───────────────────────────────────────────────────────────

TEST_F(SceneManagerTest, CreateEntity_ActiveSceneTagsEntityAndItAppearsInActiveEntities)
{
    WriteValidScene(m_ScenePath);
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk()); // one entity already resident

    auto created = manager.CreateEntity();
    ASSERT_TRUE(created.IsOk());

    auto active = manager.ActiveEntities();
    ASSERT_EQ(active.size(), 2u);
    EXPECT_NE(std::find(active.begin(), active.end(), created.Value()), active.end());
}

TEST_F(SceneManagerTest, CreateEntity_SurvivesASaveSceneRoundTrip)
{
    WriteValidScene(m_ScenePath, 5.0f);
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk()); // one entity already resident

    ASSERT_TRUE(manager.CreateEntity().IsOk());
    EXPECT_EQ(manager.ActiveEntities().size(), 2u);

    auto const outPath = m_Root / "created.toml";
    ASSERT_TRUE(manager.SaveScene(outPath).IsOk());

    SceneManager reloaded{ m_Vfs };
    ASSERT_TRUE(reloaded.LoadScene("scenes/created.toml").IsOk());
    EXPECT_EQ(reloaded.ActiveEntities().size(), 2u);
}

TEST_F(SceneManagerTest, CreateEntity_NoActiveSceneReturnsNoActiveSceneError)
{
    SceneManager manager{ m_Vfs }; // never loaded/created anything

    auto result = manager.CreateEntity();
    ASSERT_FALSE(result.IsOk());
    EXPECT_EQ(result.Code(), make_error_code(SceneError::NoActiveScene));
}

// ─── DuplicateEntity ────────────────────────────────────────────────────────

TEST_F(SceneManagerTest, DuplicateEntity_CopiesSerializableComponentsAndTagsIntoActiveScene)
{
    WriteValidScene(m_ScenePath, 5.0f);
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    auto const source = manager.ActiveEntities().at(0);

    auto duplicated = manager.DuplicateEntity(source);
    ASSERT_TRUE(duplicated.IsOk());
    EXPECT_NE(duplicated.Value(), source);

    auto active = manager.ActiveEntities();
    ASSERT_EQ(active.size(), 2u);
    EXPECT_FLOAT_EQ(
        manager.GetRegistry().GetComponent<Velocity>(duplicated.Value()).Value().get().m_DX, 5.0f);
}

TEST_F(SceneManagerTest, DuplicateEntity_SurvivesASaveSceneRoundTripAsTwoEntities)
{
    WriteValidScene(m_ScenePath, 5.0f);
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    auto const source = manager.ActiveEntities().at(0);
    ASSERT_TRUE(manager.DuplicateEntity(source).IsOk());

    auto const outPath = m_Root / "duplicated.toml";
    ASSERT_TRUE(manager.SaveScene(outPath).IsOk());

    SceneManager reloaded{ m_Vfs };
    ASSERT_TRUE(reloaded.LoadScene("scenes/duplicated.toml").IsOk());

    auto active = reloaded.ActiveEntities();
    ASSERT_EQ(active.size(), 2u);
    EXPECT_FLOAT_EQ(reloaded.GetRegistry().GetComponent<Velocity>(active[0]).Value().get().m_DX, 5.0f);
    EXPECT_FLOAT_EQ(reloaded.GetRegistry().GetComponent<Velocity>(active[1]).Value().get().m_DX, 5.0f);
}

TEST_F(SceneManagerTest, DuplicateEntity_NoActiveSceneReturnsNoActiveSceneError)
{
    WriteValidScene(m_ScenePath);
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    auto const source = manager.ActiveEntities().at(0);

    manager.UnloadScene(); // nothing active anymore, but source's handle is now stale too -- see below

    auto result = manager.DuplicateEntity(source);
    ASSERT_FALSE(result.IsOk());
    EXPECT_EQ(result.Code(), make_error_code(SceneError::NoActiveScene));
}

TEST_F(SceneManagerTest, DuplicateEntity_DeadEntityReturnsEntityIsNotAliveError)
{
    WriteValidScene(m_ScenePath);
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    auto const source = manager.ActiveEntities().at(0);
    ASSERT_TRUE(manager.GetRegistry().DestroyEntity(source).IsOk());

    auto result = manager.DuplicateEntity(source);
    ASSERT_FALSE(result.IsOk());
    EXPECT_EQ(result.Code(), make_error_code(EcsError::EntityIsNotAlive));
}

}

// ─── Hierarchy survives scene switching and saving ───────────────────────────

TEST_F(SceneManagerTest, SwapAwayAndBack_PreservesEntityHierarchy)
{
    WriteValidScene(m_ScenePath, 1.0f);
    auto const otherPath = m_Root / "other.toml";
    WriteValidScene(otherPath, 7.0f);

    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath).IsOk());
    BuildFamily(manager);

    ASSERT_TRUE(manager.LoadSceneFromFile(otherPath).IsOk());
    ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath).IsOk());

    ExpectFamilyIntact(manager);
}

TEST_F(SceneManagerTest, SwapAwayAndBackTwice_PreservesEntityHierarchy)
{
    WriteValidScene(m_ScenePath, 1.0f);
    auto const otherPath = m_Root / "other.toml";
    WriteValidScene(otherPath, 7.0f);

    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath).IsOk());
    BuildFamily(manager);

    for ( int round = 0; round < 2; ++round )
    {
        ASSERT_TRUE(manager.LoadSceneFromFile(otherPath).IsOk());
        ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath).IsOk());
    }

    ExpectFamilyIntact(manager);
}

TEST_F(SceneManagerTest, SaveScene_ThenLoad_PreservesEntityHierarchy)
{
    WriteValidScene(m_ScenePath, 1.0f);

    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath).IsOk());
    BuildFamily(manager);

    auto const savedPath = m_Root / "saved.toml";
    ASSERT_TRUE(manager.SaveScene(savedPath).IsOk());

    SceneManager reloaded{ m_Vfs };
    ASSERT_TRUE(reloaded.LoadSceneFromFile(savedPath).IsOk());
    ExpectFamilyIntact(reloaded);
}

TEST_F(SceneManagerTest, DuplicateEntity_DoesNotShareTheSourcesHierarchyLinks)
{
    WriteValidScene(m_ScenePath, 1.0f);

    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath).IsOk());
    BuildFamily(manager);

    auto const root = FindByMarker(manager, 1.0f);
    auto copy = manager.DuplicateEntity(root);
    ASSERT_TRUE(copy.IsOk());

    auto const& links = manager.GetRegistry().GetComponent<Hierarchy>(copy.Value()).Value().get();
    EXPECT_EQ(links.m_FirstChild, asge::ecs::Entity::Null());
    EXPECT_EQ(links.m_LastChild, asge::ecs::Entity::Null());
}

// ─── Entity id maps: SaveScene / LoadScene contexts, TakeRestoredEntities ───

TEST_F(SceneManagerTest, SaveScene_ContextMapsEachLiveEntityToItsIndexInTheFile)
{
    WriteValidScene(m_ScenePath);
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath).IsOk());
    BuildFamily(manager);

    SaveContext ctx;
    ASSERT_TRUE(manager.SaveScene(m_Root / "saved.toml", &ctx).IsOk());

    auto const active = manager.ActiveEntities();
    ASSERT_EQ(ctx.m_Ids.size(), active.size());
    for ( auto entity : active ) EXPECT_TRUE(ctx.m_Ids.contains(entity));

    // Loading that file again, each index leads back to an entity with the same marker.
    SceneManager reloaded{ m_Vfs };
    LoadContext loaded;
    ASSERT_TRUE(reloaded.LoadSceneFromFile(m_Root / "saved.toml", &loaded).IsOk());
    for ( auto entity : active )
    {
        auto const before = manager.GetRegistry().GetComponent<Velocity>(entity).Value().get().m_DX;
        auto const again = loaded.Resolve(static_cast<int>(ctx.m_Ids.at(entity)));
        ASSERT_NE(again, asge::ecs::Entity::Null());
        EXPECT_FLOAT_EQ(reloaded.GetRegistry().GetComponent<Velocity>(again).Value().get().m_DX, before);
    }
}

TEST_F(SceneManagerTest, LoadSceneFromFile_ContextIsFilledOnlyWhenTheFileWasActuallyRead)
{
    WriteValidScene(m_ScenePath);
    SceneManager manager{ m_Vfs };

    LoadContext first;
    ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath, &first).IsOk());
    EXPECT_EQ(first.m_Entities.size(), 1u);

    LoadContext again;
    ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath, &again).IsOk()); // already active
    EXPECT_TRUE(again.m_Entities.empty());
}

TEST_F(SceneManagerTest, TakeRestoredEntities_MapsEntitiesFromBeforeASuspendToTheirRestoredCopies)
{
    WriteValidScene(m_ScenePath, 5.0f);
    auto const otherPath = m_Root / "other.toml";
    WriteValidScene(otherPath, 1.0f);

    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath).IsOk());
    auto const before = manager.ActiveEntities().at(0);

    ASSERT_TRUE(manager.LoadSceneFromFile(otherPath).IsOk());
    EXPECT_TRUE(manager.TakeRestoredEntities().empty()); // a disk load restores nothing

    ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath).IsOk()); // restored from its snapshot
    auto const restored = manager.TakeRestoredEntities();

    ASSERT_TRUE(restored.contains(before));
    EXPECT_EQ(restored.at(before), manager.ActiveEntities().at(0));
    EXPECT_TRUE(manager.TakeRestoredEntities().empty()); // taking clears it
}

// ─── Additive scenes ────────────────────────────────────────────────────────

class AdditiveSceneTest : public SceneManagerTest
{
protected:
    std::filesystem::path m_HudPath;
    std::filesystem::path m_OtherPath;

    void SetUp() override
    {
        SceneManagerTest::SetUp();
        m_HudPath = m_Root / "hud.toml";
        m_OtherPath = m_Root / "other.toml";
        WriteValidScene(m_ScenePath, 1.0f);
        WriteValidScene(m_HudPath, 7.0f);
        WriteValidScene(m_OtherPath, 2.0f);
    }
};

TEST_F(AdditiveSceneTest, LoadSceneAdditive_KeepsPrimaryLiveAndScopesActiveEntitiesToIt)
{
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    ASSERT_TRUE(manager.LoadSceneAdditive("scenes/hud.toml").IsOk());

    EXPECT_EQ(manager.GetRegistry().AllEntities().size(), 2u);
    EXPECT_EQ(manager.ActiveEntities().size(), 1u);
    EXPECT_EQ(manager.EntitiesInScene("scenes/hud.toml").size(), 1u);
    EXPECT_EQ(manager.AdditiveScenes(), std::vector<asge::str::String>{ "scenes/hud.toml" });
}

TEST_F(AdditiveSceneTest, LoadScene_SwitchingPrimaryLeavesAdditiveLiveWithSameHandle)
{
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    ASSERT_TRUE(manager.LoadSceneAdditive("scenes/hud.toml").IsOk());
    auto const hud = manager.EntitiesInScene("scenes/hud.toml").at(0);

    ASSERT_TRUE(manager.LoadScene("scenes/other.toml").IsOk());

    EXPECT_EQ(manager.EntitiesInScene("scenes/hud.toml"), std::vector<asge::ecs::Entity>{ hud });
    EXPECT_EQ(manager.CachedSceneCount(), 1u); // scene.toml only
    EXPECT_EQ(manager.GetRegistry().AllEntities().size(), 2u);
}

TEST_F(AdditiveSceneTest, UnloadAdditiveScene_DestroysOnlyThatScene_AndUnloadSceneLeavesAdditiveAlone)
{
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    ASSERT_TRUE(manager.LoadSceneAdditive("scenes/hud.toml").IsOk());

    manager.UnloadScene();
    EXPECT_EQ(manager.GetRegistry().AllEntities().size(), 1u);

    manager.UnloadAdditiveScene("scenes/hud.toml");
    EXPECT_TRUE(manager.GetRegistry().AllEntities().empty());
    EXPECT_TRUE(manager.AdditiveScenes().empty());
}

TEST_F(AdditiveSceneTest, SaveScene_WritesOnlyThePrimaryScene)
{
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    ASSERT_TRUE(manager.LoadSceneAdditive("scenes/hud.toml").IsOk());

    auto const out = m_Root / "saved.toml";
    ASSERT_TRUE(manager.SaveScene(out).IsOk());

    asge::ecs::Registry loaded;
    SceneSerializer serializer{ m_Vfs };
    ASSERT_TRUE(serializer.LoadFromFile(loaded, out).IsOk());
    EXPECT_EQ(loaded.AllEntities().size(), 1u);
}

TEST_F(AdditiveSceneTest, LoadSceneAdditive_OfPrimaryOrAlreadyAdditiveIsANoOp)
{
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());

    EXPECT_TRUE(manager.LoadSceneAdditive("scenes/scene.toml").IsOk());
    EXPECT_TRUE(manager.AdditiveScenes().empty());

    ASSERT_TRUE(manager.LoadSceneAdditive("scenes/hud.toml").IsOk());
    EXPECT_TRUE(manager.LoadSceneAdditive("scenes/hud.toml").IsOk());
    EXPECT_EQ(manager.AdditiveScenes().size(), 1u);
    EXPECT_EQ(manager.GetRegistry().AllEntities().size(), 2u);
}

TEST_F(AdditiveSceneTest, LoadScene_OfAnAdditiveSceneFailsWithSceneLoadedAdditively)
{
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    ASSERT_TRUE(manager.LoadSceneAdditive("scenes/hud.toml").IsOk());

    auto result = manager.LoadScene("scenes/hud.toml");
    ASSERT_FALSE(result.IsOk());
    EXPECT_EQ(result.Code(), make_error_code(SceneError::SceneLoadedAdditively));
    EXPECT_EQ(*manager.CurrentScenePath(), "scenes/scene.toml");
}

TEST_F(AdditiveSceneTest, LoadSceneAdditive_FailedLoadDisturbsNothing)
{
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    ASSERT_TRUE(manager.LoadSceneAdditive("scenes/hud.toml").IsOk());

    EXPECT_FALSE(manager.LoadSceneAdditive("scenes/missing.toml").IsOk());

    EXPECT_EQ(manager.GetRegistry().AllEntities().size(), 2u);
    EXPECT_EQ(manager.AdditiveScenes().size(), 1u);
}

TEST_F(AdditiveSceneTest, LoadSceneAdditive_RestoresASnapshottedSceneWithItsLiveState)
{
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    manager.GetRegistry().GetComponent<Velocity>(manager.ActiveEntities().at(0)).Value().get().m_DX = 99.0f;
    ASSERT_TRUE(manager.LoadScene("scenes/other.toml").IsOk()); // suspends scene.toml

    ASSERT_TRUE(manager.LoadSceneAdditive("scenes/scene.toml").IsOk());

    auto const entities = manager.EntitiesInScene("scenes/scene.toml");
    ASSERT_EQ(entities.size(), 1u);
    EXPECT_FLOAT_EQ(manager.GetRegistry().GetComponent<Velocity>(entities[0]).Value().get().m_DX, 99.0f);
    EXPECT_EQ(manager.CachedSceneCount(), 0u);
}

TEST_F(AdditiveSceneTest, ApplyPendingTransition_AppliesPrimaryAndQueuedAdditiveRequestsInOneFrame)
{
    SceneManager manager{ m_Vfs };
    manager.RequestLoad("scenes/scene.toml");
    manager.RequestLoadAdditive("scenes/hud.toml");
    manager.RequestLoadAdditive("scenes/other.toml");
    manager.RequestUnloadAdditive("scenes/other.toml");
    EXPECT_TRUE(manager.HasPendingTransition());

    ASSERT_TRUE(manager.ApplyPendingTransition().IsOk());

    EXPECT_FALSE(manager.HasPendingTransition());
    EXPECT_EQ(*manager.CurrentScenePath(), "scenes/scene.toml");
    EXPECT_EQ(manager.AdditiveScenes(), std::vector<asge::str::String>{ "scenes/hud.toml" });
    EXPECT_EQ(manager.GetRegistry().AllEntities().size(), 2u);
}

TEST_F(AdditiveSceneTest, LoadSceneAdditiveFromFile_TagsWithThePathString_AndUnloadsByIt)
{
    SceneManager manager{ m_Vfs };
    ASSERT_TRUE(manager.LoadSceneFromFile(m_ScenePath).IsOk());
    ASSERT_TRUE(manager.LoadSceneAdditiveFromFile(m_HudPath).IsOk());

    EXPECT_EQ(manager.AdditiveScenes(), std::vector<asge::str::String>{ m_HudPath.string() });
    EXPECT_EQ(manager.EntitiesInScene(m_HudPath.string()).size(), 1u);

    manager.UnloadAdditiveScene(m_HudPath.string());
    EXPECT_EQ(manager.GetRegistry().AllEntities().size(), 1u);
}

// ─── Instantiate ────────────────────────────────────────────────────────────

TEST_F(SceneManagerTest, Instantiate_SpawnsPrefabTaggedIntoActiveSceneAndNoActiveSceneErrors)
{
    WriteValidScene(m_ScenePath);
    auto const prefabPath = m_Root / "prefab.toml";
    {
        asge::ecs::Registry seed;
        auto root = seed.CreateEntity();
        ASSERT_TRUE(root.IsOk());
        ASSERT_TRUE(seed.AddComponent( root.Value(), Velocity{ 7.0f, 0.0f } ).IsOk());
        ASSERT_TRUE(SceneSerializer{ m_Vfs }.SavePrefab( seed, root.Value(), prefabPath ).IsOk());
    }
    auto prefab = asge::game::asset::ScenePrefab::Load( prefabPath );
    ASSERT_TRUE(prefab.IsOk());

    SceneManager manager{ m_Vfs };
    EXPECT_EQ(manager.Instantiate( prefab.Value() ).Code(), make_error_code(SceneError::NoActiveScene));

    ASSERT_TRUE(manager.LoadScene("scenes/scene.toml").IsOk());
    auto spawned = manager.Instantiate( prefab.Value() );
    ASSERT_TRUE(spawned.IsOk());

    EXPECT_EQ(manager.ActiveEntities().size(), 2u);
    EXPECT_FLOAT_EQ(
        manager.GetRegistry().GetComponent<Velocity>(spawned.Value()).Value().get().m_DX, 7.0f);
}
