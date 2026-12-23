#include <ASGE/Video/VideoSystem.hpp>
#include <ASGE/Core/Logger/Logger.hpp>
#include <ASGE/Core/Time/Time.hpp>
#include <ASGE/Core/Filesystem/VirtualFileSystem.hpp>
#include <ASGE/Core/Filesystem/FileIO.hpp>
#include <ASGE/Core/Media/Image.hpp>
#include <ASGE/Game/Assets/AssetManager.hpp>
#include <ASGE/Game/Scene/SceneManager.hpp>
#include <ASGE/Game/Systems/AnimatorSystem.hpp>
#include <ASGE/Game/Systems/RenderSystem.hpp>
#include <ASGE/Game/Systems/TransformPropagationSystem.hpp>
#include <ASGE/Game/Systems/UISystem.hpp>
#include "Cpp/BuildOutput.hpp"
#include "Panels/AnimClipSetPanel.hpp"
#include "Panels/AnimPreview.hpp"
#include "Designers/AnimGraph/AnimGraphPanel.hpp"
#include "Designers/Quest/QuestEditorPanel.hpp"
#include "Panels/BuildOutputPanel.hpp"
#include "Cpp/CppBuild.hpp"
#include "Cpp/CppProject.hpp"
#include "Cpp/Toolchain.hpp"
#include "App/EditorPrefs.hpp"
#include <ASGE/Game/Components/Transform.hpp>
#include <ASGE/Game/Components/Name.hpp>
#include <ASGE/Game/Components/Path.hpp>
#include <ASGE/Game/Components/PathFollow.hpp>
#include <ASGE/Game/Components/Collider.hpp>
#include <ASGE/Game/Components/Hierarchy.hpp>
#include <ASGE/Game/Scene/SerializableComponents.hpp>
#include <ASGE/Game/Scene/SceneId.hpp>
#include <ASGE/Game/Resources/ScreenSpaceCamera.hpp>
#include <ASGE/Game/UI.hpp>
#include <ASGE/Audio/AudioDevice.hpp>

#include <imgui.h>
#include <backends/imgui_impl_sdl3.h>
#include <backends/imgui_impl_sdlrenderer3.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_dialog.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <future>
#include <mutex>
#include <utility>
#include <optional>
#include <string>

#include "Panels/Inspector.hpp"
#include "Project/PrefabEditor.hpp"
#include "Project/EntityGroups.hpp"
#include "Viewport/ViewportOverlay.hpp"
#include "Panels/ConsolePanel.hpp"
#include "Platform/FileDialog.hpp"
#include "Panels/AssetBrowser.hpp"
#include "Panels/AssetInspector.hpp"
#include "Panels/VfsPanel.hpp"
#include "Panels/BottomPanel.hpp"
#include "Project/ProjectManager.hpp"

namespace
{
using asge::game::components::Transform;
using asge::game::components::Path;
using asge::game::components::PathFollow;
using asge::game::components::Collider;
using asge::game::components::Sprite;
using asge::game::components::AudioSource;
using asge::game::components::RenderInfo;
using asge::game::components::AttachChild;
using asge::game::components::DetachChild;
using asge::ecs::components::DestroyEntityGraph;

constexpr SDL_DialogFileFilter kProjectFileFilters[]{ { "Project (*.asgeproject)", "asgeproject" } };
constexpr SDL_DialogFileFilter kSceneFileFilters[]{ { "Scene (*.asgescene)", "asgescene" } };
constexpr SDL_DialogFileFilter kPrefabFileFilters[]{ { "Prefab (*.asgeprefab)", "asgeprefab" } };

/** @brief Phase 16: which UI widget "Create UI Element"'s Type Selection modal picked. */
enum class UIElementType { Button, Label, Checkbox, Slider, Panel, ProgressBar };

/** @brief Phase 17: default footprint for each UI widget type, seeding the Creation modal's Size field. */
asge::math::Float2 DefaultUISize( UIElementType inType ) noexcept
{
    switch ( inType )
    {
    case UIElementType::Checkbox: return asge::game::ui::consts::kCheckboxSize;
    case UIElementType::Slider:   return asge::game::ui::consts::kSliderSize;
    case UIElementType::Panel:    return asge::game::ui::consts::kPanelSize;
    case UIElementType::ProgressBar: return asge::game::ui::consts::kProgressBarSize;
    case UIElementType::Button:
    case UIElementType::Label:    break;
    }
    return asge::game::ui::consts::kButtonSize;
}

/** @brief float[4] (0..1, ImGui::ColorEdit4's own range) -> RGBA_Color (0..255). */
asge::graphics::RGBA_Color ColorFromFloat4( float const inRGBA[4] ) noexcept
{
    auto const toU8 = []( float inV ) noexcept
    { return static_cast<std::uint8_t>( std::clamp( inV, 0.0f, 1.0f ) * 255.0f + 0.5f ); };
    return { toU8( inRGBA[0] ), toU8( inRGBA[1] ), toU8( inRGBA[2] ), toU8( inRGBA[3] ) };
}

/** @brief The read-side counterpart to ColorFromFloat4. */
void FloatFromColor( asge::graphics::RGBA_Color inColor, float outRGBA[4] ) noexcept
{
    outRGBA[0] = inColor.r / 255.0f;
    outRGBA[1] = inColor.g / 255.0f;
    outRGBA[2] = inColor.b / 255.0f;
    outRGBA[3] = inColor.a / 255.0f;
}

/**
 * @brief Finds the topmost entity (by RenderSystem's own resolved draw
 *        order -- see IsDrawnAbove) whose GetEntityWorldBounds contains
 *        inWorldPos, or Entity::Null() if none match.
 *
 * No multi-select yet. Ties in draw order (e.g. neither has a Transform+
 * Sprite/UIRect RenderSystem would ever actually draw) fall back to
 * IsDrawnAbove's own entity-index tiebreak, same as RenderSystem's sort.
 */
asge::ecs::Entity PickEntityAt(
    asge::ecs::Registry& inRegistry, asge::math::Float2 inWorldPos,
    std::vector<AdditiveSceneEntities> const& inAdditive ) noexcept
{
    auto picked = asge::ecs::Entity::Null();
    for ( auto entity : inRegistry.AllEntities() )
    {
        // Additive scenes are read-only context -- never pickable.
        if ( std::ranges::any_of( inAdditive, [&]( AdditiveSceneEntities const& inScene )
             { return std::ranges::find( inScene.m_Entities, entity ) != inScene.m_Entities.end(); } ) ) continue;
        auto transformResult = inRegistry.GetComponent<Transform>( entity );
        if ( !transformResult ) continue;

        auto const hitRect = GetEntityWorldBounds( inRegistry, entity, transformResult.Value().get() );
        bool const hit = inWorldPos.x() >= hitRect.m_X && inWorldPos.x() <= hitRect.m_X + hitRect.m_Width
                       && inWorldPos.y() >= hitRect.m_Y && inWorldPos.y() <= hitRect.m_Y + hitRect.m_Height;
        if ( !hit ) continue;

        if ( picked == asge::ecs::Entity::Null() || asge::game::systems::IsDrawnAbove( inRegistry, entity, picked ) )
        {
            picked = entity;
        }
    }
    return picked;
}

/**
 * @brief Index of inWaypoints' (local to inRoute's Transform) closest point
 *        within a fixed screen-space pick radius of inScreenPos, or -1 if
 *        none are close enough.
 *
 * Fixed-pixel radius (not a world-space one) so a waypoint stays equally
 * grabbable at any zoom level, same idea as the translate gizmo's own arm
 * hit-testing (ViewportOverlay.cpp's OnArm).
 */
int PickWaypointAt(
    asge::video::IRenderer const& inRenderer, Transform const& inRoute,
    std::vector<asge::math::Float2> const& inWaypoints, asge::math::Float2 inScreenPos ) noexcept
{
    constexpr float kPickRadius = 10.0f;
    auto const& camera = inRenderer.GetCamera();
    auto const& viewport = inRenderer.GetViewport();

    int closest = -1;
    float closestDistSq = kPickRadius * kPickRadius;
    for ( std::size_t i = 0; i < inWaypoints.size(); ++i )
    {
        auto const screen = asge::video::WorldToScreen( camera, viewport, PathLocalToWorld( inRoute, inWaypoints[i] ) );
        float const dx = screen.x() - inScreenPos.x();
        float const dy = screen.y() - inScreenPos.y();
        float const distSq = dx * dx + dy * dy;
        if ( distSq <= closestDistSq )
        {
            closest = static_cast<int>( i );
            closestDistSq = distSq;
        }
    }
    return closest;
}

/**
 * @brief Applies the waypoint-authoring snaps to a cursor position in world
 *        space: grid snap first (if inSnapToGrid), then, when inShift is
 *        held and inPreviousWorld is given, the axis closest to the cursor
 *        is locked to inPreviousWorld's X or Y so the segment stays
 *        horizontal or vertical.
 */
asge::math::Float2 SnapWaypointWorld(
    asge::math::Float2 inWorld, std::optional<asge::math::Float2> inPreviousWorld,
    bool inShift, bool inSnapToGrid, float inGridSpacing ) noexcept
{
    if ( inSnapToGrid && inGridSpacing > 0.0f )
    {
        inWorld = { std::round( inWorld.x() / inGridSpacing ) * inGridSpacing,
                    std::round( inWorld.y() / inGridSpacing ) * inGridSpacing };
    }
    if ( inShift && inPreviousWorld )
    {
        float const dx = std::abs( inWorld.x() - inPreviousWorld->x() );
        float const dy = std::abs( inWorld.y() - inPreviousWorld->y() );
        if ( dx <= dy ) inWorld.x() = inPreviousWorld->x(); // closer to the previous X: keep that X
        else            inWorld.y() = inPreviousWorld->y();
    }
    return inWorld;
}

/**
 * @brief If inFollower has a PathFollow and its parent a Path, moves the
 *        follower's local Transform onto the Path's start (plus the
 *        follower's offsets, rotated to the tangent when aligned) and resets
 *        its progress -- the same pose PathFollowingSystem would write on
 *        its first tick, so a freshly reparented follower shows on the route.
 */
void SnapFollowerToPathStart( asge::ecs::Registry& inRegistry, asge::ecs::Entity inFollower ) noexcept
{
    auto follow = inRegistry.GetComponent<PathFollow>( inFollower );
    auto transform = inRegistry.GetComponent<Transform>( inFollower );
    auto hierarchy = inRegistry.GetComponent<asge::ecs::components::Hierarchy>( inFollower );
    if ( !follow || !transform || !hierarchy ) return;

    auto path = inRegistry.GetComponent<Path>( hierarchy.Value().get().m_Parent );
    if ( !path ) return;

    auto const pose = SamplePathPose( path.Value().get(), follow.Value().get(), 0.0f );
    if ( !pose ) return;

    transform.Value().get().m_LocalCoordinates = pose->m_Position;
    if ( pose->m_Rotation ) transform.Value().get().m_LocalRotation = *pose->m_Rotation;
    transform.Value().get().m_Dirty = true;
    follow.Value().get().m_Traveled = 0.0f;
    follow.Value().get().m_Finished = false;
}

/**
 * @brief Copies every serializable component inSource has onto a freshly
 *        created entity, tagged with inScenePath's SceneId so it's included
 *        in ActiveEntities()/SaveScene() alongside everything else -- the
 *        same fold-over-SerializableComponents pattern SceneManager itself
 *        already uses for its own save-snapshot and cross-scene copies
 *        (SceneId isn't serializable data, so that generic copy can't
 *        carry it; this tags it separately as the one extra step needed).
 *
 * Hierarchy is the one component NOT copied: its links are structure, not
 * data, so a verbatim copy would claim the source's parent, siblings and
 * children without being in any of their lists. Instead each child of
 * inSource is duplicated (recursively) and attached under the new entity,
 * and the copy is left a root -- DuplicateEntity attaches it to a parent.
 */
asge::ecs::Entity DuplicateSubtree(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity inSource, asge::str::String const& inScenePath ) noexcept
{
    auto created = inRegistry.CreateEntity();
    if ( !created ) return asge::ecs::Entity::Null();
    auto const copy = created.Value();

    std::apply( [&]( auto ... component )
    {
        ( [&]
        {
            using T = decltype(component);
            if constexpr ( !std::is_same_v<T, asge::ecs::components::Hierarchy> )
            {
                if ( inRegistry.HasComponent<T>( inSource ) )
                {
                    inRegistry.AddComponent<T>( copy, inRegistry.GetComponent<T>( inSource ).Value().get() );
                }
            }
        }(), ... );
    }, asge::game::components::SerializableComponents{} );

    inRegistry.AddComponent<asge::game::scene::SceneId>( copy, asge::game::scene::SceneId{ inScenePath } );

    std::vector<asge::ecs::Entity> children;
    asge::ecs::components::ForEachChild( inRegistry, inSource, [&]( asge::ecs::Entity inChild )
    { children.push_back( inChild ); } );
    for ( auto child : children )
    {
        auto const childCopy = DuplicateSubtree( inRegistry, child, inScenePath );
        if ( childCopy != asge::ecs::Entity::Null() ) AttachChild( inRegistry, copy, childCopy );
    }

    return copy;
}

/**
 * @brief Duplicates inSource and everything under it (see DuplicateSubtree),
 *        and puts the copy in the same parent as inSource, after its existing
 *        children -- so a duplicate inside a UIPanel joins that panel's
 *        layout as its next slot instead of floating outside it.
 */
asge::ecs::Entity DuplicateEntity(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity inSource, asge::str::String const& inScenePath ) noexcept
{
    auto const copy = DuplicateSubtree( inRegistry, inSource, inScenePath );
    if ( copy == asge::ecs::Entity::Null() ) return copy;

    if ( auto hierarchy = inRegistry.GetComponent<asge::ecs::components::Hierarchy>( inSource );
         hierarchy && hierarchy.Value().get().m_Parent != asge::ecs::Entity::Null() )
    {
        AttachChild( inRegistry, hierarchy.Value().get().m_Parent, copy );
    }

    return copy;
}

/** @brief Tags inRoot and every entity under it with inScenePath's SceneId, as the scene loader does for a loaded scene. */
void TagSceneSubtree(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity inRoot, asge::str::String const& inScenePath ) noexcept
{
    inRegistry.AddComponent<asge::game::scene::SceneId>( inRoot, asge::game::scene::SceneId{ inScenePath } );
    std::vector<asge::ecs::Entity> children;
    asge::ecs::components::ForEachChild( inRegistry, inRoot, [&]( asge::ecs::Entity inChild )
    { children.push_back( inChild ); } );
    for ( auto child : children ) TagSceneSubtree( inRegistry, child, inScenePath );
}

/**
 * @brief Phase 14: attaches inEntity the component "corresponding" to an
 *        asset of inKind, pointed at inPath -- Sprite::m_VirtualPath for a
 *        Texture, AudioSource::m_VirtualClipPath for Audio. A frame table
 *        (Animation clip) has no component of its own and is only logged. Backs both the Assets
 *        panel's "Create Entity" and "Attach To" context-menu actions, which
 *        differ only in whether inEntity is freshly created.
 *
 * A Sprite also gets a RenderInfo if it doesn't already have one (same
 * auto-attach Inspector.cpp's own Sprite Add-Component does) -- every Sprite
 * is meant to have one, not just ones added through the Inspector.
 */
void AttachAssetComponent(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity inEntity, AssetPickKind inKind, std::string const& inPath ) noexcept
{
    switch ( inKind )
    {
    case AssetPickKind::Texture:
    {
        Sprite sprite{};
        sprite.m_VirtualPath = inPath;
        inRegistry.AddComponent<Sprite>( inEntity, sprite );
        (void)inRegistry.GetOrAddComponent<RenderInfo>( inEntity );
        break;
    }
    case AssetPickKind::Animation:
        LOG_WARNING( "\"", inPath, "\" is a frame table: add an Animator and point it at a clip set that uses it" );
        break;
    case AssetPickKind::Audio:
    {
        AudioSource audioSource{};
        audioSource.m_VirtualClipPath = inPath;
        inRegistry.AddComponent<AudioSource>( inEntity, audioSource );
        break;
    }
    case AssetPickKind::Font:
        // A font path alone isn't a component to attach -- see AssetBrowser.hpp's
        // own doc comment for why the Fonts section offers no such menu item.
        break;
    case AssetPickKind::StateMachine:
    case AssetPickKind::ClipSet:
    case AssetPickKind::Prefab:
    case AssetPickKind::None:
        break;
    }
}

/**
 * @brief Sets inWindow's title-bar/taskbar icon from ASGE_EDITOR_ICON_PATH
 *        (assets/icon.png, rasterized from docsite/site/assets/img/logo.svg).
 *        SDL copies the pixel data on SDL_SetWindowIcon, so the source Image
 *        need not outlive the call.
 */
void SetWindowIcon( SDL_Window* inWindow ) noexcept
{
    auto imageResult = asge::media::Image::Load( ASGE_EDITOR_ICON_PATH );
    if ( !imageResult )
    {
        imageResult.LogError();
        return;
    }

    auto const& image = imageResult.Value();
    auto const dims = image.Dimensions();
    auto* surface = SDL_CreateSurfaceFrom(
        dims.x(), dims.y(), SDL_PIXELFORMAT_RGBA32,
        const_cast<std::uint8_t*>( image.Data() ), static_cast<int>( image.Stride() ) );
    if ( surface == nullptr )
    {
        LOG_ERROR( "Failed to build window icon surface: ", SDL_GetError() );
        return;
    }

    SDL_SetWindowIcon( inWindow, surface );
    SDL_DestroySurface( surface );
}

/** @brief "ASGE Editor - <project name>" when a project is active, else the plain default title. */
void UpdateWindowTitle( SDL_Window* inWindow, Project const* inProject ) noexcept
{
    std::string const title = inProject
        ? "ASGE Editor - " + inProject->m_FilePath.stem().string()
        : "ASGE Editor";
    SDL_SetWindowTitle( inWindow, title.c_str() );
}

/** @brief Marks inProject's currently active scene (if any) unsaved -- a no-op with no project or no active scene. */
void MarkActiveSceneDirty( std::optional<Project>& inProject ) noexcept
{
    if ( !inProject ) return;
    if ( inProject->m_ActiveSceneIndex < 0
      || inProject->m_ActiveSceneIndex >= static_cast<int>( inProject->m_Scenes.size() ) ) return;
    inProject->m_Scenes[inProject->m_ActiveSceneIndex].m_Dirty = true;
}

/**
 * @brief SceneManager::SaveScene plus the scene's entity groups, stored beside the scene
 *        file (see EntityGroups.hpp) -- every scene save goes through here so the two stay in step.
 */
asge::BoolResult SaveSceneWithGroups(
    asge::game::scene::SceneManager& inSceneManager, std::filesystem::path const& inPath ) noexcept
{
    asge::game::scene::SaveContext ctx;
    asge::game::systems::ClearUIStatePreviews( inSceneManager.GetRegistry() ); // a previewed look must not be saved as the widget's own
    auto result = inSceneManager.SaveScene( inPath, &ctx );
    if ( !result ) return result;

    auto const key = inSceneManager.CurrentScenePath().value_or( inPath.string() );
    if ( auto groups = SaveGroupsFile( inPath, GroupsFor( key ), ctx ); !groups ) groups.LogError();
    return result;
}

/** @brief SceneManager::RenameActiveScene, carrying the scene's groups over to its new identity. */
void RenameActiveSceneWithGroups(
    asge::game::scene::SceneManager& inSceneManager, std::string const& inNewPath ) noexcept
{
    if ( auto const& current = inSceneManager.CurrentScenePath() ) RenameGroupScene( *current, inNewPath );
    inSceneManager.RenameActiveScene( inNewPath );
}

/**
 * @brief Loads inScene live next to the active scene and resolves its assets.
 *
 * Additive scenes are display-only here: SaveScene and the entity tools only ever touch the
 * active scene, so nothing in one is ever written back.
 */
bool LoadAdditiveScene(
    ProjectScene const& inScene, asge::game::scene::SceneManager& inSceneManager,
    asge::game::asset::AssetManager& inAssets, asge::video::IRenderer& inRenderer ) noexcept
{
    auto const result = inSceneManager.LoadSceneAdditiveFromFile( inScene.m_Path );
    if ( !result ) { result.LogError(); return false; }
    inAssets.ResolveAssets( inSceneManager.GetRegistry(), inRenderer );
    RegisterSceneAssets( inSceneManager.GetRegistry() );
    return true;
}

/**
 * @brief Previews the layers the active screen shows; one that fails to load is skipped.
 *
 * Does nothing when the active scene is not a screen.
 */
void LoadActiveScreenLayers(
    Project& ioProject, asge::game::scene::SceneManager& inSceneManager,
    asge::game::asset::AssetManager& inAssets, asge::video::IRenderer& inRenderer ) noexcept
{
    if ( ioProject.m_ActiveSceneIndex < 0 || ioProject.m_ActiveSceneIndex >= static_cast<int>( ioProject.m_Scenes.size() ) ) return;

    auto const& active = ioProject.m_Scenes[ioProject.m_ActiveSceneIndex];
    if ( active.m_Kind != SceneKind::Screen ) return;

    for ( auto& scene : ioProject.m_Scenes )
    {
        bool const attached = std::find( active.m_Layers.begin(), active.m_Layers.end(), scene.m_Name ) != active.m_Layers.end();
        if ( scene.m_Kind == SceneKind::Layer && attached ) scene.m_Additive = LoadAdditiveScene( scene, inSceneManager, inAssets, inRenderer );
    }
}

/**
 * @brief Destroys every live layer preview and drops its in-memory groups; each screen's attached layers are untouched.
 */
void UnloadAdditiveScenes( Project& ioProject, asge::game::scene::SceneManager& inSceneManager ) noexcept
{
    auto const live = inSceneManager.AdditiveScenes(); // a copy, since each unload edits the original
    for ( auto const& path : live )
    {
        inSceneManager.UnloadAdditiveScene( path );
        GroupsFor( path ).clear(); // their handles may predate a snapshot restore; activating the scene re-reads the groups file
    }
    for ( auto& scene : ioProject.m_Scenes ) scene.m_Additive = false;
}

/**
 * @brief Index of the first scene a project can start on (the first screen, else the first scene); -1 if none.
 */
int FirstPrimaryScene( Project const& inProject ) noexcept
{
    for ( std::size_t i = 0; i < inProject.m_Scenes.size(); ++i )
    {
        if ( inProject.m_Scenes[i].m_Kind == SceneKind::Screen ) return static_cast<int>( i );
    }
    return inProject.m_Scenes.empty() ? -1 : 0;
}

/**
 * @brief Each live additive scene's entities with its display name, for the read-only list and picking.
 */
std::vector<AdditiveSceneEntities> CollectAdditiveEntities(
    asge::game::scene::SceneManager const& inSceneManager, Project const* inProject ) noexcept
{
    std::vector<AdditiveSceneEntities> result;
    for ( auto const& path : inSceneManager.AdditiveScenes() )
    {
        std::string name = std::filesystem::path( path ).stem().string();
        if ( inProject )
        {
            for ( auto const& scene : inProject->m_Scenes )
            {
                if ( scene.m_Path.string() == path ) name = scene.m_Name;
            }
        }
        result.push_back( { std::move( name ), inSceneManager.EntitiesInScene( path ) } );
    }
    return result;
}

/**
 * @brief Makes inProject.m_Scenes[inNewIndex] the active scene: saves the
 *        currently active one first if it's dirty (so switching, or
 *        creating a new scene, never silently loses edits), then
 *        SceneManager::LoadSceneFromFile makes the new one active.
 *
 * SceneManager itself now suspends the outgoing scene into an in-memory
 * snapshot and restores the incoming one (from a snapshot if it has one,
 * disk otherwise) as part of that call (see issue #109) -- exactly one
 * scene's entities are ever live in its Registry at a time, so
 * RenderSystem/DrawEntityListPanel/viewport picking/etc. (which all just
 * enumerate that whole Registry, with no scoping of their own) never see a
 * second, stale scene bleed in. This editor code used to force that same
 * single-residency invariant itself via an explicit EvictCachedScene() on
 * every switch -- destroying the outgoing scene's entities outright and
 * forcing a full disk re-read next time, throwing away SceneManager's own
 * residency cache entirely. Not needed anymore: switching back to an
 * already-visited scene is a fast in-memory restore again, not a disk read.
 */
void SwitchToScene(
    Project& inOutProject, int inNewIndex,
    asge::game::scene::SceneManager& inSceneManager, asge::game::asset::AssetManager& inAssets,
    asge::video::IRenderer& inRenderer, asge::ecs::Entity& ioSelected ) noexcept
{
    if ( inOutProject.m_ActiveSceneIndex >= 0
      && inOutProject.m_ActiveSceneIndex < static_cast<int>( inOutProject.m_Scenes.size() ) )
    {
        auto& current = inOutProject.m_Scenes[inOutProject.m_ActiveSceneIndex];
        if ( current.m_Dirty )
        {
            auto const saveResult = SaveSceneWithGroups( inSceneManager, current.m_Path );
            if ( saveResult ) current.m_Dirty = false; else saveResult.LogError();
        }
    }

    UnloadAdditiveScenes( inOutProject, inSceneManager ); // the new scene may itself be a layer shown here

    auto const& target = inOutProject.m_Scenes[inNewIndex];
    asge::game::scene::LoadContext loadCtx;
    auto const loadResult = inSceneManager.LoadSceneFromFile( target.m_Path, &loadCtx );
    if ( !loadResult )
    {
        loadResult.LogError();
        return;
    }

    inOutProject.m_ActiveSceneIndex = inNewIndex;
    ioSelected = asge::ecs::Entity::Null();
    ResetEntityDisplayIds();

    // Restored from an in-memory snapshot: its entities got new handles, so the
    // groups follow them. Read from disk for the first time: the groups come from
    // the file stored beside it. (Anything else -- already active -- keeps its groups.)
    auto& sceneGroups = GroupsFor( target.m_Path.string() );
    if ( auto const restored = inSceneManager.TakeRestoredEntities(); !restored.empty() )
        RemapGroupMembers( sceneGroups, restored );
    else if ( sceneGroups.empty() )
        sceneGroups = LoadGroupsFile( target.m_Path, loadCtx );

    inAssets.ResolveAssets( inSceneManager.GetRegistry(), inRenderer );
    RegisterSceneAssets( inSceneManager.GetRegistry() );

    // Phase 14: a scene saved before RenderInfo existed (or a Sprite that
    // otherwise ended up on an entity without going through this editor's
    // own Add Component/Create Entity/Attach To, which already attach one --
    // see AttachAssetComponent) can have a Sprite with no RenderInfo. Give
    // it the same default those paths do, and persist it back to this
    // scene's own file immediately -- a one-time fixup per file, not
    // something that should need a second silent "it's dirty now" save
    // later to actually land on disk.
    bool migratedRenderInfo = false;
    for ( auto [entity, sprite] : inSceneManager.GetRegistry().View<Sprite>() )
    {
        (void)sprite;
        if ( inSceneManager.GetRegistry().HasComponent<RenderInfo>( entity ) ) continue;
        (void)inSceneManager.GetRegistry().GetOrAddComponent<RenderInfo>( entity );
        migratedRenderInfo = true;
    }
    if ( migratedRenderInfo )
    {
        auto const saveResult = SaveSceneWithGroups( inSceneManager, target.m_Path );
        if ( !saveResult ) saveResult.LogError();
    }

    LoadActiveScreenLayers( inOutProject, inSceneManager, inAssets, inRenderer );
}

/**
 * @brief Adds a brand-new, empty scene named inName to inOutProject at
 *        <inOutProject.m_FilePath's own folder>/<inName>.asgescene, saves
 *        the currently active scene first if it's dirty (this is itself a
 *        scene switch), and makes the new one active.
 *
 * UnloadScene -> RenameActiveScene -> SaveScene is SceneManager's own
 * documented pattern for giving a brand-new, never-saved scene an identity
 * and an empty file on disk in one step, no new engine code needed. Shared
 * by the Create a Scene modal and Create a Project's own auto-created
 * "Empty Scene" -- every fresh project starts with one scene, not none.
 * @return False (logged) if the save failed; inOutProject is still updated
 *         either way, since the scene is real either way.
 */
CppProjectInput CppInputFor( Project const& inProject, asge::filesystem::VirtualFileSystem const& inVfs )
{
    CppProjectInput input;
    input.m_ProjectFile = inProject.m_FilePath;
    for ( auto const& scene : inProject.m_Scenes ) input.m_Scenes.push_back( { scene.m_Name, scene.m_Path, scene.m_Kind, scene.m_Layers } );
    for ( auto const& mount : inVfs.ListMounts() ) input.m_MountDirs.push_back( mount.m_RealDirectory );
    input.m_QuestSet = inProject.m_QuestSet;
    return input;
}

/** @brief Runs UpdateCppProject for inProject if it has a C++ project linked, and logs the outcome. */
void SyncCppProject( Project const& inProject, asge::filesystem::VirtualFileSystem const& inVfs ) noexcept
{
    if ( !IsCppProjectLinked( inProject.m_FilePath ) ) return;
    if ( auto result = UpdateCppProject( CppInputFor( inProject, inVfs ) ); !result ) result.LogError();
    else LOG_INFO( "C++ project updated: ", CppProjectDir( inProject.m_FilePath ).string() );
}

bool CreateSceneInProject(
    Project& inOutProject, std::string const& inName,
    asge::game::scene::SceneManager& inSceneManager, SceneKind inKind = SceneKind::Screen ) noexcept
{
    if ( inOutProject.m_ActiveSceneIndex >= 0
      && inOutProject.m_ActiveSceneIndex < static_cast<int>( inOutProject.m_Scenes.size() ) )
    {
        auto& active = inOutProject.m_Scenes[inOutProject.m_ActiveSceneIndex];
        if ( active.m_Dirty )
        {
            auto const saveResult = SaveSceneWithGroups( inSceneManager, active.m_Path );
            if ( saveResult ) active.m_Dirty = false; else saveResult.LogError();
        }
    }

    auto const newPath = inOutProject.m_FilePath.parent_path() / ( inName + ".asgescene" );
    inOutProject.m_Scenes.push_back( ProjectScene{ inName, newPath, false, false, false, inKind } );
    inOutProject.m_ActiveSceneIndex = static_cast<int>( inOutProject.m_Scenes.size() ) - 1;

    // UnloadScene destroys the old scene's entities, so its groups would keep dead handles; drop
    // them, and switching back reads the groups stored beside the scene file.
    if ( auto const previous = inSceneManager.CurrentScenePath() ) GroupsFor( *previous ).clear();
    UnloadAdditiveScenes( inOutProject, inSceneManager );
    inSceneManager.UnloadScene();
    inSceneManager.RenameActiveScene( newPath.string() );
    GroupsFor( newPath.string() ).clear();
    auto const saveResult = SaveSceneWithGroups( inSceneManager, newPath );
    if ( !saveResult )
    {
        saveResult.LogError();
        return false;
    }
    LOG_INFO( "Scene created at ", newPath.string() );
    return true;
}
}

// Phase 2 proved select -> edit -> save -> reload round-trips through the
// engine's real Transform serialization. Phase 3 generalizes the inspector
// (see Inspector.hpp/.cpp) to every currently-serializable component type,
// plus an entity list panel driving the same selection state as viewport
// picking. Still no Game/IGameState dependency -- picking uses raw SDL
// mouse events rather than InputState/InputSystem, which exist to feed
// IGameState::Update()'s polling model the editor doesn't have.
int main(int, char**)
{
    LOG_INSTANCE().SetLogLevel(asge::logger::LogLevel::Debug);

    namespace fs = std::filesystem;

    // asge.session and asge.prefs live in the per-user preferences directory
    // (SDL_GetPrefPath: %APPDATA%\ASGE\Editor on Windows, created on demand)
    // rather than next to the executable, which an installed editor (Program
    // Files) can't write to, or the CWD.
    fs::path const sessionFilePath = [] {
        char* const pref = SDL_GetPrefPath( "ASGE", "Editor" );
        if ( !pref ) return fs::path( "asge.session" );
        fs::path path = fs::path( pref ) / "asge.session";
        SDL_free( pref );
        return path;
    }();
    // How the editor looks and behaves (window, panel layout, preferences,
    // keybindings, recent projects); separate from asge.session, which is what is open.
    fs::path const prefsFilePath = sessionFilePath.parent_path() / "asge.prefs";
    EditorPrefs prefs;
    LoadEditorPrefs( prefsFilePath, prefs ); // before the window exists, so it opens at the saved size

    asge::video::VideoSystem videoSys;
    // Resizable, unlike every other VideoSystem consumer (see Initialize's
    // own doc comment) -- a level can be bigger than any fixed editor window,
    // so the window itself shouldn't be a hard limit. The renderer's
    // viewport is kept in sync with the live window size once per frame
    // (see below) rather than off SDL_EVENT_WINDOW_RESIZED's own data1/
    // data2 -- during a live drag-resize, or right after a maximize,
    // SDL_Renderer's internal output size doesn't necessarily match that
    // event's payload yet, so a viewport set from it could be applied
    // before the renderer itself has actually caught up. Re-deriving from
    // IWindow::Size() every frame instead means the viewport is always
    // whatever's live at draw time.
    auto const initResult = videoSys.Initialize(
        "ASGE Editor", prefs.m_WindowWidth, prefs.m_WindowHeight, asge::video::GraphicsBackend::SDL, /*inResizable=*/true);
    if (!initResult)
    {
        initResult.LogError();
        return 1;
    }

    asge::filesystem::VirtualFileSystem vfs;
    asge::game::asset::AssetManager assets(vfs);
    asge::game::scene::SceneManager sceneManager(vfs);

    // Only used for the Asset Inspector's audio preview (Phase 12) -- not a
    // dependency on Game/IGameState, same as everything else here. A failed
    // init just leaves the preview's Play/Pause/Rewind buttons non-functional
    // rather than aborting the editor, unlike VideoSystem's init above.
    asge::audio::AudioDevice audioDevice;
    if ( auto const audioInit = audioDevice.Initialize(); !audioInit ) audioInit.LogError();

    // No project is auto-loaded on startup beyond whatever asge.session
    // resumes (see below, right before the main loop) -- the editor
    // otherwise opens with nothing active, no mount, no scene, until the
    // user creates or opens a project.

    auto* window   = static_cast<SDL_Window*>(videoSys.GetWindow().NativeHandle());
    auto* renderer = static_cast<SDL_Renderer*>(videoSys.GetRenderer().NativeHandle());
    SetWindowIcon(window);
    if ( prefs.m_WindowX != -1 || prefs.m_WindowY != -1 )
    {
        // Only restore a position whose title bar lands on a connected display (a monitor may have been unplugged).
        SDL_Point const grip{ prefs.m_WindowX + 40, prefs.m_WindowY + 10 };
        bool onScreen = false;
        int displayCount = 0;
        if ( SDL_DisplayID* const displays = SDL_GetDisplays( &displayCount ) )
        {
            for ( int i = 0; i < displayCount; ++i )
            {
                SDL_Rect bounds;
                if ( SDL_GetDisplayBounds( displays[i], &bounds ) && SDL_PointInRect( &grip, &bounds ) ) onScreen = true;
            }
            SDL_free( displays );
        }
        if ( onScreen ) SDL_SetWindowPosition( window, prefs.m_WindowX, prefs.m_WindowY );
    }
    if ( prefs.m_WindowMaximized ) SDL_MaximizeWindow( window );

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    // No imgui.ini -- ImGui otherwise persists every window's position/
    // size/collapsed-state there and reloads it next launch, which silently
    // overrides every ImGuiCond_FirstUseEver hint below after the first run
    // (ImGui treats a window with saved settings as "already placed").
    // Every panel should open at its coded default position every time.
    ImGui::GetIO().IniFilename = nullptr;
    // Draw the cursor ourselves rather than relying on SDL/X11's system
    // cursor -- under WSLg, the nested compositor's cursor-theme lookup can
    // silently fail, leaving the real OS cursor invisible (but still
    // functional) with no fix on the engine/editor side. This bypasses that
    // entirely instead of chasing an environment-specific rendering bug.
    ImGui::GetIO().MouseDrawCursor = true;
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);
    ApplyEditorStyle( prefs );
    SetBottomPanelLayout( prefs.m_Bottom );

    InitConsolePanel(); // connects to Logger's OnLog signal -- there's no terminal to read LOG_* output from otherwise

    auto selectedEntity = asge::ecs::Entity::Null();
    AssetPick selectedAsset; // last entry clicked in the Assets panel, kept across frames for the Asset Inspector to show
    float gridSpacing = 50.0f; // world units between grid lines; editor-configurable, see the View menu's Grid modal

    // Phase 12: Path's "Select Waypoints" viewport mode -- see
    // WaypointEditState's own doc comment. Self-healing rather than reset at
    // every place its target entity could become invalid (deleted, scene
    // switched/evicted): checked once per frame below, right before it's
    // used for anything.
    WaypointEditState waypointEdit;

    // The target game window size DrawCameraOverlays/DrawGameWindowPreview
    // size their previews against -- an editor display setting (saved/
    // restored via a Project's own [View] table, not as scene data) since
    // nothing in the engine's own scene/config schema currently models "the
    // target game's window size" for this to read instead.
    int targetGameWidth = 1280;
    int targetGameHeight = 720;
    int targetGameFps = 60;

    // Draft copies the View menu's Grid/Game Window modals edit -- only
    // copied back into gridSpacing/targetGameWidth/targetGameHeight on
    // "Apply"; "Close" just drops the draft, discarding whatever was typed.
    // Seeded from the live values the frame each modal opens (not every
    // frame, which would stomp mid-edit drags back to the live value).
    float draftGridSpacing = gridSpacing;
    int draftTargetWidth = targetGameWidth;
    int draftTargetHeight = targetGameHeight;
    int draftTargetFps = targetGameFps;

    // Phase 11: Create a Project modal's own draft fields, seeded (name/
    // folder cleared, grid/window defaulted to the live values) the frame
    // the modal opens.
    char createProjectNameBuf[128] = "";
    fs::path createProjectFolder;
    float createProjectGrid = gridSpacing;
    int createProjectWidth = targetGameWidth;
    int createProjectHeight = targetGameHeight;
    int createProjectFps = targetGameFps;

    // Create a Scene modal's own draft field, plus its placeholder text --
    // ImGui::InputTextWithHint needs the hint string alive every frame it's
    // drawn, not just the frame the modal opens, so this can't be a local
    // recomputed only on open the way the char buffer's reset is.
    char createSceneNameBuf[128] = "";
    SceneKind createSceneKind = SceneKind::Screen;
    std::string createScenePlaceholder;

    // Phase 16: Create UI Element modal's own draft fields -- reset by
    // resetUICreateDraft (below, near where the modals are drawn) each time
    // Type Selection picks a type, same "seeded fresh on open" convention as
    // the drafts above.
    UIElementType uiCreateType = UIElementType::Button;
    char uiCreateNameBuf[128] = "";
    float uiCreatePos[2]{ 0.0f, 0.0f };
    float uiCreateSize[2]{ asge::game::ui::consts::kButtonSize.x(), asge::game::ui::consts::kButtonSize.y() };
    bool uiCreateAutoSize = true;      // Label only -- nullopt m_Size (fit the text) vs. uiCreateSize
    bool uiCreateScreenSpace = true;
    bool uiCreateEnabled = true;       // Button only
    char uiCreateTextBuf[256] = "";
    std::string uiCreateFontPath; // Phase 16: picked from KnownFontPaths, not hand-typed -- see DrawAssetPathCombo
    int uiCreateFontPixelHeight = asge::game::ui::consts::kFontPixelHeight;
    int uiCreateAlign = static_cast<int>( asge::str::TextAlign::Left );
    int uiCreateVAlign = static_cast<int>( asge::game::components::VerticalAlign::Center );
    float uiCreateTextColor[4]{};
    float uiCreateButtonColor[4]{};
    float uiCreateButtonHoverColor[4]{};
    float uiCreateButtonPressedColor[4]{};
    // Phase 17: Checkbox/Slider/Panel drafts. The three Button colors above
    // double as a Checkbox's box colors and a Slider's thumb colors, since
    // all three are the same StateColors triple.
    bool uiCreateChecked = false;               // Checkbox only
    float uiCreateCheckColor[4]{};              // Checkbox only
    float uiCreateMin = 0.0f, uiCreateMax = 1.0f, uiCreateValue = 0.0f; // Slider only
    float uiCreateTrackColor[4]{};              // Slider only
    int uiCreateFillDirection = 0;              // ProgressBar only (components::FillDirection), from here down
    float uiCreateBarMin = 0.0f, uiCreateBarMax = 1.0f, uiCreateBarStart = 0.0f, uiCreateBarStep = 0.1f;
    float uiCreateBarBackground[4]{}, uiCreateBarFill[4]{}, uiCreateBarBorder[4]{};
    float uiCreateBackground[4]{};              // Panel only, from here down
    bool uiCreateBorder = true;
    float uiCreateBorderColor[4]{};
    float uiCreateMargin[2]{}, uiCreatePadding[2]{}, uiCreateSpacing[2]{};
    int uiCreateLayout = 0;                     // asge::game::components::PanelLayout
    int uiCreateLayoutRows = 3, uiCreateLayoutCols = 3;
    // Phase 17: "Panel Parent" section -- Null means no parent.
    asge::ecs::Entity uiCreateParent = asge::ecs::Entity::Null();

    // View > Scene > Rename Scene... modal's field, seeded from the active scene's name when it opens.
    char sceneNameBuf[128] = "";

    // The three (now four, see below) top-center HUD panels' combined
    // width, from last frame -- ImGui can't report a window's AutoResize
    // size before it's actually drawn once, so centering the group this
    // frame off last frame's total (updated after the last one is drawn
    // below) is the standard immediate-mode fix for that chicken-and-egg
    // problem. One frame of lag on a width change (e.g. the mouse-position
    // text getting longer) is imperceptible; 0 here just means frame one
    // starts slightly off-center and self-corrects on frame two.
    float hudGroupWidth = 0.0f;

    // Widths of the docked Entities (left) and Inspector (right) panels; the scene viewport is the space between.
    DockLayout& dockLayout = prefs.m_Dock;

    // Phase 11: what used to be Save Session/Open Session is now a Project
    // (.asgeproject, explicitly saved) plus this -- nullopt until Create a
    // Project/Open... actually establishes one. Which of its scenes (if
    // any) is active is Project::m_ActiveSceneIndex, editor-only state, not
    // itself part of the .asgeproject file (see asge.session instead).
    std::optional<Project> currentProject;

    FileDialogResult createProjectFolderDialogResult;
    FileDialogResult cppAsgeFolderDialogResult;
    CppBuild cppBuild;
    bool showAnimGraph = false;
    bool showClipSet = false;
    bool showQuestEditor = false;
    bool animPreview = false;
    bool showBuildOutput = false; // opens by itself when a compile or run starts
    enum class CppAction { None, Compile, Run, CompileAndRun };
    CppAction pendingCppAction = CppAction::None; // set by the menu or a shortcut, run once the menu state is known
    char cppAsgeFolderBuf[512] = ASGE_EDITOR_SOURCE_DIR; // dev default: the tree this editor was built from
    FileDialogResult saveProjectAsDialogResult;
    FileDialogResult openProjectDialogResult;
    FileDialogResult openSceneDialogResult;
    FileDialogResult savePrefabDialogResult;
    asge::ecs::Entity pendingPrefabRoot = asge::ecs::Entity::Null(); // entity the open "Save as Prefab" dialog will write

    // Reads the live window state and bottom panel layout into prefs, then writes asge.prefs.
    // Size/position are skipped while maximized/minimized, so un-maximizing next launch restores the old size.
    auto const saveEditorPrefsNow = [&]() noexcept
    {
        SDL_WindowFlags const flags = SDL_GetWindowFlags( window );
        prefs.m_WindowMaximized = ( flags & SDL_WINDOW_MAXIMIZED ) != 0;
        if ( !( flags & ( SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED | SDL_WINDOW_FULLSCREEN ) ) )
        {
            SDL_GetWindowSize( window, &prefs.m_WindowWidth, &prefs.m_WindowHeight );
            SDL_GetWindowPosition( window, &prefs.m_WindowX, &prefs.m_WindowY );
        }
        prefs.m_Bottom = GetBottomPanelLayout();
        SaveEditorPrefs( prefs, prefsFilePath );
    };

    // Which build toolchain C++ Project > Compile uses. Scanned once in the
    // background (it runs vswhere/cmake/compilers), chosen per machine rather
    // than per project, and remembered in asge.prefs. Older editors kept it in
    // toolchain.txt: migrate it once, then delete that file.
    if ( fs::path const legacyToolchainPath = sessionFilePath.parent_path() / "toolchain.txt";
         fs::exists( legacyToolchainPath ) )
    {
        if ( prefs.m_Toolchain.empty() )
        {
            std::ifstream in( legacyToolchainPath );
            std::getline( in, prefs.m_Toolchain );
        }
        SaveEditorPrefs( prefs, prefsFilePath );
        std::error_code removeError;
        fs::remove( legacyToolchainPath, removeError );
    }
    std::future<std::vector<Toolchain>> toolchainScan = std::async( std::launch::async, ScanToolchains );
    std::vector<Toolchain> toolchains;
    std::string& cppToolchainId = prefs.m_Toolchain;
    std::optional<std::string> pendingToolchainId; // set while the "Switch Toolchain" modal asks to confirm
    bool openToolchainModal = false;
    std::string toolchainSwitchError; // shown in the modal when deleting code/build fails
    std::string deleteCppError;       // shown in the Delete C++ Project modal when the delete fails
    auto const chosenConfigureArgs = [&]() -> std::vector<std::string>
    {
        for ( auto const& toolchain : toolchains )
        {
            if ( toolchain.m_Usable && toolchain.m_Id == cppToolchainId ) return toolchain.m_ConfigureArgs;
        }
        return {};
    };
    auto const setToolchain = [&]( std::string const& inId )
    {
        cppToolchainId = inId;
        saveEditorPrefsNow();
    };
    float sessionAutosaveTimer = 0.0f;

    // Preferences modal: a draft edited until Apply, and which action (if any) is waiting for its new key.
    EditorPrefs draftPrefs;
    int rebindAction = -1;
    // Menu shortcut hint for an action's current binding.
    auto const keyHint = [&]( EditorAction inAction ) { return FormatKeyBinding( prefs.m_Keys[static_cast<std::size_t>( inAction )] ); };
    // The action bound to this key press, -1 if none.
    auto const boundAction = [&]( SDL_KeyboardEvent const& inKey ) -> int
    {
        for ( std::size_t i = 0; i < kEditorActionCount; ++i )
        {
            if ( MatchesKeyBinding( prefs.m_Keys[i], inKey ) ) return static_cast<int>( i );
        }
        return -1;
    };
    // No shortcut fires under an open popup or menu; bare keys (no Ctrl/Alt) also not while typing.
    auto const shortcutAllowed = []( KeyBinding const& inBinding ) noexcept
    {
        if ( ImGui::IsPopupOpen( "", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel ) ) return false;
        bool const bare = !( inBinding.m_Mods & ( SDL_KMOD_CTRL | SDL_KMOD_ALT ) );
        return !bare || !ImGui::GetIO().WantTextInput;
    };

    auto const saveEditorSessionNow = [&]() noexcept
    {
        std::optional<fs::path> const activeScenePath =
            ( currentProject && currentProject->m_ActiveSceneIndex >= 0
              && currentProject->m_ActiveSceneIndex < static_cast<int>( currentProject->m_Scenes.size() ) )
            ? std::optional<fs::path>( currentProject->m_Scenes[currentProject->m_ActiveSceneIndex].m_Path )
            : std::nullopt;
        std::optional<fs::path> const projectPath =
            currentProject ? std::optional<fs::path>( currentProject->m_FilePath ) : std::nullopt;
        if ( auto const r = SaveEditorSession( projectPath, activeScenePath, sessionFilePath ); !r ) r.LogError();
    };

    // Phase 4: viewport free-drag + translate gizmo. draggingEntity is the
    // entity currently being moved (Null() when nothing is); dragAxis is
    // GizmoAxis::None for unconstrained free-drag, or X/Y when the drag
    // started on a gizmo arm instead.
    auto draggingEntity = asge::ecs::Entity::Null();
    GizmoAxis dragAxis = GizmoAxis::None;

    // Phase 9: middle-mouse-drag camera pan -- independent of draggingEntity/
    // dragAxis above (a different mouse button), so both can never be
    // active from the same drag.
    bool panningCamera = false;

    // Phase 12: dragging an existing waypoint while "Select Waypoints" mode
    // is active -- a click that lands on an existing point moves it instead
    // of appending a new one. -1 means nothing's being dragged.
    int draggingWaypointIndex = -1;

    // Phase 12 step 4: Collider's "Draw Collider" viewport mode -- see
    // ColliderDrawState's own doc comment. colliderDragging/
    // colliderDragStartWorld are the drag's own ephemeral state, kept out
    // of ColliderDrawState the same way draggingWaypointIndex is kept out
    // of WaypointEditState.
    ColliderDrawState colliderDraw;
    bool colliderDragging = false;
    asge::math::Float2 colliderDragStartWorld{};

    // Resume whatever asge.session last remembered, if it exists and its
    // project still does too -- everything it needs (window, sceneManager,
    // assets, vfs, gridSpacing/targetGameWidth/targetGameHeight,
    // currentProject, selectedEntity) is already set up above.
    if ( fs::exists( sessionFilePath ) )
    {
        std::optional<fs::path> sessionProjectPath;
        std::optional<fs::path> sessionActiveScenePath;
        auto const sessionLoadResult = LoadEditorSession( sessionFilePath, sessionProjectPath, sessionActiveScenePath );
        if ( !sessionLoadResult ) sessionLoadResult.LogError();
        else if ( sessionProjectPath && fs::exists( *sessionProjectPath ) )
        {
            Project loaded;
            auto const projectResult = LoadProject(
                vfs, *sessionProjectPath, loaded, gridSpacing, targetGameWidth, targetGameHeight, targetGameFps );
            if ( !projectResult )
            {
                projectResult.LogError();
            }
            else
            {
                currentProject = std::move( loaded );
                PushRecentProject( prefs, currentProject->m_FilePath );
                UpdateWindowTitle( window, &*currentProject );

                int resumeIndex = -1;
                if ( sessionActiveScenePath )
                {
                    for ( std::size_t i = 0; i < currentProject->m_Scenes.size(); ++i )
                    {
                        if ( currentProject->m_Scenes[i].m_Path == *sessionActiveScenePath )
                        {
                            resumeIndex = static_cast<int>( i );
                            break;
                        }
                    }
                }
                if ( resumeIndex < 0 ) resumeIndex = FirstPrimaryScene( *currentProject );
                if ( resumeIndex >= 0 )
                {
                    SwitchToScene(
                        *currentProject, resumeIndex, sceneManager, assets, videoSys.GetRenderer(), selectedEntity );
                }
                LOG_INFO( "Resumed project from ", sessionProjectPath->string() );
            }
        }
    }

    // Phase 12: shared by File > Save/Save Scene and the CTRL+S/CTRL+P
    // shortcuts below, so there's one place that knows how to save each --
    // re-checks currentProject itself (not a possibly-stale hasProject/
    // hasActiveScene snapshot) since these can now fire from inside the
    // event loop, before this frame's menu-bar code computes those.
    auto const saveProjectNow = [&]() noexcept
    {
        if (!currentProject) return;
        auto const saveResult = SaveProject(
            vfs, sceneManager.GetRegistry(), *currentProject, gridSpacing, targetGameWidth, targetGameHeight, targetGameFps);
        if (!saveResult) saveResult.LogError();
        else LOG_INFO("Project saved to ", currentProject->m_FilePath.string());
    };
    auto const saveActiveSceneNow = [&]() noexcept
    {
        if (!currentProject
         || currentProject->m_ActiveSceneIndex < 0
         || currentProject->m_ActiveSceneIndex >= static_cast<int>(currentProject->m_Scenes.size())) return;
        auto& active = currentProject->m_Scenes[currentProject->m_ActiveSceneIndex];
        auto const saveResult = SaveSceneWithGroups( sceneManager, active.m_Path );
        if (!saveResult) saveResult.LogError();
        else
        {
            active.m_Dirty = false;
            LOG_INFO("Scene saved to ", active.m_Path.string());
        }
    };

    // Phase 12 step 4: an entity's world-space origin, for converting the
    // "Draw Collider" viewport drag's absolute world points into
    // Collider::m_LocalBounds' Transform-relative offset (see
    // ViewportOverlay.cpp's DrawColliderOverlays for the same convention).
    // {0,0} if the entity has no Transform, same fallback GetEntityWorldBounds uses.
    auto const entityOrigin = [&]( asge::ecs::Entity inEntity ) noexcept -> asge::math::Float2
    {
        if ( auto t = sceneManager.GetRegistry().GetComponent<Transform>( inEntity ) )
        {
            return { t.Value().get().m_WorldCoordinates.x(), t.Value().get().m_WorldCoordinates.y() };
        }
        return {};
    };

    constexpr float kZoomStep = 1.1f; // per wheel notch or Zoom In/Out press
    // Zooms the editor camera by inFactor, keeping the world point under inScreenPos fixed.
    auto const zoomCameraAt = [&]( float inFactor, asge::math::Float2 inScreenPos ) noexcept
    {
        auto& videoRenderer = videoSys.GetRenderer();
        auto camera = videoRenderer.GetCamera();
        auto const& viewport = videoRenderer.GetViewport();
        auto const worldBefore = asge::video::ScreenToWorld( camera, viewport, inScreenPos );
        camera.m_Zoom = std::clamp( camera.m_Zoom * inFactor, 0.1f, 10.0f );
        camera.m_X = worldBefore.x() - ( inScreenPos.x() - viewport.m_X ) / camera.m_Zoom;
        camera.m_Y = worldBefore.y() - ( inScreenPos.y() - viewport.m_Y ) / camera.m_Zoom;
        videoRenderer.SetCamera( camera );
    };
    auto const viewportCenter = [&]() noexcept -> asge::math::Float2
    {
        auto const& viewport = videoSys.GetRenderer().GetViewport();
        return { viewport.m_X + viewport.m_Width * 0.5f, viewport.m_Y + viewport.m_Height * 0.5f };
    };
    // Pans the camera so the selected entity's origin sits at the viewport center.
    auto const frameSelected = [&]() noexcept
    {
        if ( selectedEntity == asge::ecs::Entity::Null() ) return;
        auto& videoRenderer = videoSys.GetRenderer();
        auto camera = videoRenderer.GetCamera();
        auto const& viewport = videoRenderer.GetViewport();
        auto const origin = entityOrigin( selectedEntity );
        camera.m_X = origin.x() - viewport.m_Width * 0.5f / camera.m_Zoom;
        camera.m_Y = origin.y() - viewport.m_Height * 0.5f / camera.m_Zoom;
        videoRenderer.SetCamera( camera );
    };

    bool running = true;
    while (running)
    {
        // Self-heals WaypointEditState rather than resetting it at every
        // place its target entity could become invalid (Delete, a scene
        // switch/evict) -- one guard here covers all of them.
        if (waypointEdit.m_Active
         && !sceneManager.GetRegistry().HasComponent<Path>(waypointEdit.m_Entity))
        {
            waypointEdit.Reset();
            draggingWaypointIndex = -1;
        }
        if (colliderDraw.m_Active
         && !sceneManager.GetRegistry().HasComponent<Collider>(colliderDraw.m_Entity))
        {
            colliderDraw = ColliderDrawState{};
            colliderDragging = false;
        }

        // A shortcut whose menu or panel code runs later this frame; applied there.
        std::optional<EditorAction> keyAction;

        SDL_Event event;
        while (SDL_PollEvent(&event))
        {
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_QUIT)
            {
                running = false;
            }
            else if (event.type == SDL_EVENT_KEY_DOWN && rebindAction >= 0)
            {
                // Preferences > Rebind: the next non-modifier key becomes the binding, Esc cancels.
                SDL_Keycode const key = event.key.key;
                bool const isModifier = key == SDLK_LCTRL || key == SDLK_RCTRL || key == SDLK_LSHIFT || key == SDLK_RSHIFT
                    || key == SDLK_LALT || key == SDLK_RALT || key == SDLK_LGUI || key == SDLK_RGUI;
                // Esc is left to the Preferences modal, so it cancels the rebind without also closing it
                if (key != SDLK_ESCAPE && !isModifier)
                {
                    draftPrefs.m_Keys[static_cast<std::size_t>(rebindAction)] = KeyBinding{ key, NormalizeKeyMods(event.key.mod) };
                    rebindAction = -1;
                }
            }
            else if (event.type == SDL_EVENT_KEY_DOWN
                   && event.key.key == SDLK_ESCAPE
                   && waypointEdit.m_Active)
            {
                // Cancel -- restore whatever the entity's waypoints were
                // before this mode started.
                if (auto pf = sceneManager.GetRegistry().GetComponent<Path>(waypointEdit.m_Entity))
                {
                    pf.Value().get().m_Waypoints = waypointEdit.m_Snapshot;
                    RebuildPath(pf.Value().get());
                }
                waypointEdit.Reset();
                draggingWaypointIndex = -1;
            }
            else if (event.type == SDL_EVENT_KEY_DOWN
                   && event.key.key == SDLK_ESCAPE
                   && colliderDraw.m_Active)
            {
                // Cancel -- restore whatever shape the entity had before
                // this mode started.
                if (auto collider = sceneManager.GetRegistry().GetComponent<Collider>(colliderDraw.m_Entity))
                {
                    collider.Value().get().m_LocalBounds = colliderDraw.m_Snapshot;
                }
                colliderDraw = ColliderDrawState{};
                colliderDragging = false;
            }
            else if (int const action = event.type == SDL_EVENT_KEY_DOWN ? boundAction(event.key) : -1;
                     action >= 0 && shortcutAllowed(prefs.m_Keys[static_cast<std::size_t>(action)]))
            {
                switch (static_cast<EditorAction>(action))
                {
                    case EditorAction::SaveScene:         saveActiveSceneNow(); break;
                    case EditorAction::SaveProject:       saveProjectNow(); break;
                    case EditorAction::Compile:           pendingCppAction = CppAction::Compile; break;
                    case EditorAction::Run:               pendingCppAction = CppAction::Run; break;
                    case EditorAction::CompileAndRun:     pendingCppAction = CppAction::CompileAndRun; break;
                    case EditorAction::Deselect:          selectedEntity = asge::ecs::Entity::Null(); break;
                    case EditorAction::ResetView:         videoSys.GetRenderer().SetCamera(asge::video::Camera{}); break;
                    case EditorAction::ZoomIn:            zoomCameraAt(kZoomStep, viewportCenter()); break;
                    case EditorAction::ZoomOut:           zoomCameraAt(1.0f / kZoomStep, viewportCenter()); break;
                    case EditorAction::FrameSelected:     frameSelected(); break;
                    case EditorAction::ToggleBuildOutput: showBuildOutput = !showBuildOutput; break;
                    case EditorAction::ToggleBottomPanel:
                    {
                        auto layout = GetBottomPanelLayout();
                        layout.m_Minimized = !layout.m_Minimized;
                        SetBottomPanelLayout(layout);
                        break;
                    }
                    case EditorAction::NewQuestSet:       AskNewQuestSet(window); break;
                    case EditorAction::OpenQuestSet:      AskOpenQuestSet(window); break;
                    case EditorAction::OpenQuestEditor:   showQuestEditor = true; break;
                    default: keyAction = static_cast<EditorAction>(action); break;
                }
            }
            else if (event.type == SDL_EVENT_MOUSE_WHEEL && !ImGui::GetIO().WantCaptureMouse)
            {
                // Anchored on the cursor, so scrolling near an edge complements
                // the middle-drag pan instead of fighting it.
                zoomCameraAt( event.wheel.y > 0.0f ? kZoomStep : 1.0f / kZoomStep,
                              { event.wheel.mouse_x, event.wheel.mouse_y } );
            }
            else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN
                   && event.button.button == SDL_BUTTON_MIDDLE
                   && !ImGui::GetIO().WantCaptureMouse)
            {
                panningCamera = true;
            }
            else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_MIDDLE)
            {
                panningCamera = false;
            }
            else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN
                   && event.button.button == SDL_BUTTON_RIGHT
                   && !ImGui::GetIO().WantCaptureMouse
                   && waypointEdit.m_Active)
            {
                // Right-click removes the waypoint under the cursor, if any.
                asge::math::Float2 const screenPos{ event.button.x, event.button.y };
                auto route = sceneManager.GetRegistry().GetComponent<Transform>(waypointEdit.m_Entity);
                if (auto pf = sceneManager.GetRegistry().GetComponent<Path>(waypointEdit.m_Entity); pf && route)
                {
                    auto& waypoints = pf.Value().get().m_Waypoints;
                    int const hitIndex = PickWaypointAt(videoSys.GetRenderer(), route.Value().get(), waypoints, screenPos);
                    if (hitIndex > 0) // waypoint 0 is locked to the route origin, never removed
                    {
                        waypoints.erase(waypoints.begin() + hitIndex);
                        waypointEdit.m_SelectedIndex = -1;
                        if (draggingWaypointIndex == hitIndex) draggingWaypointIndex = -1;
                        else if (draggingWaypointIndex > hitIndex) --draggingWaypointIndex;
                        RebuildPath(pf.Value().get());
                        MarkActiveSceneDirty(currentProject);
                    }
                }
            }
            else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN
                   && event.button.button == SDL_BUTTON_LEFT
                   && !ImGui::GetIO().WantCaptureMouse)
            {
                asge::math::Float2 const screenPos{ event.button.x, event.button.y };

                if (waypointEdit.m_Active)
                {
                    // Phase 12: a click in this mode either grabs an
                    // existing waypoint for dragging (landing on one) or
                    // appends a new one -- the target stays fixed for the
                    // whole mode, so this never touches selectedEntity/
                    // draggingEntity.
                    auto route = sceneManager.GetRegistry().GetComponent<Transform>(waypointEdit.m_Entity);
                    if (auto pf = sceneManager.GetRegistry().GetComponent<Path>(waypointEdit.m_Entity); pf && route)
                    {
                        auto& waypoints = pf.Value().get().m_Waypoints;
                        int const hitIndex = PickWaypointAt(videoSys.GetRenderer(), route.Value().get(), waypoints, screenPos);
                        if (hitIndex > 0)
                        {
                            draggingWaypointIndex = hitIndex; // waypoint 0 is locked, so never grabbed
                            waypointEdit.m_SelectedIndex = hitIndex;
                        }
                        else if (hitIndex == 0)
                        {
                            // Clicking the locked origin neither drags nor adds a point on top of it.
                            waypointEdit.m_SelectedIndex = 0;
                        }
                        else
                        {
                            auto const worldPos = asge::video::ScreenToWorld(
                                videoSys.GetRenderer().GetCamera(), videoSys.GetRenderer().GetViewport(), screenPos);
                            auto const previousWorld = waypoints.empty()
                                ? std::optional<asge::math::Float2>{}
                                : std::optional<asge::math::Float2>{PathLocalToWorld(route.Value().get(), waypoints.back())};
                            auto const snapped = SnapWaypointWorld(
                                worldPos, previousWorld, (SDL_GetModState() & SDL_KMOD_SHIFT) != 0,
                                waypointEdit.m_SnapToGrid, gridSpacing);
                            waypoints.push_back(PathWorldToLocal(route.Value().get(), snapped));
                            waypointEdit.m_SelectedIndex = static_cast<int>(waypoints.size()) - 1;
                            RebuildPath(pf.Value().get());
                            MarkActiveSceneDirty(currentProject);
                        }
                    }
                }
                else if (colliderDraw.m_Active)
                {
                    // Phase 12 step 4: starts the drag at the click point,
                    // with a zero-size shape immediately so there's visible
                    // feedback even before any motion -- SDL_EVENT_MOUSE_MOTION
                    // below grows it as the mouse moves.
                    colliderDragging = true;
                    colliderDragStartWorld = asge::video::ScreenToWorld(
                        videoSys.GetRenderer().GetCamera(), videoSys.GetRenderer().GetViewport(), screenPos);
                    if (auto collider = sceneManager.GetRegistry().GetComponent<Collider>(colliderDraw.m_Entity))
                    {
                        auto const origin = entityOrigin(colliderDraw.m_Entity);
                        auto& bounds = collider.Value().get().m_LocalBounds;
                        if (auto* rect = std::get_if<asge::math::Rect>(&bounds))
                        {
                            rect->m_X = colliderDragStartWorld.x() - origin.x();
                            rect->m_Y = colliderDragStartWorld.y() - origin.y();
                            rect->m_Width = 0.0f;
                            rect->m_Height = 0.0f;
                        }
                        else if (auto* circle = std::get_if<asge::math::Circle>(&bounds))
                        {
                            circle->m_Center = asge::math::Float2{
                                colliderDragStartWorld.x() - origin.x(), colliderDragStartWorld.y() - origin.y() };
                            circle->m_Radius = 0.0f;
                        }
                    }
                }
                else
                {
                    // Gizmo arms take priority over picking a (possibly
                    // different) entity underneath them.
                    auto const hitAxis = HitTestGizmo(
                        videoSys.GetRenderer(), sceneManager.GetRegistry(), selectedEntity, screenPos);
                    if (hitAxis != GizmoAxis::None)
                    {
                        draggingEntity = selectedEntity;
                        dragAxis = hitAxis;
                    }
                    else
                    {
                        // Screen->world via the renderer's own camera/viewport
                        // math (asge::video::ScreenToWorld), not a re-derived inverse.
                        auto const worldPos = asge::video::ScreenToWorld(
                            videoSys.GetRenderer().GetCamera(), videoSys.GetRenderer().GetViewport(), screenPos);
                        selectedEntity = PickEntityAt(
                            sceneManager.GetRegistry(), worldPos,
                            CollectAdditiveEntities(sceneManager, currentProject ? &*currentProject : nullptr));

                        // Selecting an entity also grabs it for an unconstrained
                        // free-drag, in case the mouse moves before releasing.
                        draggingEntity = selectedEntity;
                        dragAxis = GizmoAxis::None;
                    }
                }
            }
            else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && event.button.button == SDL_BUTTON_LEFT)
            {
                draggingEntity = asge::ecs::Entity::Null();
                draggingWaypointIndex = -1;
                if (colliderDragging)
                {
                    // One-shot: a completed drag exits "Draw Collider" mode
                    // automatically rather than staying open for another.
                    colliderDragging = false;
                    MarkActiveSceneDirty(currentProject);
                    colliderDraw = ColliderDrawState{};
                }
            }
            else if (event.type == SDL_EVENT_MOUSE_MOTION && draggingEntity != asge::ecs::Entity::Null())
            {
                if (auto transformResult = sceneManager.GetRegistry().GetComponent<Transform>(draggingEntity))
                {
                    // xrel/yrel are already a screen-space delta; dividing by
                    // zoom is the same scaling ScreenToWorld applies, without
                    // needing two absolute ScreenToWorld calls to subtract.
                    float const zoom = videoSys.GetRenderer().GetCamera().m_Zoom;
                    auto& t = transformResult.Value().get();
                    if (!t.m_Locked) // locked entities are selectable but never dragged
                    {
                        if (dragAxis != GizmoAxis::Y) t.m_LocalCoordinates.x() += event.motion.xrel / zoom;
                        if (dragAxis != GizmoAxis::X) t.m_LocalCoordinates.y() += event.motion.yrel / zoom;
                        t.m_Dirty = true;
                        MarkActiveSceneDirty(currentProject);
                    }
                }
            }
            else if (event.type == SDL_EVENT_MOUSE_MOTION && draggingWaypointIndex >= 0)
            {
                auto route = sceneManager.GetRegistry().GetComponent<Transform>(waypointEdit.m_Entity);
                if (auto pf = sceneManager.GetRegistry().GetComponent<Path>(waypointEdit.m_Entity); pf && route)
                {
                    auto& waypoints = pf.Value().get().m_Waypoints;
                    if (draggingWaypointIndex > 0 && draggingWaypointIndex < static_cast<int>(waypoints.size()))
                    {
                        // Follows the cursor in world space, stored back in the route's local space.
                        auto const worldPos = asge::video::ScreenToWorld(
                            videoSys.GetRenderer().GetCamera(), videoSys.GetRenderer().GetViewport(),
                            asge::math::Float2{event.motion.x, event.motion.y});
                        auto const previousWorld = PathLocalToWorld(
                            route.Value().get(), waypoints[static_cast<std::size_t>(draggingWaypointIndex) - 1]);
                        auto const snapped = SnapWaypointWorld(
                            worldPos, previousWorld, (SDL_GetModState() & SDL_KMOD_SHIFT) != 0,
                            waypointEdit.m_SnapToGrid, gridSpacing);
                        waypoints[static_cast<std::size_t>(draggingWaypointIndex)] = PathWorldToLocal(route.Value().get(), snapped);
                        RebuildPath(pf.Value().get());
                        MarkActiveSceneDirty(currentProject);
                    }
                }
                else
                {
                    draggingWaypointIndex = -1;
                }
            }
            else if (event.type == SDL_EVENT_MOUSE_MOTION && colliderDragging)
            {
                if (auto collider = sceneManager.GetRegistry().GetComponent<Collider>(colliderDraw.m_Entity))
                {
                    auto const worldPos = asge::video::ScreenToWorld(
                        videoSys.GetRenderer().GetCamera(), videoSys.GetRenderer().GetViewport(),
                        asge::math::Float2{ event.motion.x, event.motion.y });
                    auto const origin = entityOrigin(colliderDraw.m_Entity);
                    auto& bounds = collider.Value().get().m_LocalBounds;
                    if (auto* rect = std::get_if<asge::math::Rect>(&bounds))
                    {
                        float const startX = colliderDragStartWorld.x() - origin.x();
                        float const startY = colliderDragStartWorld.y() - origin.y();
                        float const curX = worldPos.x() - origin.x();
                        float const curY = worldPos.y() - origin.y();
                        rect->m_X = std::min(startX, curX);
                        rect->m_Y = std::min(startY, curY);
                        rect->m_Width = std::abs(curX - startX);
                        rect->m_Height = std::abs(curY - startY);
                    }
                    else if (auto* circle = std::get_if<asge::math::Circle>(&bounds))
                    {
                        float const dx = worldPos.x() - colliderDragStartWorld.x();
                        float const dy = worldPos.y() - colliderDragStartWorld.y();
                        circle->m_Radius = std::sqrt(dx * dx + dy * dy);
                    }
                    MarkActiveSceneDirty(currentProject);
                }
                else
                {
                    colliderDragging = false;
                }
            }
            else if (event.type == SDL_EVENT_MOUSE_MOTION && panningCamera)
            {
                // Content follows the cursor (the usual "hand tool" feel),
                // so the camera itself moves opposite the drag -- same
                // xrel/zoom scaling as the entity-drag branch above, just
                // applied to the camera's own position instead of an
                // entity's Transform.
                auto& videoRenderer = videoSys.GetRenderer();
                auto camera = videoRenderer.GetCamera();
                camera.m_X -= event.motion.xrel / camera.m_Zoom;
                camera.m_Y -= event.motion.yrel / camera.m_Zoom;
                videoRenderer.SetCamera(camera);
            }
        }

        // Keeps the viewport exactly matching the live window size every
        // frame, origin pinned at (0,0) -- see the resizable-window comment
        // above for why this replaced an SDL_EVENT_WINDOW_RESIZED handler.
        // The docked panels are overlays on top of it, so resizing them never
        // moves the scene. Cheap to call unconditionally: SetViewport is just
        // a struct assignment plus one SDL_SetRenderViewport call.
        {
            auto const winSize = videoSys.GetWindow().Size();
            videoSys.GetRenderer().SetViewport( asge::video::Viewport{
                0.0f, 0.0f, static_cast<float>( winSize.x() ), static_cast<float>( winSize.y() ) } );
        }

        GET_TIMESYSTEM.Tick();

        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        // Results queued by OnFileDialogResult (possibly from another thread)
        // are drained here, once per frame, on the main thread -- nothing
        // touches SceneManager/Registry/vfs/currentProject from the dialog
        // callback itself.
        {
            std::string chosenDir;
            if (DrainFileDialogResult(createProjectFolderDialogResult, chosenDir))
            {
                if (!chosenDir.empty()) createProjectFolder = chosenDir;
            }
        }
        {
            std::string chosenDir;
            if (DrainFileDialogResult(cppAsgeFolderDialogResult, chosenDir) && !chosenDir.empty())
            {
                std::snprintf(cppAsgeFolderBuf, sizeof(cppAsgeFolderBuf), "%s", chosenDir.c_str());
            }
        }
        {
            std::string chosenPath;
            if (DrainFileDialogResult(saveProjectAsDialogResult, chosenPath))
            {
                fs::path path = chosenPath;
                if (path.filename().empty())
                {
                    LOG_WARNING("Save As dialog returned no filename -- project not saved");
                }
                else if (currentProject)
                {
                    if (path.extension().empty()) path += ".asgeproject";
                    fs::path const newDir = path.parent_path();

                    // Layer previews are tagged with their old paths -- reloaded under the new ones below.
                    UnloadAdditiveScenes(*currentProject, sceneManager);

                    // The active scene is the only one that can have live
                    // unsaved edits (nothing inactive is ever mutable
                    // through the UI) -- save it straight to its new
                    // location; every other scene's on-disk file is already
                    // current, so just copy it there instead.
                    for (std::size_t i = 0; i < currentProject->m_Scenes.size(); ++i)
                    {
                        auto& scene = currentProject->m_Scenes[i];
                        fs::path const newScenePath = newDir / scene.m_Path.filename();
                        bool ok = true;
                        if (static_cast<int>(i) == currentProject->m_ActiveSceneIndex)
                        {
                            auto const r = SaveSceneWithGroups( sceneManager, newScenePath );
                            if (!r) { r.LogError(); ok = false; }
                            else
                            {
                                scene.m_Dirty = false;
                                RenameActiveSceneWithGroups(sceneManager, newScenePath.string());
                            }
                        }
                        else
                        {
                            auto const r = asge::filesystem::Copy(scene.m_Path, newScenePath);
                            if (!r) { r.LogError(); ok = false; }
                            else if (std::error_code groupsEc; fs::exists(GroupsFilePath(scene.m_Path), groupsEc))
                            {
                                fs::copy_file(GroupsFilePath(scene.m_Path), GroupsFilePath(newScenePath),
                                              fs::copy_options::overwrite_existing, groupsEc);
                            }
                        }
                        if (ok) scene.m_Path = newScenePath;
                    }

                    currentProject->m_FilePath = path;
                    LoadActiveScreenLayers(*currentProject, sceneManager, assets, videoSys.GetRenderer());
                    auto const saveResult = SaveProject(
                        vfs, sceneManager.GetRegistry(), *currentProject, gridSpacing, targetGameWidth, targetGameHeight, targetGameFps);
                    if (!saveResult) saveResult.LogError();
                    else LOG_INFO("Project saved to ", path.string());
                    UpdateWindowTitle(window, &*currentProject);
                }
            }
        }
        {
            std::string chosenPath;
            if (DrainFileDialogResult(openProjectDialogResult, chosenPath))
            {
                if (chosenPath.empty())
                {
                    LOG_WARNING("Open dialog returned no file -- nothing loaded");
                }
                else
                {
                    fs::path const path = chosenPath;

                    // Save whatever's currently open first, same as Create
                    // a Project.
                    if (currentProject)
                    {
                        if (currentProject->m_ActiveSceneIndex >= 0)
                        {
                            auto& active = currentProject->m_Scenes[currentProject->m_ActiveSceneIndex];
                            if (active.m_Dirty)
                            {
                                auto const r = SaveSceneWithGroups( sceneManager, active.m_Path );
                                if (r) active.m_Dirty = false; else r.LogError();
                            }
                        }
                        auto const r = SaveProject(
                            vfs, sceneManager.GetRegistry(), *currentProject, gridSpacing, targetGameWidth, targetGameHeight, targetGameFps);
                        if (!r) r.LogError();
                    }
                    sceneManager.UnloadScene();
                    if (currentProject) UnloadAdditiveScenes(*currentProject, sceneManager);
                    sceneManager.ClearCache();
                    ClearAllGroups();

                    Project loaded;
                    auto const loadResult = LoadProject(vfs, path, loaded, gridSpacing, targetGameWidth, targetGameHeight, targetGameFps);
                    if (!loadResult)
                    {
                        loadResult.LogError();
                    }
                    else
                    {
                        currentProject = std::move(loaded);
                        selectedEntity = asge::ecs::Entity::Null();
                        ResetEntityDisplayIds();
                        LOG_INFO("Project loaded from ", path.string());
                        PushRecentProject(prefs, path);
                        saveEditorPrefsNow();
                        UpdateWindowTitle(window, &*currentProject);
                        if (int const first = FirstPrimaryScene(*currentProject); first >= 0)
                        {
                            SwitchToScene(
                                *currentProject, first, sceneManager, assets, videoSys.GetRenderer(), selectedEntity);
                        }
                    }
                }
            }
        }
        {
            std::string chosenPath;
            if (DrainFileDialogResult(openSceneDialogResult, chosenPath))
            {
                if (chosenPath.empty())
                {
                    LOG_WARNING("Open Scene dialog returned no file -- nothing loaded");
                }
                else if (currentProject)
                {
                    fs::path const path = chosenPath;
                    int existingIndex = -1;
                    for (std::size_t i = 0; i < currentProject->m_Scenes.size(); ++i)
                    {
                        if (currentProject->m_Scenes[i].m_Path == path) { existingIndex = static_cast<int>(i); break; }
                    }
                    if (existingIndex < 0)
                    {
                        currentProject->m_Scenes.push_back(ProjectScene{ path.stem().string(), path, false });
                        existingIndex = static_cast<int>(currentProject->m_Scenes.size()) - 1;
                    }
                    SwitchToScene(
                        *currentProject, existingIndex, sceneManager, assets, videoSys.GetRenderer(), selectedEntity);
                    LOG_INFO("Scene opened from ", path.string());
                }
            }
        }

        bool const hasProject = currentProject.has_value();
        bool const hasActiveScene = hasProject
            && currentProject->m_ActiveSceneIndex >= 0
            && currentProject->m_ActiveSceneIndex < static_cast<int>(currentProject->m_Scenes.size());

        bool openCreateProjectModal = false;
        bool openCreateSceneModal = false;
        bool openCreateProjectFolderDialog = false;
        bool openSaveProjectAsDialog = false;
        bool openOpenProjectDialog = false;
        bool openOpenSceneDialog = false;
        bool openGridModal = false;
        bool openRenameSceneModal = false;
        bool openDeleteSceneModal = false;
        if ( toolchainScan.valid() && toolchainScan.wait_for( std::chrono::seconds( 0 ) ) == std::future_status::ready )
        {
            toolchains = toolchainScan.get();
        }
        bool openGameWindowModal = false;
        bool openPrefsModal = false;
        fs::path openRecentPath; // set by File > Open Recent, opened through openProjectDialogResult below
        bool openCppProjectModal = false;
        bool openDeleteCppModal = false;
        bool openCppAsgeFolderDialog = false;
        bool const cppLinked = hasProject && IsCppProjectLinked(currentProject->m_FilePath);
        switch (keyAction.value_or(EditorAction::Count))
        {
            case EditorAction::NewScene:      openCreateSceneModal = hasProject; break;
            case EditorAction::NewProject:    openCreateProjectModal = true; break;
            case EditorAction::OpenProject:   openOpenProjectDialog = true; break;
            case EditorAction::OpenScene:     openOpenSceneDialog = hasProject; break;
            case EditorAction::SaveProjectAs: openSaveProjectAsDialog = hasProject; break;
            case EditorAction::Preferences:   openPrefsModal = true; break;
            default: break;
        }
        if (ImGui::BeginMainMenuBar())
        {
            if (ImGui::BeginMenu("File"))
            {
                if (ImGui::BeginMenu("New"))
                {
                    if (ImGui::MenuItem("Create a Project...", keyHint(EditorAction::NewProject).c_str())) openCreateProjectModal = true;
                    if (!hasProject) ImGui::BeginDisabled();
                    if (ImGui::MenuItem("Create a Scene...", keyHint(EditorAction::NewScene).c_str())) openCreateSceneModal = true;
                    if (!hasProject) ImGui::EndDisabled();
                    ImGui::EndMenu();
                }
                ImGui::Separator();

                if (!hasProject) ImGui::BeginDisabled();
                // A project always has a real m_FilePath the moment it
                // exists (Create a Project auto-saves it immediately), so
                // unlike Scene's Save this never needs a Save-As fallback.
                if (ImGui::MenuItem("Save", keyHint(EditorAction::SaveProject).c_str())) saveProjectNow();
                if (ImGui::MenuItem("Save As...", keyHint(EditorAction::SaveProjectAs).c_str())) openSaveProjectAsDialog = true;
                if (!hasProject) ImGui::EndDisabled();

                ImGui::Separator();
                if (!hasActiveScene) ImGui::BeginDisabled();
                if (ImGui::MenuItem("Save Scene", keyHint(EditorAction::SaveScene).c_str())) saveActiveSceneNow();
                if (!hasActiveScene) ImGui::EndDisabled();

                ImGui::Separator();
                if (ImGui::MenuItem("Open...", keyHint(EditorAction::OpenProject).c_str())) openOpenProjectDialog = true;
                if (ImGui::BeginMenu("Open Recent", !prefs.m_RecentProjects.empty()))
                {
                    for (auto const& recent : prefs.m_RecentProjects)
                    {
                        std::error_code existsError;
                        if (ImGui::MenuItem(recent.string().c_str(), nullptr, false, fs::exists(recent, existsError))) openRecentPath = recent;
                    }
                    ImGui::Separator();
                    if (ImGui::MenuItem("Clear Recent")) prefs.m_RecentProjects.clear();
                    ImGui::EndMenu();
                }
                if (!hasProject) ImGui::BeginDisabled();
                if (ImGui::MenuItem("Open Scene...", keyHint(EditorAction::OpenScene).c_str())) openOpenSceneDialog = true;
                if (!hasProject) ImGui::EndDisabled();

                ImGui::Separator();
                if (ImGui::MenuItem("Preferences...", keyHint(EditorAction::Preferences).c_str())) openPrefsModal = true;

                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("View"))
            {
                // Grid spacing/target window size are project-level [View]
                // data (see SaveProject) -- nowhere for either to actually
                // persist to without an active project.
                if (!hasProject) ImGui::BeginDisabled();
                if (ImGui::MenuItem("Grid")) openGridModal = true;
                if (ImGui::MenuItem("Game Window")) openGameWindowModal = true;
                if (!hasProject) ImGui::EndDisabled();
                ImGui::Separator();
                if (ImGui::MenuItem("Reset View", keyHint(EditorAction::ResetView).c_str())) videoSys.GetRenderer().SetCamera(asge::video::Camera{});
                if (ImGui::MenuItem("Frame Selected", keyHint(EditorAction::FrameSelected).c_str(), false, selectedEntity != asge::ecs::Entity::Null())) frameSelected();
                if (ImGui::MenuItem("Zoom In", keyHint(EditorAction::ZoomIn).c_str())) zoomCameraAt(kZoomStep, viewportCenter());
                if (ImGui::MenuItem("Zoom Out", keyHint(EditorAction::ZoomOut).c_str())) zoomCameraAt(1.0f / kZoomStep, viewportCenter());
                if (ImGui::MenuItem("Bottom Panel", keyHint(EditorAction::ToggleBottomPanel).c_str(), !GetBottomPanelLayout().m_Minimized))
                {
                    auto layout = GetBottomPanelLayout();
                    layout.m_Minimized = !layout.m_Minimized;
                    SetBottomPanelLayout(layout);
                }
                ImGui::Separator();
                // Rename/Delete only raise flags: their modals are opened and drawn at top level below.
                if (ImGui::BeginMenu("Scene", hasActiveScene))
                {
                    auto& activeScene = currentProject->m_Scenes[currentProject->m_ActiveSceneIndex];
                    ImGui::TextDisabled("%zu entities", sceneManager.ActiveEntities().size());
                    if (ImGui::MenuItem("Rename Scene...")) openRenameSceneModal = true;
                    if (ImGui::BeginMenu("Kind"))
                    {
                        for (auto const kind : { SceneKind::Screen, SceneKind::Overlay, SceneKind::Layer })
                        {
                            bool const keepsMain = kind == SceneKind::Screen || !activeScene.m_IsMain; // the main scene stays a screen
                            if (!ImGui::MenuItem(SceneKindName(kind), SceneKindHint(kind), activeScene.m_Kind == kind, keepsMain)) continue;
                            activeScene.m_Kind = kind;
                            saveProjectNow();
                            SyncCppProject(*currentProject, vfs);
                        }
                        ImGui::EndMenu();
                    }
                    if (ImGui::MenuItem("Set Main Scene", nullptr, activeScene.m_IsMain, !activeScene.m_IsMain && activeScene.m_Kind == SceneKind::Screen))
                    {
                        for (auto& scene : currentProject->m_Scenes) scene.m_IsMain = false;
                        activeScene.m_IsMain = true;
                    }
                    if (ImGui::MenuItem("Delete Scene...")) openDeleteSceneModal = true;

                    // The layers this screen shows: attaching one previews it here (read-only) and has the C++ project add it to the screen.
                    if (ImGui::BeginMenu("Layers", activeScene.m_Kind == SceneKind::Screen))
                    {
                        bool anyLayer = false;
                        for (auto& scene : currentProject->m_Scenes)
                        {
                            if (scene.m_Kind != SceneKind::Layer) continue;
                            anyLayer = true;

                            auto const attached = std::find(activeScene.m_Layers.begin(), activeScene.m_Layers.end(), scene.m_Name);
                            bool const isAttached = attached != activeScene.m_Layers.end();
                            if (!ImGui::MenuItem(scene.m_Name.c_str(), nullptr, isAttached)) continue;

                            if (isAttached)
                            {
                                sceneManager.UnloadAdditiveScene(scene.m_Path.string());
                                scene.m_Additive = false;
                                activeScene.m_Layers.erase(attached);
                            }
                            else
                            {
                                activeScene.m_Layers.push_back(scene.m_Name);
                                scene.m_Additive = LoadAdditiveScene(scene, sceneManager, assets, videoSys.GetRenderer());
                            }
                            saveProjectNow();
                            SyncCppProject(*currentProject, vfs);
                        }
                        if (!anyLayer) ImGui::TextDisabled("No layer scenes yet (set a scene's Kind to Layer)");
                        ImGui::EndMenu();
                    }
                    ImGui::EndMenu();
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Designer"))
            {
                if (ImGui::BeginMenu("Quest"))
                {
                    if (ImGui::MenuItem("New Quest Set...", keyHint(EditorAction::NewQuestSet).c_str())) AskNewQuestSet(window);
                    if (ImGui::MenuItem("Open Quest Set...", keyHint(EditorAction::OpenQuestSet).c_str())) AskOpenQuestSet(window);
                    if (ImGui::MenuItem("Save All", nullptr, false, HasQuestSet())) SaveAllQuests();
                    ImGui::Separator();
                    if (ImGui::MenuItem("Quest Editor", keyHint(EditorAction::OpenQuestEditor).c_str(), showQuestEditor, HasQuestSet())) showQuestEditor = !showQuestEditor;

                    // The game loads this set at startup; the generated C++ project registers its quest types first
                    auto const virtualSet = HasQuestSet() ? vfs.ToVirtualPath(QuestSetPath()) : asge::Result<std::string>::Err(std::make_error_code(std::errc::no_such_file_or_directory));
                    bool const isProjectSet = currentProject && virtualSet && currentProject->m_QuestSet == virtualSet.Value();
                    if (ImGui::MenuItem("Use as Project Quest Set", nullptr, isProjectSet, currentProject && virtualSet))
                    {
                        currentProject->m_QuestSet = isProjectSet ? std::string{} : virtualSet.Value();
                        saveProjectNow();
                        SyncCppProject(*currentProject, vfs);
                    }
                    ImGui::EndMenu();
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("C++ Project"))
            {
                if (!hasProject || cppLinked) ImGui::BeginDisabled();
                if (ImGui::MenuItem("New C++ Project...")) openCppProjectModal = true;
                if (!hasProject || cppLinked) ImGui::EndDisabled();

                if (!cppLinked) ImGui::BeginDisabled();
                if (ImGui::MenuItem("Update C++ Project")) SyncCppProject(*currentProject, vfs);
                if (ImGui::MenuItem("Delete C++ Project...") ) openDeleteCppModal = true;
                if (ImGui::MenuItem("Open in VSCode"))
                {
                    auto const folder = currentProject->m_FilePath.parent_path();
                    if (!OpenInVSCode(folder)) LOG_ERROR("Could not open VSCode (is `code` on the PATH?) for ", folder.string());
                }
                ImGui::Separator();
                if (ImGui::BeginMenu("Toolchain"))
                {
                    auto const selectToolchain = [&](std::string const& inId)
                    {
                        if (inId == cppToolchainId) return;
                        if (std::filesystem::exists(CppBuildDir(currentProject->m_FilePath)))
                        {
                            pendingToolchainId = inId;
                            openToolchainModal = true;
                        }
                        else setToolchain(inId);
                    };

                    if (ImGui::MenuItem("Default (CMake decides)", nullptr, cppToolchainId.empty())) selectToolchain("");
                    for (auto const& toolchain : toolchains)
                    {
                        if (!toolchain.m_Usable) ImGui::BeginDisabled();
                        if (ImGui::MenuItem(toolchain.m_Name.c_str(), nullptr, toolchain.m_Id == cppToolchainId)) selectToolchain(toolchain.m_Id);
                        if (!toolchain.m_Usable)
                        {
                            ImGui::EndDisabled();
                            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", toolchain.m_Reason.c_str());
                        }
                    }
                    bool const scanning = toolchainScan.valid();
                    if (scanning) ImGui::TextDisabled("Scanning...");
                    ImGui::Separator();
                    if (scanning) ImGui::BeginDisabled();
                    if (ImGui::MenuItem("Rescan")) toolchainScan = std::async(std::launch::async, ScanToolchains);
                    if (scanning) ImGui::EndDisabled();
                    ImGui::EndMenu();
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Build Output", keyHint(EditorAction::ToggleBuildOutput).c_str(), showBuildOutput)) showBuildOutput = !showBuildOutput;
                auto const cppState = cppBuild.GetState();
                if (cppState != CppBuild::State::Idle) ImGui::BeginDisabled();
                if (ImGui::MenuItem("Compile", keyHint(EditorAction::Compile).c_str())) pendingCppAction = CppAction::Compile;
                if (ImGui::MenuItem("Run", keyHint(EditorAction::Run).c_str())) pendingCppAction = CppAction::Run;
                if (ImGui::MenuItem("Compile and Run", keyHint(EditorAction::CompileAndRun).c_str())) pendingCppAction = CppAction::CompileAndRun;
                if (cppState != CppBuild::State::Idle) ImGui::EndDisabled();
                if (cppState != CppBuild::State::Idle)
                {
                    ImGui::TextDisabled(cppState == CppBuild::State::Building ? "Building..." : "Running...");
                }
                if (!cppLinked) ImGui::EndDisabled();
                ImGui::EndMenu();
            }
            ImGui::EndMainMenuBar();
        }

        if (!openRecentPath.empty())
        {
            // Same path as File > Open...: handled when the result is drained next frame.
            std::lock_guard const lock(openProjectDialogResult.m_Mutex);
            openProjectDialogResult.m_Ready = true;
            openProjectDialogResult.m_Accepted = true;
            openProjectDialogResult.m_Path = openRecentPath.string();
        }

        if (pendingCppAction != CppAction::None)
        {
            auto const action = std::exchange(pendingCppAction, CppAction::None);
            if (cppLinked && cppBuild.GetState() == CppBuild::State::Idle)
            {
                ClearBuildOutput();
                showBuildOutput = true;
                if (action == CppAction::Compile) cppBuild.Compile(currentProject->m_FilePath, chosenConfigureArgs());
                else if (action == CppAction::Run) cppBuild.Run(currentProject->m_FilePath);
                else if (action == CppAction::CompileAndRun) cppBuild.CompileAndRun(currentProject->m_FilePath, chosenConfigureArgs());
            }
        }

        // OpenPopup deferred to here (same ID-stack depth BeginPopupModal
        // itself is called at) rather than issued from inside a menu above
        // -- calling it from inside BeginMenu/EndMenu hashes to a different
        // ID and the popup silently never opens, same gotcha the native
        // dialogs below avoid via their own openXDialog bools.
        if (openRenameSceneModal)
        {
            std::snprintf(sceneNameBuf, sizeof(sceneNameBuf), "%s",
                currentProject->m_Scenes[currentProject->m_ActiveSceneIndex].m_Name.c_str());
            ImGui::OpenPopup("Rename Scene");
        }
        if (openDeleteSceneModal) ImGui::OpenPopup("Delete Scene?");
        if (openGridModal)
        {
            draftGridSpacing = gridSpacing;
            ImGui::OpenPopup("Grid Settings");
        }
        if (openGameWindowModal)
        {
            draftTargetWidth = targetGameWidth;
            draftTargetHeight = targetGameHeight;
            draftTargetFps = targetGameFps;
            ImGui::OpenPopup("Game Window Settings");
        }
        if (openCppProjectModal) ImGui::OpenPopup("New C++ Project");
        if (openPrefsModal)
        {
            draftPrefs = prefs;
            rebindAction = -1;
            ImGui::OpenPopup("Preferences");
        }
        if (openDeleteCppModal && cppBuild.GetState() == CppBuild::State::Idle)
        {
            deleteCppError.clear();
            ImGui::OpenPopup("Delete C++ Project");
        }
        if (openToolchainModal)
        {
            toolchainSwitchError.clear();
            ImGui::OpenPopup("Switch Toolchain");
            openToolchainModal = false;
        }
        if (openCreateProjectModal)
        {
            createProjectNameBuf[0] = '\0';
            createProjectFolder.clear();
            createProjectGrid = gridSpacing;
            createProjectWidth = targetGameWidth;
            createProjectHeight = targetGameHeight;
            createProjectFps = targetGameFps;
            ImGui::OpenPopup("Create a Project");
        }
        if (openCreateSceneModal && currentProject)
        {
            createSceneNameBuf[0] = '\0';
            createSceneKind = SceneKind::Screen;
            createScenePlaceholder = "Scene #" + std::to_string(currentProject->m_Scenes.size());
            ImGui::OpenPopup("Create a Scene");
        }

        if (ImGui::BeginPopupModal("Grid Settings", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::DragFloat("Grid Spacing", &draftGridSpacing, 1.0f, 5.0f, 500.0f);
            if (ImGui::Button("Close")) ImGui::CloseCurrentPopup(); // discards the draft
            ImGui::SameLine();
            if (ImGui::Button("Apply"))
            {
                gridSpacing = draftGridSpacing;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        if (ImGui::BeginPopupModal("Game Window Settings", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::DragInt("Target Width", &draftTargetWidth, 1.0f, 64, 7680);
            ImGui::DragInt("Target Height", &draftTargetHeight, 1.0f, 64, 4320);
            ImGui::DragInt("Target FPS", &draftTargetFps, 1.0f, 1, 1000);
            if (ImGui::Button("Close")) ImGui::CloseCurrentPopup(); // discards the draft
            ImGui::SameLine();
            if (ImGui::Button("Apply"))
            {
                targetGameWidth = draftTargetWidth;
                targetGameHeight = draftTargetHeight;
                targetGameFps = draftTargetFps;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        if (ImGui::BeginPopupModal("Create a Project", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::InputTextWithHint(
                "Project Name", "New Project", createProjectNameBuf, sizeof(createProjectNameBuf));
            ImGui::Text(
                "Folder: %s", createProjectFolder.empty() ? "(none)" : createProjectFolder.string().c_str());
            ImGui::SameLine();
            if (ImGui::Button("Browse...")) openCreateProjectFolderDialog = true;
            ImGui::DragFloat("Grid Size", &createProjectGrid, 1.0f, 5.0f, 500.0f);
            static constexpr struct { char const* name; int w, h; } kResolutions[] = {
                {"1280 x 720 (HD)", 1280, 720}, {"1600 x 900", 1600, 900}, {"1920 x 1080 (Full HD)", 1920, 1080},
                {"2560 x 1440 (QHD)", 2560, 1440}, {"3840 x 2160 (4K)", 3840, 2160}, {"640 x 360", 640, 360},
                {"800 x 600", 800, 600}, {"1024 x 768", 1024, 768}};
            char const* resolutionPreview = "Custom";
            for (auto const& r : kResolutions)
                if (r.w == createProjectWidth && r.h == createProjectHeight) resolutionPreview = r.name;
            if (ImGui::BeginCombo("Resolution", resolutionPreview))
            {
                for (auto const& r : kResolutions)
                    if (ImGui::Selectable(r.name, r.w == createProjectWidth && r.h == createProjectHeight))
                    {
                        createProjectWidth = r.w;
                        createProjectHeight = r.h;
                    }
                ImGui::EndCombo();
            }
            ImGui::DragInt("Game Window Width", &createProjectWidth, 1.0f, 64, 7680);
            ImGui::DragInt("Game Window Height", &createProjectHeight, 1.0f, 64, 4320);
            ImGui::DragInt("Target FPS", &createProjectFps, 1.0f, 1, 1000);

            bool const canCreate = !createProjectFolder.empty();
            if (!canCreate) ImGui::BeginDisabled();
            if (ImGui::Button("Create"))
            {
                std::string const name =
                    createProjectNameBuf[0] != '\0' ? std::string(createProjectNameBuf) : std::string("New Project");

                // Save whatever project is currently open first -- its
                // dirty scene (there can be at most one, the active one)
                // plus the project file itself.
                if (currentProject)
                {
                    if (currentProject->m_ActiveSceneIndex >= 0)
                    {
                        auto& active = currentProject->m_Scenes[currentProject->m_ActiveSceneIndex];
                        if (active.m_Dirty)
                        {
                            auto const r = SaveSceneWithGroups( sceneManager, active.m_Path );
                            if (r) active.m_Dirty = false; else r.LogError();
                        }
                    }
                    auto const r = SaveProject(
                        vfs, sceneManager.GetRegistry(), *currentProject, gridSpacing, targetGameWidth, targetGameHeight, targetGameFps);
                    if (!r) r.LogError();
                }

                // Clear out the entire editor.
                sceneManager.UnloadScene();
                sceneManager.ClearCache();
                    ClearAllGroups();
                auto const mountsCopy = vfs.ListMounts();
                for (auto const& mount : mountsCopy)
                {
                    if (auto r = vfs.Unmount(mount.m_VirtualRoot, mount.m_RealDirectory.string()); !r) r.LogError();
                }
                ClearKnownAssets();
                selectedEntity = asge::ecs::Entity::Null();
                selectedAsset = AssetPick{};
                ResetEntityDisplayIds();

                gridSpacing = createProjectGrid;
                targetGameWidth = createProjectWidth;
                targetGameHeight = createProjectHeight;
                targetGameFps = createProjectFps;

                Project newProject;
                newProject.m_FilePath = createProjectFolder / (name + ".asgeproject");
                currentProject = std::move(newProject);

                // Every fresh project starts with one scene, not none.
                CreateSceneInProject(*currentProject, "Empty Scene", sceneManager);
                selectedEntity = asge::ecs::Entity::Null();
                ResetEntityDisplayIds();

                auto const saveResult = SaveProject(
                    vfs, sceneManager.GetRegistry(), *currentProject, gridSpacing, targetGameWidth, targetGameHeight, targetGameFps);
                if (!saveResult) saveResult.LogError();
                else LOG_INFO("Project created at ", currentProject->m_FilePath.string());
                PushRecentProject(prefs, currentProject->m_FilePath);
                saveEditorPrefsNow();
                UpdateWindowTitle(window, &*currentProject);

                ImGui::CloseCurrentPopup();
            }
            if (!canCreate) ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        if (ImGui::BeginPopupModal("Delete C++ Project", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            if (currentProject)
            {
                ImGui::TextUnformatted("This permanently deletes the C++ project folder, including the state code you wrote:");
                ImGui::TextUnformatted(CppProjectDir(currentProject->m_FilePath).string().c_str());
                ImGui::TextUnformatted("Scenes, assets and the ASGE project are not touched. This cannot be undone.");
            }
            if (!deleteCppError.empty()) ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", deleteCppError.c_str());

            bool const busy = cppBuild.GetState() != CppBuild::State::Idle;
            if (busy) ImGui::BeginDisabled();
            if (ImGui::Button("Delete") && currentProject)
            {
                auto const result = DeleteCppProject(currentProject->m_FilePath);
                if (result)
                {
                    LOG_INFO("C++ project deleted: ", CppProjectDir(currentProject->m_FilePath).string());
                    ImGui::CloseCurrentPopup();
                }
                else
                {
                    deleteCppError = "Could not delete it: " + result.Code().message() + ". Close VS Code or anything else using it and try again.";
                    LOG_ERROR(deleteCppError);
                }
            }
            if (busy) ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        if (ImGui::BeginPopupModal("Switch Toolchain", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted("CMake cannot reuse a build folder made with another toolchain.");
            ImGui::TextUnformatted("Switching deletes code/build; the next Compile rebuilds it from scratch.");
            if (!toolchainSwitchError.empty())
            {
                ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", toolchainSwitchError.c_str());
            }
            bool const busy = cppBuild.GetState() != CppBuild::State::Idle;
            if (busy) ImGui::BeginDisabled();
            if (ImGui::Button("Switch") && currentProject && pendingToolchainId)
            {
                std::error_code removeError;
                std::filesystem::remove_all(CppBuildDir(currentProject->m_FilePath), removeError);
                if (removeError)
                {
                    toolchainSwitchError = "Could not delete code/build: " + removeError.message()
                        + ". Close VS Code or anything else using it and try again.";
                    LOG_ERROR(toolchainSwitchError);
                }
                else
                {
                    setToolchain(*pendingToolchainId);
                    pendingToolchainId.reset();
                    ImGui::CloseCurrentPopup();
                }
            }
            if (busy) ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel"))
            {
                pendingToolchainId.reset();
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        if (ImGui::BeginPopupModal("Preferences", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::SeparatorText("Appearance");
            ImGui::SliderFloat("UI Scale", &draftPrefs.m_UiScale, 0.5f, 3.0f, "%.2f");
            int theme = static_cast<int>(draftPrefs.m_Theme);
            if (ImGui::Combo("Theme", &theme, "Dark\0Light\0Classic\0")) draftPrefs.m_Theme = static_cast<EditorTheme>(theme);

            ImGui::SeparatorText("Editor");
            ImGui::InputInt("Autosave (seconds)", &draftPrefs.m_AutosaveSeconds);
            draftPrefs.m_AutosaveSeconds = std::max(5, draftPrefs.m_AutosaveSeconds);
            ImGui::Text("Toolchain: %s", prefs.m_Toolchain.empty() ? "Default (CMake decides)" : prefs.m_Toolchain.c_str());
            ImGui::TextDisabled("Change it from C++ Project > Toolchain.");

            ImGui::SeparatorText("Keybindings");
            if (ImGui::BeginTable("##keys", 2, ImGuiTableFlags_SizingFixedFit))
            {
                for (std::size_t i = 0; i < kEditorActionCount; ++i)
                {
                    ImGui::PushID(static_cast<int>(i));
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(EditorActionName(static_cast<EditorAction>(i)));
                    ImGui::TableNextColumn();
                    auto const& binding = draftPrefs.m_Keys[i];
                    std::string const label = rebindAction == static_cast<int>(i) ? std::string("Press a key (Esc cancels)...")
                        : binding.m_Key == SDLK_UNKNOWN ? std::string("Unbound") : FormatKeyBinding(binding);
                    if (ImGui::Button((label + "###bind").c_str(), ImVec2(220.0f * prefs.m_UiScale, 0.0f))) rebindAction = static_cast<int>(i);
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Clear")) draftPrefs.m_Keys[i] = KeyBinding{};
                    for (std::size_t j = 0; j < kEditorActionCount; ++j)
                    {
                        if (j != i && binding.m_Key != SDLK_UNKNOWN && draftPrefs.m_Keys[j].m_Key == binding.m_Key
                            && draftPrefs.m_Keys[j].m_Mods == binding.m_Mods)
                        {
                            ImGui::SameLine();
                            ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "same as %s", EditorActionName(static_cast<EditorAction>(j)));
                            break;
                        }
                    }
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            if (ImGui::Button("Default Keybindings")) draftPrefs.m_Keys = EditorPrefs{}.m_Keys;

            ImGui::SeparatorText("Layout");
            if (ImGui::Button("Reset Layout"))
            {
                // Applied right away, not on Apply: it's an action, not a setting.
                prefs.m_Dock = DockLayout{};
                SetBottomPanelLayout(BottomPanelLayout{});
            }

            ImGui::Separator();
            if (ImGui::Button("Apply"))
            {
                prefs.m_UiScale = draftPrefs.m_UiScale;
                prefs.m_Theme = draftPrefs.m_Theme;
                prefs.m_AutosaveSeconds = draftPrefs.m_AutosaveSeconds;
                prefs.m_Keys = draftPrefs.m_Keys;
                ApplyEditorStyle(prefs);
                saveEditorPrefsNow();
                rebindAction = -1;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            // Esc cancels a pending rebind first, and leaves a text field or open combo to ImGui
            bool escaped = ImGui::IsKeyPressed(ImGuiKey_Escape, false) && ImGui::IsWindowFocused()
                && !ImGui::GetIO().WantTextInput;
            if (escaped && rebindAction >= 0)
            {
                rebindAction = -1;
                escaped = false;
            }
            if (ImGui::Button("Cancel") || escaped)
            {
                rebindAction = -1;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        if (ImGui::BeginPopupModal("New C++ Project", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::TextUnformatted("Writes a CMake project into the project's code/ folder.");
            ImGui::InputText("ASGE Folder", cppAsgeFolderBuf, sizeof(cppAsgeFolderBuf));
            ImGui::SameLine();
            if (ImGui::Button("Browse...")) openCppAsgeFolderDialog = true;

            bool const canCreate = currentProject && cppAsgeFolderBuf[0] != '\0';
            if (!canCreate) ImGui::BeginDisabled();
            if (ImGui::Button("Create"))
            {
                auto const result = CreateCppProject(CppInputFor(*currentProject, vfs), fs::path(cppAsgeFolderBuf));
                if (result) LOG_INFO("C++ project created: ", CppProjectDir(currentProject->m_FilePath).string());
                else result.LogError();
                ImGui::CloseCurrentPopup();
            }
            if (!canCreate) ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        if (ImGui::BeginPopupModal("Create a Scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            if (currentProject)
            {
                ImGui::InputTextWithHint(
                    "Scene Name", createScenePlaceholder.c_str(), createSceneNameBuf, sizeof(createSceneNameBuf));
                ImGui::SeparatorText("Kind");
                for (auto const kind : { SceneKind::Screen, SceneKind::Overlay, SceneKind::Layer })
                {
                    if (ImGui::RadioButton(SceneKindName(kind), createSceneKind == kind)) createSceneKind = kind;
                    ImGui::SameLine();
                    ImGui::TextDisabled("%s", SceneKindHint(kind));
                }
                if (ImGui::Button("Create"))
                {
                    std::string const name =
                        createSceneNameBuf[0] != '\0' ? std::string(createSceneNameBuf) : createScenePlaceholder;
                    CreateSceneInProject(*currentProject, name, sceneManager, createSceneKind);
                    SyncCppProject(*currentProject, vfs);
                    selectedEntity = asge::ecs::Entity::Null();
                    ResetEntityDisplayIds();
                    ImGui::CloseCurrentPopup();
                }
                ImGui::SameLine();
            }
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }

        if (openCppAsgeFolderDialog)
        {
            SDL_ShowOpenFolderDialog(OnFileDialogResult, &cppAsgeFolderDialogResult, window, nullptr, false);
        }
        if (openCreateProjectFolderDialog)
        {
            SDL_ShowOpenFolderDialog(OnFileDialogResult, &createProjectFolderDialogResult, window, nullptr, false);
        }
        if (openSaveProjectAsDialog)
        {
            auto const defaultLocation = currentProject
                ? DialogDefaultLocation(currentProject->m_FilePath.parent_path()) : std::string{};
            SDL_ShowSaveFileDialog(
                OnFileDialogResult, &saveProjectAsDialogResult, window,
                kProjectFileFilters, 1, defaultLocation.empty() ? nullptr : defaultLocation.c_str());
        }
        if (openOpenProjectDialog)
        {
            SDL_ShowOpenFileDialog(
                OnFileDialogResult, &openProjectDialogResult, window, kProjectFileFilters, 1, nullptr, false);
        }
        if (openOpenSceneDialog)
        {
            auto const defaultLocation = currentProject
                ? DialogDefaultLocation(currentProject->m_FilePath.parent_path()) : std::string{};
            SDL_ShowOpenFileDialog(
                OnFileDialogResult, &openSceneDialogResult, window,
                kSceneFileFilters, 1, defaultLocation.empty() ? nullptr : defaultLocation.c_str(), false);
        }

        // Recomputed fresh here (not reusing the frame-start hasProject/
        // hasActiveScene above) -- Create a Project's own "Create" button
        // (and Open.../Open Scene's drain blocks) can replace currentProject
        // entirely earlier in this same frame, and the frame-start flags
        // would then be stale (computed against the OLD project) for
        // everything drawn after that point, the scene modals included. Reusing a
        // stale one here once indexed m_Scenes with a leftover valid-
        // looking index into a NEW, still-empty project -- a real vector-
        // subscript-out-of-range crash this same fix already went in for
        // the Project/Scene HUD below; shared by both, and by every panel
        // drawn after this point that gates a button on project/scene
        // existence (Create Entity, Load Asset..., Add mount).
        bool const freshHasProject = currentProject.has_value();
        bool const freshHasActiveScene = currentProject
            && currentProject->m_ActiveSceneIndex >= 0
            && currentProject->m_ActiveSceneIndex < static_cast<int>( currentProject->m_Scenes.size() );

        // View > Scene's Rename and Delete modals. Opened from flags set in the
        // menu: an InputText inside a menu loses its commit when the menu
        // closes, and a popup opened from inside one closes with it.
        if ( ImGui::BeginPopupModal( "Rename Scene", nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
        {
            if ( !freshHasActiveScene )
            {
                ImGui::CloseCurrentPopup();
            }
            else
            {
                auto& active = currentProject->m_Scenes[currentProject->m_ActiveSceneIndex];
                if ( ImGui::IsWindowAppearing() ) ImGui::SetKeyboardFocusHere();
                bool const submitted = ImGui::InputText(
                    "Scene Name", sceneNameBuf, sizeof( sceneNameBuf ), ImGuiInputTextFlags_EnterReturnsTrue );
                if ( ImGui::Button( "Cancel" ) ) ImGui::CloseCurrentPopup();
                ImGui::SameLine();
                if ( ImGui::Button( "Rename" ) || submitted )
                {
                    std::string const newName = sceneNameBuf[0] != '\0' ? std::string( sceneNameBuf ) : active.m_Name;
                    bool const nameTaken = std::any_of(
                        currentProject->m_Scenes.begin(), currentProject->m_Scenes.end(),
                        [&]( ProjectScene const& inScene ) { return &inScene != &active && inScene.m_Name == newName; } );

                    if ( newName == active.m_Name )
                    {
                        ImGui::CloseCurrentPopup(); // nothing to rename
                    }
                    else if ( nameTaken )
                    {
                        LOG_ERROR( "\"", newName, "\" is already a scene in this project -- not renamed" ); // stays open to pick another
                    }
                    else
                    {
                        fs::path const newPath = active.m_Path.parent_path() / ( newName + ".asgescene" );
                        std::error_code ec;
                        fs::rename( active.m_Path, newPath, ec ); // an actual move, not FileIO::Copy -- no leftover old file
                        if ( ec )
                        {
                            LOG_ERROR( "Failed to rename scene file to \"", newPath.string(), "\": ", ec.message() );
                        }
                        else
                        {
                            std::error_code groupsEc;
                            fs::rename( GroupsFilePath( active.m_Path ), GroupsFilePath( newPath ), groupsEc ); // none yet is fine
                            for ( auto& screen : currentProject->m_Scenes ) // screens that show it keep showing it
                            {
                                std::replace( screen.m_Layers.begin(), screen.m_Layers.end(), active.m_Name, newName );
                            }
                            active.m_Name = newName;
                            active.m_Path = newPath;
                            RenameActiveSceneWithGroups( sceneManager, newPath.string() ); // keep SceneManager's own identity in sync
                            LOG_INFO( "Scene renamed to ", newPath.string() );
                            ImGui::CloseCurrentPopup();
                        }
                    }
                }
            }
            ImGui::EndPopup();
        }

        if ( ImGui::BeginPopupModal( "Delete Scene?", nullptr, ImGuiWindowFlags_AlwaysAutoResize ) )
        {
            if ( !freshHasActiveScene )
            {
                ImGui::CloseCurrentPopup();
            }
            else
            {
                auto& activeScene = currentProject->m_Scenes[currentProject->m_ActiveSceneIndex];
                ImGui::Text( "Delete \"%s\"?", activeScene.m_Name.c_str() );
                ImGui::TextUnformatted( "Its .asgescene file (and entity groups) are removed from disk. This cannot be undone." );
                if ( ImGui::Button( "Cancel" ) ) ImGui::CloseCurrentPopup();
                ImGui::SameLine();
                if ( ImGui::Button( "Delete" ) )
                {
                    fs::path const deletedPath = activeScene.m_Path;
                    std::error_code removeEc;
                    fs::remove( deletedPath, removeEc );
                    if ( removeEc )
                    {
                        // Keep the scene in the project rather than list a file we failed to remove.
                        LOG_ERROR( "Failed to delete scene file \"", deletedPath.string(), "\": ", removeEc.message() );
                    }
                    else
                    {
                        fs::remove( GroupsFilePath( deletedPath ), removeEc ); // none yet is fine

                        // The active scene is live in the Registry, not snapshotted, so UnloadScene is all it takes.
                        sceneManager.UnloadScene();
                        GroupsFor( deletedPath.string() ).clear();
                        int const deletedIndex = currentProject->m_ActiveSceneIndex;
                        for ( auto& screen : currentProject->m_Scenes ) // a deleted layer is no screen's layer any more
                        {
                            std::erase( screen.m_Layers, currentProject->m_Scenes[deletedIndex].m_Name );
                        }
                        currentProject->m_Scenes.erase( currentProject->m_Scenes.begin() + deletedIndex );
                        currentProject->m_ActiveSceneIndex = -1; // SwitchToScene must not try to save the deleted scene
                        selectedEntity = asge::ecs::Entity::Null();
                        ResetEntityDisplayIds();

                        if ( !currentProject->m_Scenes.empty() )
                        {
                            int const next = std::min( deletedIndex, static_cast<int>( currentProject->m_Scenes.size() ) - 1 );
                            SwitchToScene(
                                *currentProject, next, sceneManager, assets, videoSys.GetRenderer(), selectedEntity );
                        }

                        auto const saveResult = SaveProject(
                            vfs, sceneManager.GetRegistry(), *currentProject, gridSpacing, targetGameWidth, targetGameHeight, targetGameFps );
                        if ( !saveResult ) saveResult.LogError();
                        SyncCppProject( *currentProject, vfs );
                        LOG_INFO( "Scene deleted: ", deletedPath.string() );
                    }
                    ImGui::CloseCurrentPopup();
                }
            }
            ImGui::EndPopup();
        }

        // Four fixed HUDs, not regular panels -- no title bar/move/
        // collapse/close, repositioned every frame (ImGuiCond_Always, not
        // FirstUseEver) so none can be dragged away, hidden behind another
        // window, or lost the way a field inside a closable/collapsible
        // panel could be. Each is placed flush against the
        // previous one's own right edge (GetWindowPos/GetWindowSize read
        // right before each End()), and the whole row is anchored off
        // hudGroupWidth so the group as a whole sits centered over the
        // scene viewport (between the docked panels) rather than the first panel alone.
        float const hudGroupStartX = dockLayout.m_LeftWidth
            + ( ImGui::GetIO().DisplaySize.x - dockLayout.m_LeftWidth - dockLayout.m_RightWidth ) * 0.5f
            - hudGroupWidth * 0.5f;
        constexpr float kHudGap = 8.0f;

        // Project/Scene HUD -- prepended ahead of the mouse-position HUD.
        // Needs real input (the Scene combo), so unlike the two pure-
        // display HUDs after it, no NoInputs.

        ImVec2 projectHudPos, projectHudSize;
        {
            ImGuiWindowFlags const kProjectHudFlags =
                ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize
              | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav
              | ImGuiWindowFlags_NoMove;

            ImGui::SetNextWindowPos( ImVec2( hudGroupStartX, ImGui::GetFrameHeight() + 4.0f ), ImGuiCond_Always );
            ImGui::SetNextWindowBgAlpha( 0.55f );
            ImGui::Begin( "##ProjectHud", nullptr, kProjectHudFlags );

            if ( !currentProject )
            {
                ImGui::TextUnformatted( "Project: (none)" );
            }
            else
            {
                ImGui::Text( "Project: %s", currentProject->m_FilePath.stem().string().c_str() );
                ImGui::SameLine();

                std::string const currentSceneName = freshHasActiveScene
                    ? currentProject->m_Scenes[currentProject->m_ActiveSceneIndex].m_Name : std::string( "(none)" );
                ImGui::SetNextItemWidth( 150.0f );
                if ( ImGui::BeginCombo( "Scene", currentSceneName.c_str() ) )
                {
                    for ( std::size_t i = 0; i < currentProject->m_Scenes.size(); ++i )
                    {
                        bool const isSelected = static_cast<int>( i ) == currentProject->m_ActiveSceneIndex;
                        if ( ImGui::Selectable( currentProject->m_Scenes[i].m_Name.c_str(), isSelected ) && !isSelected )
                        {
                            SwitchToScene(
                                *currentProject, static_cast<int>( i ),
                                sceneManager, assets, videoSys.GetRenderer(), selectedEntity );
                        }
                    }
                    ImGui::EndCombo();
                }

                // A white-filled dot, shown only while the active scene has
                // unsaved edits.
                if ( freshHasActiveScene && currentProject->m_Scenes[currentProject->m_ActiveSceneIndex].m_Dirty )
                {
                    ImGui::SameLine();
                    float const radius = 5.0f;
                    ImVec2 const cursor = ImGui::GetCursorScreenPos();
                    ImGui::GetWindowDrawList()->AddCircleFilled(
                        ImVec2( cursor.x + radius, cursor.y + ImGui::GetTextLineHeight() * 0.5f ),
                        radius, IM_COL32( 255, 255, 255, 255 ) );
                    ImGui::Dummy( ImVec2( radius * 2.0f + 4.0f, ImGui::GetTextLineHeight() ) );
                }
            }

            projectHudPos = ImGui::GetWindowPos();
            projectHudSize = ImGui::GetWindowSize();
            ImGui::End();
        }

        ImVec2 mouseHudPos, mouseHudSize;
        {
            ImGuiWindowFlags const kMouseHudFlags =
                ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize
              | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav
              | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs;

            ImGui::SetNextWindowPos(
                ImVec2( projectHudPos.x + projectHudSize.x + kHudGap, projectHudPos.y ), ImGuiCond_Always );
            ImGui::SetNextWindowBgAlpha( 0.55f );
            ImGui::Begin( "##MouseHud", nullptr, kMouseHudFlags );

            // Screen (window-relative pixels, what mouse events report) and
            // world (via the same ScreenToWorld the viewport picking/gizmo
            // code already uses) -- both, since which one's useful depends
            // on whether you're placing something by eye or matching a
            // Transform's own numbers in the Inspector.
            ImVec2 const mouseScreen = ImGui::GetIO().MousePos;
            auto const mouseWorld = asge::video::ScreenToWorld(
                videoSys.GetRenderer().GetCamera(), videoSys.GetRenderer().GetViewport(),
                asge::math::Float2{ mouseScreen.x, mouseScreen.y } );
            ImGui::Text( "Mouse: screen (%.0f, %.0f)  world (%.1f, %.1f)",
                mouseScreen.x, mouseScreen.y, mouseWorld.x(), mouseWorld.y() );

            mouseHudPos = ImGui::GetWindowPos();
            mouseHudSize = ImGui::GetWindowSize();
            ImGui::End();
        }
        ImVec2 viewHudPos, viewHudSize;
        {
            ImGuiWindowFlags const kViewHudFlags =
                ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize
              | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav
              | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs;

            ImGui::SetNextWindowPos(
                ImVec2( mouseHudPos.x + mouseHudSize.x + kHudGap, mouseHudPos.y ), ImGuiCond_Always );
            ImGui::SetNextWindowBgAlpha( 0.55f );
            ImGui::Begin( "##ViewSettingsHud", nullptr, kViewHudFlags );

            ImGui::Text( "Grid: %.0f", gridSpacing );
            ImGui::SameLine();
            ImGui::Text( "Game Window: %dx%d @ %d FPS", targetGameWidth, targetGameHeight, targetGameFps );

            viewHudPos = ImGui::GetWindowPos();
            viewHudSize = ImGui::GetWindowSize();
            ImGui::End();
        }
        {
            // Its own panel rather than living inside ##ViewSettingsHud --
            // a real button, so (unlike the pure-display HUDs either side
            // of it) this one can't be NoInputs.
            ImGuiWindowFlags const kRestoreViewFlags =
                ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize
              | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav
              | ImGuiWindowFlags_NoMove;

            ImGui::SetNextWindowPos(
                ImVec2( viewHudPos.x + viewHudSize.x + kHudGap, viewHudPos.y ), ImGuiCond_Always );
            ImGui::SetNextWindowBgAlpha( 0.55f );
            // NoDecoration drops the title bar/resize grip/scrollbar but not
            // ImGui's own window border, which is a separate style var --
            // pushed to 0 here (just this one window) since it'd otherwise
            // outline the button in a thin rect that reads as a second,
            // redundant border around it.
            ImGui::PushStyleVar( ImGuiStyleVar_WindowBorderSize, 0.0f );
            ImGui::Begin( "##RestoreViewHud", nullptr, kRestoreViewFlags );

            // Reset pan/zoom back to Camera's own defaults (origin, 1x) --
            // the one way back to a known view once middle-drag/scroll has
            // wandered off, short of eyeballing values back by hand.
            if (ImGui::Button("Restore View")) videoSys.GetRenderer().SetCamera(asge::video::Camera{});

            ImVec2 const restoreViewPos = ImGui::GetWindowPos();
            ImVec2 const restoreViewSize = ImGui::GetWindowSize();
            ImGui::End();
            ImGui::PopStyleVar();

            // Feeds next frame's hudGroupStartX -- see its own comment above.
            hudGroupWidth = ( restoreViewPos.x + restoreViewSize.x ) - hudGroupStartX;
        }

        // Phase 3: entity list panel drives the same selection state as
        // viewport picking (Phase 2) -- one selection state, two input paths.
        auto entityListResult = DrawEntityListPanel(
            sceneManager.GetRegistry(), selectedEntity, freshHasProject,
            GroupsFor(sceneManager.CurrentScenePath().value_or(std::string{})), dockLayout,
            keyAction == EditorAction::CreateGroup, keyAction == EditorAction::CollapseAll,
            CollectAdditiveEntities(sceneManager, currentProject ? &*currentProject : nullptr));
        // Entity shortcuts become the same result the panel's buttons and context menu report.
        bool const hasSelection = selectedEntity != asge::ecs::Entity::Null();
        auto const keyHierarchyAction = [&]( HierarchyAction inAction )
        {
            if (!hasSelection || entityListResult.m_Action != HierarchyAction::None) return;
            entityListResult.m_Action = inAction;
            entityListResult.m_Target = selectedEntity;
        };
        switch (keyAction.value_or(EditorAction::Count))
        {
            case EditorAction::CreateEntity:    entityListResult.m_CreateClicked |= freshHasProject; break;
            case EditorAction::CreateUIElement: entityListResult.m_CreateUIElementClicked |= freshHasProject; break;
            case EditorAction::CreatePath:      entityListResult.m_CreatePathClicked |= freshHasProject; break;
            case EditorAction::NewChild:        keyHierarchyAction(HierarchyAction::NewChild); break;
            case EditorAction::DeleteEntity:    keyHierarchyAction(HierarchyAction::Remove); break;
            case EditorAction::DetachEntity:    keyHierarchyAction(HierarchyAction::Detach); break;
            default: break;
        }
        if (entityListResult.m_GroupsChanged) MarkActiveSceneDirty(currentProject);
        if (entityListResult.m_CreateClicked)
        {
            // Phase 5: "Create entity" goes through the same Registry::
            // CreateEntity() + AddComponent() gameplay code uses -- no
            // separate editor-only construction API. A bare Transform is
            // the minimum needed for the new entity to be visible/pickable
            // here; SceneId tags it into the active scene so Save doesn't
            // silently drop it (see DuplicateEntity's own comment).
            auto created = sceneManager.GetRegistry().CreateEntity();
            if (created)
            {
                sceneManager.GetRegistry().AddComponent<Transform>(created.Value(), Transform{});
                if (auto const& path = sceneManager.CurrentScenePath())
                {
                    sceneManager.GetRegistry().AddComponent<asge::game::scene::SceneId>(
                        created.Value(), asge::game::scene::SceneId{*path});
                }
                selectedEntity = created.Value();
                MarkActiveSceneDirty(currentProject);
            }
            else created.LogError();
        }

        if (entityListResult.m_CreatePathClicked)
        {
            // A route entity: a Transform plus a Path whose waypoint 0 sits
            // on the entity's own origin, with a second point so the spline
            // exists straight away. Followers are dragged under it later.
            auto created = sceneManager.GetRegistry().CreateEntity();
            if (created)
            {
                auto& registry = sceneManager.GetRegistry();
                registry.AddComponent<Transform>(created.Value(), Transform{});
                registry.AddComponent<asge::game::components::Name>(created.Value(), asge::game::components::Name{"Path"});
                Path path;
                path.m_Waypoints = { asge::math::Float2{0.0f, 0.0f}, asge::math::Float2{100.0f, 0.0f} };
                RebuildPath(path);
                registry.AddComponent<Path>(created.Value(), path);
                if (auto const& scenePath = sceneManager.CurrentScenePath())
                {
                    registry.AddComponent<asge::game::scene::SceneId>(
                        created.Value(), asge::game::scene::SceneId{*scenePath});
                }
                selectedEntity = created.Value();
                MarkActiveSceneDirty(currentProject);
            }
            else created.LogError();
        }

        // Phase 16: Create UI Element -- Type Selection -> Creation, with a
        // Back button on the latter returning to the former. Every OpenPopup
        // call below sits at this same top-level ID-stack depth (never
        // issued from inside another popup's own Begin/EndPopupModal block)
        // -- see the Grid/Game Window modals' own comment above for what
        // silently breaks otherwise; a Back/Cancel-triggered reopen is
        // consumed on the following frame instead; same one-frame lag as
        // hudGroupWidth above, imperceptible here too.
        auto const resetUICreateDraft = [&](UIElementType inType) noexcept
        {
            uiCreateType = inType;
            uiCreateNameBuf[0] = '\0';
            uiCreatePos[0] = uiCreatePos[1] = 0.0f;
            uiCreateSize[0] = DefaultUISize(inType).x();
            uiCreateSize[1] = DefaultUISize(inType).y();
            uiCreateAutoSize = true;
            uiCreateScreenSpace = true;
            uiCreateEnabled = true;
            uiCreateTextBuf[0] = '\0';
            uiCreateFontPath.clear();
            uiCreateFontPixelHeight = asge::game::ui::consts::kFontPixelHeight;
            uiCreateAlign = static_cast<int>(asge::str::TextAlign::Left);
            uiCreateVAlign = static_cast<int>(asge::game::components::VerticalAlign::Center);
            FloatFromColor(asge::game::ui::consts::kDefaultColor, uiCreateTextColor);
            FloatFromColor(asge::game::ui::consts::kStateColor.m_Color, uiCreateButtonColor);
            FloatFromColor(asge::game::ui::consts::kStateColor.m_HoverColor, uiCreateButtonHoverColor);
            FloatFromColor(asge::game::ui::consts::kStateColor.m_PressedColor, uiCreateButtonPressedColor);

            uiCreateChecked = false;
            FloatFromColor(asge::game::ui::consts::kDefaultColor, uiCreateCheckColor);
            uiCreateMin = 0.0f; uiCreateMax = 1.0f; uiCreateValue = 0.0f;
            FloatFromColor(asge::graphics::colors::s_Gray, uiCreateTrackColor);
            uiCreateFillDirection = 0;
            uiCreateBarMin = 0.0f; uiCreateBarMax = 1.0f; uiCreateBarStart = 0.0f; uiCreateBarStep = 0.1f;
            FloatFromColor(asge::graphics::colors::s_DarkGray, uiCreateBarBackground);
            FloatFromColor(asge::graphics::colors::s_Magenta, uiCreateBarFill);
            FloatFromColor(asge::graphics::colors::s_LightGray, uiCreateBarBorder);
            FloatFromColor(asge::graphics::colors::s_ShadowBlack, uiCreateBackground);
            uiCreateBorder = true;
            FloatFromColor(asge::graphics::colors::s_LightGray, uiCreateBorderColor);
            uiCreateMargin[0] = uiCreateMargin[1] = 0.0f;
            uiCreatePadding[0] = uiCreatePadding[1] = 0.0f;
            uiCreateSpacing[0] = uiCreateSpacing[1] = 0.0f;
            uiCreateLayout = static_cast<int>(asge::game::components::PanelLayout::Absolute);
            uiCreateLayoutRows = uiCreateLayoutCols = 3;
            uiCreateParent = asge::ecs::Entity::Null();
        };

        bool wantOpenUICreate = false;
        if (entityListResult.m_CreateUIElementClicked) ImGui::OpenPopup("Select UI Element Type");

        // AlwaysAutoResize sizes to the content, not the title bar, which would clip it
        ImGui::SetNextWindowSizeConstraints(ImVec2(ImGui::CalcTextSize("Select UI Element Type").x
            + ImGui::GetStyle().WindowPadding.x * 2.0f + ImGui::GetFrameHeight(), 0.0f), ImVec2(FLT_MAX, FLT_MAX));
        if (ImGui::BeginPopupModal("Select UI Element Type", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            if (ImGui::Selectable("Button"))
            {
                resetUICreateDraft(UIElementType::Button);
                wantOpenUICreate = true;
                ImGui::CloseCurrentPopup();
            }
            if (ImGui::Selectable("Label"))
            {
                resetUICreateDraft(UIElementType::Label);
                wantOpenUICreate = true;
                ImGui::CloseCurrentPopup();
            }
            if (ImGui::Selectable("Checkbox"))
            {
                resetUICreateDraft(UIElementType::Checkbox);
                wantOpenUICreate = true;
                ImGui::CloseCurrentPopup();
            }
            if (ImGui::Selectable("Slider"))
            {
                resetUICreateDraft(UIElementType::Slider);
                wantOpenUICreate = true;
                ImGui::CloseCurrentPopup();
            }
            if (ImGui::Selectable("Progress Bar"))
            {
                resetUICreateDraft(UIElementType::ProgressBar);
                wantOpenUICreate = true;
                ImGui::CloseCurrentPopup();
            }
            if (ImGui::Selectable("Panel"))
            {
                resetUICreateDraft(UIElementType::Panel);
                wantOpenUICreate = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::Separator();
            if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }

        if (wantOpenUICreate) ImGui::OpenPopup("Create UI Element");

        bool wantOpenUIType = false;
        if (ImGui::BeginPopupModal("Create UI Element", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        {
            bool const isButton = uiCreateType == UIElementType::Button;
            bool const isLabel = uiCreateType == UIElementType::Label;
            bool const isCheckbox = uiCreateType == UIElementType::Checkbox;
            bool const isSlider = uiCreateType == UIElementType::Slider;
            bool const isPanel = uiCreateType == UIElementType::Panel;
            bool const isProgressBar = uiCreateType == UIElementType::ProgressBar;
            static char const* const kTypeNames[]{ "Button", "Label", "Checkbox", "Slider", "Panel", "Progress Bar" };
            ImGui::Text("Type: %s", kTypeNames[static_cast<int>(uiCreateType)]);
            ImGui::InputTextWithHint("Name", "(unnamed)", uiCreateNameBuf, sizeof(uiCreateNameBuf));
            ImGui::DragFloat2("Position", uiCreatePos);
            ImGui::Checkbox("Screen Space", &uiCreateScreenSpace);

            if (isLabel)
            {
                ImGui::Checkbox("Auto Size", &uiCreateAutoSize);
                if (!uiCreateAutoSize) ImGui::DragFloat2("Size", uiCreateSize, 1.0f, 1.0f, 4096.0f);
            }
            else
            {
                ImGui::DragFloat2("Size", uiCreateSize, 1.0f, 1.0f, 4096.0f);
            }

            if (isButton || isCheckbox || isSlider)
            {
                ImGui::Checkbox("Enabled", &uiCreateEnabled);
                // Button state colors / Checkbox box colors / Slider thumb colors
                ImGui::ColorEdit4(isSlider ? "Thumb Color" : "Color", uiCreateButtonColor);
                ImGui::ColorEdit4(isSlider ? "Thumb Hover Color" : "Hover Color", uiCreateButtonHoverColor);
                ImGui::ColorEdit4(isSlider ? "Thumb Pressed Color" : "Pressed Color", uiCreateButtonPressedColor);
            }

            if (isCheckbox)
            {
                ImGui::Checkbox("Checked", &uiCreateChecked);
                ImGui::ColorEdit4("Check Color", uiCreateCheckColor);
            }

            if (isSlider)
            {
                ImGui::DragFloat("Min", &uiCreateMin, 0.05f);
                ImGui::DragFloat("Max", &uiCreateMax, 0.05f);
                ImGui::SliderFloat("Value", &uiCreateValue, uiCreateMin, uiCreateMax);
                ImGui::ColorEdit4("Track Color", uiCreateTrackColor);
            }

            if (isProgressBar)
            {
                static char const* const kDirectionNames[]{ "Left to Right", "Right to Left", "Top to Bottom", "Bottom to Top" };
                ImGui::Combo("Fill Direction", &uiCreateFillDirection, kDirectionNames, 4);
                ImGui::DragFloat("Min", &uiCreateBarMin, 0.05f);
                ImGui::DragFloat("Max", &uiCreateBarMax, 0.05f);
                ImGui::SliderFloat("Start", &uiCreateBarStart, uiCreateBarMin, uiCreateBarMax);
                ImGui::DragFloat("Default Step", &uiCreateBarStep, 0.01f);
                ImGui::ColorEdit4("Background", uiCreateBarBackground);
                ImGui::ColorEdit4("Fill", uiCreateBarFill);
                ImGui::ColorEdit4("Border", uiCreateBarBorder);
            }

            if (isPanel)
            {
                ImGui::ColorEdit4("Background", uiCreateBackground);
                ImGui::Checkbox("Border", &uiCreateBorder);
                if (uiCreateBorder) ImGui::ColorEdit4("Border Color", uiCreateBorderColor);
                ImGui::DragFloat2("Margin", uiCreateMargin, 0.5f, 0.0f, 4096.0f);
                ImGui::DragFloat2("Padding", uiCreatePadding, 0.5f, 0.0f, 4096.0f);
                ImGui::DragFloat2("Spacing", uiCreateSpacing, 0.5f, 0.0f, 4096.0f);
                static char const* const kLayoutNames[]{ "Absolute", "Grid", "VStack", "HStack" };
                ImGui::Combo("Layout", &uiCreateLayout, kLayoutNames, 4);
                auto const layout = static_cast<asge::game::components::PanelLayout>(uiCreateLayout);
                if (layout == asge::game::components::PanelLayout::Grid)
                {
                    ImGui::DragInt("Rows", &uiCreateLayoutRows, 0.1f, 1, 64);
                    ImGui::DragInt("Columns", &uiCreateLayoutCols, 0.1f, 1, 64);
                }
                else if (layout == asge::game::components::PanelLayout::VStack)
                {
                    ImGui::DragInt("Rows", &uiCreateLayoutRows, 0.1f, 1, 64);
                }
                else if (layout == asge::game::components::PanelLayout::HStack)
                {
                    ImGui::DragInt("Columns", &uiCreateLayoutCols, 0.1f, 1, 64);
                }
            }

            // Phase 17: Panel Parent -- any widget (a Panel included, for
            // nesting) can be created as a child of an existing panel, which
            // then lays it out (systems::UILayoutSystem).
            ImGui::Separator();
            ImGui::TextUnformatted("Panel Parent");
            {
                std::vector<asge::ecs::Entity> panels;
                for (auto [entity, panel] : sceneManager.GetRegistry().View<asge::game::components::UIPanel>())
                {
                    (void)panel;
                    panels.push_back(entity);
                }
                std::sort(panels.begin(), panels.end(), [&](asge::ecs::Entity inA, asge::ecs::Entity inB)
                {
                    return GetEntityLabel(sceneManager.GetRegistry(), inA) < GetEntityLabel(sceneManager.GetRegistry(), inB);
                });

                std::string const currentLabel = uiCreateParent == asge::ecs::Entity::Null()
                    ? std::string("(none)") : GetEntityLabel(sceneManager.GetRegistry(), uiCreateParent);
                if (ImGui::BeginCombo("Parent", currentLabel.c_str()))
                {
                    if (ImGui::Selectable("(none)", uiCreateParent == asge::ecs::Entity::Null()))
                    {
                        uiCreateParent = asge::ecs::Entity::Null();
                    }
                    for (auto panelEntity : panels)
                    {
                        ImGui::PushID(static_cast<int>(panelEntity.m_Index));
                        if (ImGui::Selectable(GetEntityLabel(sceneManager.GetRegistry(), panelEntity).c_str(),
                                              uiCreateParent == panelEntity))
                        {
                            uiCreateParent = panelEntity;
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndCombo();
                }
                if (panels.empty()) ImGui::TextDisabled("No panels in the scene yet.");
            }

            if (isButton || isLabel)
            {
                ImGui::Separator();
                ImGui::TextUnformatted(isButton ? "Button Text (optional)" : "Text");
                ImGui::InputText("Content", uiCreateTextBuf, sizeof(uiCreateTextBuf));
                // Font is a loadable asset like Texture/Audio/Animation (Phase
                // 16) -- picked from what's known to be loaded, same
                // DrawAssetPathCombo widget Sprite/AudioSource/Animation's own
                // dropdowns use, not a hand-typed path.
                DrawAssetPathCombo("Font Path", uiCreateFontPath, KnownFontPaths(sceneManager.GetRegistry()));
                ImGui::DragInt("Font Size", &uiCreateFontPixelHeight, 1.0f, 1, 256);
                if (ImGui::IsItemHovered())
                {
                    auto const atlasSize = asge::media::Font::GetAtlasSize();
                    ImGui::SetTooltip(
                        "Every font bakes into a fixed %dx%d atlas -- too large a size for a "
                        "given font's own glyphs to all fit fails to resolve.", atlasSize.x(), atlasSize.y());
                }
                static char const* const kAlignNames[]{ "None", "Left", "Center", "Right" };
                ImGui::Combo("Align", &uiCreateAlign, kAlignNames, 4);
                static char const* const kVAlignNames[]{ "Top", "Center", "Bottom" };
                ImGui::Combo("Vertical Align", &uiCreateVAlign, kVAlignNames, 3);
                ImGui::ColorEdit4("Text Color", uiCreateTextColor);
            }

            ImGui::Separator();
            if (ImGui::Button("Back"))
            {
                wantOpenUIType = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Discard")) ImGui::CloseCurrentPopup();
            ImGui::SameLine();
            if (ImGui::Button("Create"))
            {
                asge::game::ui::TextDesc text;
                text.m_Content = uiCreateTextBuf;
                text.m_FontPath = uiCreateFontPath;
                text.m_FontPixelHeight = uiCreateFontPixelHeight;
                text.m_Align = static_cast<asge::str::TextAlign>(uiCreateAlign);
                text.m_VerticalAlign = static_cast<asge::game::components::VerticalAlign>(uiCreateVAlign);
                text.m_Color = ColorFromFloat4(uiCreateTextColor);

                // Phase 16: MUST go through UI.hpp's own Create*, not a
                // hand-rolled AddComponent sequence -- these are the exact
                // functions gameplay code uses to spawn a Button/Label.
                auto& registry = sceneManager.GetRegistry();
                asge::math::Float2 const position{ uiCreatePos[0], uiCreatePos[1] };
                asge::math::Float2 const size{ uiCreateSize[0], uiCreateSize[1] };
                asge::game::components::details::StateColors const stateColors{
                    ColorFromFloat4(uiCreateButtonColor), ColorFromFloat4(uiCreateButtonHoverColor),
                    ColorFromFloat4(uiCreateButtonPressedColor) };

                asge::Result<asge::ecs::Entity> created = [&]
                {
                    using namespace asge::game::ui;
                    switch (uiCreateType)
                    {
                    case UIElementType::Button:
                        return CreateButton(registry, ButtonDesc{
                            .m_Name = uiCreateNameBuf, .m_Enabled = uiCreateEnabled, .m_Position = position,
                            .m_Size = size, .m_Colors = stateColors, .m_ScreenSpace = uiCreateScreenSpace,
                            .m_Text = text });
                    case UIElementType::Label:
                        return CreateLabel(registry, LabelDesc{
                            .m_Name = uiCreateNameBuf, .m_Position = position,
                            .m_Size = uiCreateAutoSize ? std::nullopt : std::optional<asge::math::Float2>(size),
                            .m_ScreenSpace = uiCreateScreenSpace, .m_Text = text });
                    case UIElementType::Checkbox:
                        return CreateCheckbox(registry, CheckboxDesc{
                            .m_Name = uiCreateNameBuf, .m_Enabled = uiCreateEnabled, .m_Position = position,
                            .m_Size = size, .m_BoxColors = stateColors,
                            .m_CheckColor = ColorFromFloat4(uiCreateCheckColor), .m_Checked = uiCreateChecked,
                            .m_ScreenSpace = uiCreateScreenSpace });
                    case UIElementType::Slider:
                        return CreateSlider(registry, SliderDesc{
                            .m_Name = uiCreateNameBuf, .m_Enabled = uiCreateEnabled, .m_Position = position,
                            .m_Size = size, .m_Min = uiCreateMin, .m_Max = uiCreateMax, .m_Value = uiCreateValue,
                            .m_TrackColor = ColorFromFloat4(uiCreateTrackColor), .m_ThumbColor = stateColors,
                            .m_ScreenSpace = uiCreateScreenSpace });
                    case UIElementType::ProgressBar:
                        return CreateProgressBar(registry, ProgressBarDesc{
                            .m_Name = uiCreateNameBuf, .m_Position = position, .m_Size = size,
                            .m_Direction = static_cast<asge::game::components::FillDirection>(uiCreateFillDirection),
                            .m_Min = uiCreateBarMin, .m_Max = uiCreateBarMax, .m_Start = uiCreateBarStart,
                            .m_DefaultStep = uiCreateBarStep,
                            .m_BackgroundColor = ColorFromFloat4(uiCreateBarBackground),
                            .m_FillColor = ColorFromFloat4(uiCreateBarFill),
                            .m_BorderColor = ColorFromFloat4(uiCreateBarBorder),
                            .m_ScreenSpace = uiCreateScreenSpace });
                    case UIElementType::Panel:
                        break;
                    }

                    using namespace asge::game::components;
                    LayoutSpec layout = LayoutAbsolute{};
                    switch (static_cast<PanelLayout>(uiCreateLayout))
                    {
                    case PanelLayout::Absolute: break;
                    case PanelLayout::Grid: layout = LayoutGrid{ .m_Rows = uiCreateLayoutRows, .m_Cols = uiCreateLayoutCols }; break;
                    case PanelLayout::VStack: layout = LayoutVStack{ .m_Rows = uiCreateLayoutRows }; break;
                    case PanelLayout::HStack: layout = LayoutHStack{ .m_Cols = uiCreateLayoutCols }; break;
                    }
                    return CreatePanel(registry, PanelDesc{
                        .m_Name = uiCreateNameBuf, .m_Position = position, .m_Size = size,
                        .m_Background = ColorFromFloat4(uiCreateBackground), .m_Layout = layout,
                        .m_Padding = { uiCreatePadding[0], uiCreatePadding[1] },
                        .m_Margin = { uiCreateMargin[0], uiCreateMargin[1] },
                        .m_Spacing = { uiCreateSpacing[0], uiCreateSpacing[1] },
                        .m_Border = uiCreateBorder, .m_BorderColor = ColorFromFloat4(uiCreateBorderColor),
                        .m_ScreenSpace = uiCreateScreenSpace });
                }();

                if (created)
                {
                    // Phase 17: Panel Parent -- the chosen panel lays the new
                    // widget out from the next frame on (UILayoutSystem).
                    if (uiCreateParent != asge::ecs::Entity::Null())
                    {
                        AttachChild(registry, uiCreateParent, created.Value());
                    }

                    if (auto const& path = sceneManager.CurrentScenePath())
                    {
                        sceneManager.GetRegistry().AddComponent<asge::game::scene::SceneId>(
                            created.Value(), asge::game::scene::SceneId{*path});
                    }
                    selectedEntity = created.Value();
                    // A freshly-created UILabel/RenderInfo has nothing
                    // resolved yet (m_Font/m_Texture stay null) until this
                    // runs -- same reasoning as
                    // AssetContextAction::CreateEntity/AttachTo above.
                    assets.ResolveAssets(sceneManager.GetRegistry(), videoSys.GetRenderer());
                    MarkActiveSceneDirty(currentProject);
                    ImGui::CloseCurrentPopup();
                }
                else created.LogError(); // e.g. text content with no font path -- left open so it can be fixed
            }
            ImGui::EndPopup();
        }
        if (wantOpenUIType) ImGui::OpenPopup("Select UI Element Type");

        // Phase 13: New Child/Detach/Remove (the Entities tree's row context
        // menu) and Reparent (a row dropped onto another) -- same "goes
        // through the same Registry/Hierarchy calls gameplay code uses" as
        // Create Entity above.
        switch (entityListResult.m_Action)
        {
        case HierarchyAction::NewChild:
        {
            auto created = sceneManager.GetRegistry().CreateEntity();
            if (created)
            {
                sceneManager.GetRegistry().AddComponent<Transform>(created.Value(), Transform{});
                if (auto const& path = sceneManager.CurrentScenePath())
                {
                    sceneManager.GetRegistry().AddComponent<asge::game::scene::SceneId>(
                        created.Value(), asge::game::scene::SceneId{*path});
                }
                AttachChild(sceneManager.GetRegistry(), entityListResult.m_Target, created.Value());
                selectedEntity = created.Value();
                MarkActiveSceneDirty(currentProject);
            }
            else created.LogError();
            break;
        }
        case HierarchyAction::Detach:
            DetachChild(sceneManager.GetRegistry(), entityListResult.m_Target);
            MarkActiveSceneDirty(currentProject);
            break;
        case HierarchyAction::Remove:
        {
            DestroyEntityGraph(sceneManager.GetRegistry(), entityListResult.m_Target);
            // Remove can take out a whole subtree at once -- selectedEntity
            // might have been one of its descendants, not just the
            // right-clicked entity itself, so re-check aliveness rather than
            // only comparing against m_Target (same check DuplicateEntity
            // already does for the same reason).
            auto const alive = sceneManager.GetRegistry().AllEntities();
            if (std::find(alive.begin(), alive.end(), selectedEntity) == alive.end())
            {
                selectedEntity = asge::ecs::Entity::Null();
            }
            MarkActiveSceneDirty(currentProject);
            break;
        }
        case HierarchyAction::Reparent:
            AttachChild(sceneManager.GetRegistry(), entityListResult.m_NewParent, entityListResult.m_Target);
            SnapFollowerToPathStart(sceneManager.GetRegistry(), entityListResult.m_Target);
            MarkActiveSceneDirty(currentProject);
            break;
        case HierarchyAction::None:
            break;
        }

        auto inspectorResult = DrawInspectorPanel(
            sceneManager.GetRegistry(), selectedEntity,
            KnownTexturePaths(sceneManager.GetRegistry()),
            KnownAudioPaths(sceneManager.GetRegistry()),
            KnownFontPaths(sceneManager.GetRegistry()),
            waypointEdit, colliderDraw, &dockLayout);

        if (inspectorResult.m_FieldChanged) MarkActiveSceneDirty(currentProject);
        if (inspectorResult.m_Action == EntityAction::None && selectedEntity != asge::ecs::Entity::Null())
        {
            if (keyAction == EditorAction::DuplicateEntity) inspectorResult.m_Action = EntityAction::Duplicate;
            else if (keyAction == EditorAction::SaveAsPrefab) inspectorResult.m_Action = EntityAction::SaveAsPrefab;
        }

        switch (inspectorResult.m_Action)
        {
        case EntityAction::Delete:
            if (auto const destroyResult = sceneManager.GetRegistry().DestroyEntity(selectedEntity); !destroyResult)
            {
                destroyResult.LogError();
            }
            selectedEntity = asge::ecs::Entity::Null();
            break;
        case EntityAction::Duplicate:
            if (auto const& path = sceneManager.CurrentScenePath())
            {
                selectedEntity = DuplicateEntity(sceneManager.GetRegistry(), selectedEntity, *path);
            }
            break;
        case EntityAction::SaveAsPrefab:
        {
            pendingPrefabRoot = selectedEntity;
            std::string location;
            if (auto const mounts = vfs.ListMounts(); !mounts.empty())
            {
                location = DialogDefaultLocation(mounts.front().m_RealDirectory) + "NewPrefab.asgeprefab";
            }
            SDL_ShowSaveFileDialog(
                OnFileDialogResult, &savePrefabDialogResult, window,
                kPrefabFileFilters, 1, location.empty() ? nullptr : location.c_str());
            break;
        }
        case EntityAction::ComponentsChanged:
            // A newly-added Sprite/Animation/AudioSource has nothing
            // resolved yet -- called here rather than unconditionally every
            // frame so a component that's still unresolved (missing mount,
            // bad path) doesn't re-log the same failure every single frame.
            assets.ResolveAssets(sceneManager.GetRegistry(), videoSys.GetRenderer());
            break;
        case EntityAction::None:
            break;
        }

        {
            std::string chosenPath;
            if (DrainFileDialogResult(savePrefabDialogResult, chosenPath) && !chosenPath.empty())
            {
                fs::path path = chosenPath;
                if (path.extension() != ".asgeprefab") path += ".asgeprefab";
                auto const alive = sceneManager.GetRegistry().AllEntities();
                if (std::find(alive.begin(), alive.end(), pendingPrefabRoot) == alive.end())
                {
                    LOG_WARNING("The entity to save as a prefab no longer exists -- nothing saved");
                }
                else if (auto const saved = asge::game::scene::SceneSerializer(vfs).SavePrefab(
                             sceneManager.GetRegistry(), pendingPrefabRoot, path); !saved)
                {
                    saved.LogError();
                }
                else if (auto const virtualPath = RegisterPrefabFile(vfs, path); !virtualPath.empty())
                {
                    assets.ReloadAsset(virtualPath, sceneManager.GetRegistry()); // drop a stale cached copy of an overwritten prefab
                    LOG_INFO("Saved prefab ", virtualPath);
                }
                pendingPrefabRoot = asge::ecs::Entity::Null();
            }
        }

        // Phase 7: browse what's known (scene usage + "Load Asset..."
        // imports) instead of typing/memorizing a virtual path. Clicking an
        // entry no longer assigns it to the selected entity -- it just
        // opens the Asset Inspector below on that entry; a Sprite gets its
        // texture by picking one at Add Component time instead (see
        // Inspector.hpp's DrawInspectorPanel).
        auto const assetBrowserResult = DrawBottomPanel(
            sceneManager.GetRegistry(), vfs, assets, videoSys.GetRenderer(), window, freshHasProject, selectedAsset);
        if (assetBrowserResult.m_Pick.m_Kind != AssetPickKind::None) selectedAsset = assetBrowserResult.m_Pick;
        if (!assetBrowserResult.m_OpenClipSet.empty())
        {
            auto const real = vfs.Resolve(assetBrowserResult.m_OpenClipSet);
            if (real.IsOk()) { OpenAnimClipSet(real.Value()); showClipSet = true; }
            else real.LogError();
        }
        if (!assetBrowserResult.m_OpenPrefab.empty())
        {
            OpenPrefabEditor(vfs, assets, videoSys.GetRenderer(), assetBrowserResult.m_OpenPrefab);
        }
        DrawPrefabEditor(vfs, assets, videoSys.GetRenderer(), sceneManager.GetRegistry());
        if (!assetBrowserResult.m_OpenStateMachine.empty())
        {
            auto const real = vfs.Resolve(assetBrowserResult.m_OpenStateMachine);
            if (real.IsOk()) { OpenAnimGraph(real.Value()); showAnimGraph = true; }
            else real.LogError();
        }
        DrawAssetInspectorPanel(
            selectedAsset, vfs, assets, videoSys.GetRenderer(), audioDevice, sceneManager.GetRegistry(),
            assetBrowserResult.m_OpenCreateClip);
        if (TakeClipTemplatesDirty()) saveProjectNow(); // a template was registered -- keep the project file's list in step

        // Phase 14: an asset row's "Create Entity"/"Attach To" context menu
        // -- same "goes through the same Registry calls gameplay code uses"
        // as Phase 13's New Child, plus the RenderInfo auto-attach for a
        // Sprite (see AttachAssetComponent).
        switch (assetBrowserResult.m_ContextAction)
        {
        case AssetContextAction::CreateEntity:
        {
            auto created = sceneManager.GetRegistry().CreateEntity();
            if (created)
            {
                sceneManager.GetRegistry().AddComponent<Transform>(created.Value(), Transform{});
                AttachAssetComponent(
                    sceneManager.GetRegistry(), created.Value(),
                    assetBrowserResult.m_ContextKind, assetBrowserResult.m_ContextPath);
                if (auto const& path = sceneManager.CurrentScenePath())
                {
                    sceneManager.GetRegistry().AddComponent<asge::game::scene::SceneId>(
                        created.Value(), asge::game::scene::SceneId{*path});
                }
                selectedEntity = created.Value(); // "directly opens the inspector panel" -- Inspector shows whatever's selected
                // A freshly-attached Sprite/Animation/AudioSource has nothing
                // resolved yet (m_Texture etc. stay null) until this runs --
                // same reasoning as EntityAction::ComponentsChanged above.
                assets.ResolveAssets(sceneManager.GetRegistry(), videoSys.GetRenderer());
                MarkActiveSceneDirty(currentProject);
            }
            else created.LogError();
            break;
        }
        case AssetContextAction::AttachTo:
            AttachAssetComponent(
                sceneManager.GetRegistry(), assetBrowserResult.m_ContextTarget,
                assetBrowserResult.m_ContextKind, assetBrowserResult.m_ContextPath);
            selectedEntity = assetBrowserResult.m_ContextTarget;
            assets.ResolveAssets(sceneManager.GetRegistry(), videoSys.GetRenderer());
            MarkActiveSceneDirty(currentProject);
            break;
        case AssetContextAction::InstantiatePrefab:
        {
            auto const& scenePath = sceneManager.CurrentScenePath();
            auto prefab = assets.GetScenePrefab(assetBrowserResult.m_ContextPath);
            if (!prefab) { prefab.LogError(); break; }
            if (!scenePath) break;

            auto root = asge::game::scene::SceneSerializer(vfs).Instantiate(
                sceneManager.GetRegistry(), prefab.Value()->Get());
            if (!root) { root.LogError(); break; }

            TagSceneSubtree(sceneManager.GetRegistry(), root.Value(), *scenePath);
            selectedEntity = root.Value();
            assets.ResolveAssets(sceneManager.GetRegistry(), videoSys.GetRenderer());
            MarkActiveSceneDirty(currentProject);
            break;
        }
        case AssetContextAction::ReloadAsset:
            assets.ReloadAsset(assetBrowserResult.m_ContextPath, sceneManager.GetRegistry());
            assets.ResolveAssets(sceneManager.GetRegistry(), videoSys.GetRenderer());
            break;
        case AssetContextAction::None:
            break;
        }

        if (showBuildOutput) DrawBuildOutputPanel(showBuildOutput);
        if (showAnimGraph)
        {
            asge::game::components::Animator* liveAnimator = nullptr;
            if (auto a = sceneManager.GetRegistry().GetComponent<asge::game::components::Animator>(selectedEntity))
                liveAnimator = &a.Value().get();
            DrawAnimGraphPanel(showAnimGraph, window, animPreview, liveAnimator, vfs, assets, sceneManager.GetRegistry());
        }
        else animPreview = false;
        if (animPreview != IsAnimPreviewing())
        {
            if (animPreview) BeginAnimPreview(sceneManager.GetRegistry());
            else EndAnimPreview(sceneManager.GetRegistry());
        }
        // Not while building: the module may be half written
        if (showQuestEditor && cppBuild.GetState() != CppBuild::State::Building)
            RefreshQuestModule(currentProject ? FindCppModule(currentProject->m_FilePath).value_or(std::filesystem::path{}) : std::filesystem::path{});
        DrawQuestEditorPanel(showQuestEditor, window, vfs);
        if (showClipSet) DrawAnimClipSetPanel(showClipSet, window, vfs, assets, sceneManager.GetRegistry());

        // Flushes this frame's gizmo-drag/inspector edits (and any Hierarchy
        // reparenting) from Transform's Local into its World fields -- every
        // overlay below and RenderPipeline itself read World only, and
        // neither one runs this (see examples/*/Game.cpp for the same
        // per-frame call gameplay code has to make of its own accord).
        // Phase 17: panels place/resize their children first, so the same
        // propagation pass below carries the result into World (see
        // UILayoutSystem's own doc comment).
        asge::game::systems::UILayoutSystem(sceneManager.GetRegistry());
        asge::game::systems::TransformPropagationSystem(sceneManager.GetRegistry());

        // Phase 4: viewport overlays, so a position/collider is readable
        // directly off the scene instead of only through the inspector.
        // GetBackgroundDrawList() renders behind every ImGui window/panel,
        // in front of the sprites RenderPipeline draws below.
        DrawWorldGrid(videoSys.GetRenderer(), ImGui::GetBackgroundDrawList(), gridSpacing);
        DrawColliderOverlays(videoSys.GetRenderer(), sceneManager.GetRegistry(), ImGui::GetBackgroundDrawList());
        DrawTranslateGizmo(
            videoSys.GetRenderer(), sceneManager.GetRegistry(), selectedEntity, ImGui::GetBackgroundDrawList());
        DrawGameWindowPreview(
            videoSys.GetRenderer(), ImGui::GetBackgroundDrawList(), targetGameWidth, targetGameHeight);
        DrawCameraOverlays(
            videoSys.GetRenderer(), sceneManager.GetRegistry(), ImGui::GetBackgroundDrawList(),
            targetGameWidth, targetGameHeight);
        // Shown for the selected entity's Path regardless of whether
        // "Select Waypoints" mode is active, so placed waypoints stay
        // visible once selection ends, not just while adding them -- unless
        // the entity is disabled, same as the Collider/Camera overlays.
        if (auto path = sceneManager.GetRegistry().GetComponent<Path>(selectedEntity);
            path && !sceneManager.GetRegistry().IsDisabled(selectedEntity))
        {
            if (auto route = sceneManager.GetRegistry().GetComponent<Transform>(selectedEntity))
            {
                DrawPathFollowerGhosts(
                    videoSys.GetRenderer(), ImGui::GetBackgroundDrawList(), sceneManager.GetRegistry(),
                    selectedEntity, waypointEdit.m_PreviewProgress);
                DrawPathWaypointOverlay(
                    videoSys.GetRenderer(), ImGui::GetBackgroundDrawList(), route.Value().get(),
                    path.Value().get(), waypointEdit.m_Active,
                    waypointEdit.m_Active && waypointEdit.m_Entity == selectedEntity ? waypointEdit.m_SelectedIndex : -1);
            }
        }

        // The selected follower's heading arrow, hidden while it is disabled like the other overlays.
        if (!sceneManager.GetRegistry().IsDisabled(selectedEntity))
        {
            DrawPathFollowerHeading(
                videoSys.GetRenderer(), ImGui::GetBackgroundDrawList(), sceneManager.GetRegistry(), selectedEntity,
                waypointEdit.m_PreviewProgress);
        }

        ImGui::Render();

        // The editor hijacks IRenderer's camera for its own free-roam pan/
        // zoom navigation rather than following a components::Camera entity
        // -- without this, RenderSystem's screen-space content would stay
        // glued to the window's own raw corner regardless of where that
        // navigation is currently looking, instead of panning/zooming
        // together with everything else (see ScreenSpaceCamera's own doc
        // comment). CameraSystem never overwrites this camera in the editor
        // (resources::ActiveCamera is never set here), so the value read
        // here is exactly what RenderSystem will see.
        sceneManager.GetRegistry().SetResource(
            asge::game::resources::ScreenSpaceCamera{ videoSys.GetRenderer().GetCamera() });

        videoSys.GetRenderer().Clear({ 15, 15, 20, 255 });
        // Not RenderPipeline: AnimatorSystem only runs while the Animation Graph's preview is on
        if (IsAnimPreviewing()) asge::game::systems::AnimatorSystem(sceneManager.GetRegistry(), asge::time::DeltaTime());
        asge::game::systems::CameraSystem(
            sceneManager.GetRegistry(), videoSys.GetRenderer(), asge::time::DeltaTime());
        asge::game::systems::RenderSystem(sceneManager.GetRegistry(), videoSys.GetRenderer());
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        videoSys.GetRenderer().Present();

        sessionAutosaveTimer += asge::time::DeltaTime();
        if (sessionAutosaveTimer >= static_cast<float>(prefs.m_AutosaveSeconds))
        {
            sessionAutosaveTimer = 0.0f;
            saveEditorSessionNow();
            saveEditorPrefsNow();
        }
    }

    saveEditorSessionNow(); // one last save on a clean exit, not just periodic
    saveEditorPrefsNow();

    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();

    return 0;
}
