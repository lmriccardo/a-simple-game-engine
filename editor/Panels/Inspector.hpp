#pragma once

#include "App/EditorPrefs.hpp"
#include "Panels/CollisionLayers.hpp"
#include "Project/EntityGroups.hpp"
#include <ASGE/Core/ECS/Registry.hpp>
#include <ASGE/Core/Math/LinearAlgebra/Vector2.hpp>
#include <ASGE/Game/Components/Collider.hpp>

#include <string>
#include <vector>

// Editor-only inspector UI -- lives here, not in src/ASGE/Game/Components/,
// since it depends on ImGui and the engine library itself must not.

/**
 * @brief Phase 13: which hierarchy-editing action (if any) a right-click on
 *        an entity row, or a drag-and-drop between two rows, requested this
 *        frame. Reparent is what a drop produces -- m_Target is the entity
 *        that was dragged, m_NewParent the row it was dropped onto; the
 *        other three come from the row's context menu, where m_Target is
 *        whichever entity was right-clicked.
 */
enum class HierarchyAction { None, NewChild, Detach, Remove, Reparent };

/**
 * @brief A dropdown restricted to inKnownPaths plus a leading "None" entry --
 *        the current selection is whichever entry equals ioPath (or "None"
 *        if it's empty or not present in the list). Only returns true the
 *        frame the picked index actually changes. Backs every asset-owning
 *        field's own picker (Sprite/Animation/AudioSource's dropdowns below,
 *        Phase 10; the Create UI Element modal's Font Path field, Phase 16)
 *        rather than a hand-typed, unresolved path.
 */
bool DrawAssetPathCombo(
    char const* inLabel, std::string& ioPath, std::vector<std::string> const& inKnownPaths ) noexcept;

/**
 * @brief The user-given name of the clip at inPath: whatever follows
 *        "_clip_" in its file name (`hero_clip_walk.toml` -> "walk"), the
 *        convention the "Create Clip" modal saves under. A path not following
 *        it just falls back to its whole stem.
 */
std::string ClipNameFromPath( std::string const& inPath ) noexcept;

/**
 * @brief Like DrawAssetPathCombo, but each entry shows its clip's
 *        ClipNameFromPath name instead of the raw path (the path is appended
 *        only to tell apart two clips sharing a name).
 */
bool DrawClipCombo(
    char const* inLabel, std::string& ioPath, std::vector<std::string> const& inKnownClips ) noexcept;

/**
 * @brief DrawEntityListPanel's full per-frame report. m_CreateClicked is
 *        the pre-Phase-13 "Create Entity" button signal, unchanged;
 *        m_CreatePathClicked is its "Create Path" sibling;
 *        m_CreateUIElementClicked (Phase 16) is its "Create UI Element"
 *        sibling button; m_Action (Phase 13) is mutually exclusive with
 *        either in practice (one user gesture per frame) but reported
 *        independently since they come from different widgets.
 */
struct EntityListResult
{
    bool              m_CreateClicked           = false;
    bool              m_CreateUIElementClicked  = false;
    bool              m_CreatePathClicked       = false; // "Create Path" -- a route entity with a Path, see EditorPanels.cpp
    bool              m_GroupsChanged           = false; // a group was created, renamed, deleted or had members moved -- the scene should be saved again
    HierarchyAction   m_Action        = HierarchyAction::None;
    asge::ecs::Entity m_Target        = asge::ecs::Entity::Null(); // entity m_Action applies to (the dragged entity, for Reparent)
    asge::ecs::Entity m_NewParent     = asge::ecs::Entity::Null(); // Reparent only: the row it was dropped onto
};

/**
 * @brief One additive scene's live entities, listed read-only under the entity tree.
 */
struct AdditiveSceneEntities
{
    std::string                    m_Name;     // scene's display name
    std::vector<asge::ecs::Entity> m_Entities; // its live entities
};

/**
 * @brief Lists every entity in inRegistry as a Hierarchy-aware tree (Phase
 *        13): a root entity (no Hierarchy, or one with no parent) per
 *        top-level node, its children nested underneath via
 *        ecs::components::ForEachChild. Clicking a row selects it;
 *        right-clicking opens New Child/Detach/Remove; dragging one row onto
 *        another reparents it there (see HierarchyAction's own doc comment).
 * @param ioGroups The scene's groups: named folders shown above the ungrouped entities of
 *        their scope -- the top level, or one entity's children -- edited from the entity
 *        context menu, by dragging a row onto a folder, or from the folder's own menu.
 *        An entity only joins a group of its own parent. Display only -- no engine state.
 * @param inHasProject "Create Entity" is disabled while false -- a created
 *        entity gets no SceneId to tag it into anything without an active
 *        project/scene, so it'd just be an orphan Save can never reach.
 * @return See EntityListResult's own doc comment. The caller (which owns the
 *         SceneManager this Registry belongs to, unlike this file) performs
 *         the actual Registry::CreateEntity()/AttachChild/DetachChild/
 *         DestroyEntityGraph calls -- this file only reports what was asked.
 * @param ioDock The panel is docked to the left edge, between the menu bar and the
 *        bottom panel; only its width can be dragged, written back to m_LeftWidth.
 * @param inCreateGroup, inCollapseAll Act as if "Create Group" / "Collapse All" was
 *        clicked this frame (their keyboard shortcuts).
 * @param inAdditive Additive scenes' entities: left out of the tree and shown read-only,
 *        one collapsible section per scene, below it.
 */
EntityListResult DrawEntityListPanel(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity& ioSelected, bool inHasProject,
    EntityGroupList& ioGroups, DockLayout& ioDock, bool inCreateGroup = false, bool inCollapseAll = false,
    std::vector<AdditiveSceneEntities> const& inAdditive = {} ) noexcept;

/**
 * @brief Which entity-lifecycle action (if any) DrawInspectorPanel's buttons
 *        requested this frame. ComponentsChanged covers Add/Remove Component
 *        plus a Sprite/Animation/AudioSource path selection changing -- the
 *        caller uses it to know when to re-run AssetManager::ResolveAssets
 *        (a newly-added/repointed one has nothing resolved yet) without
 *        having to do it unconditionally every frame, which would re-log
 *        the same failure for anything that stays unresolved.
 */
enum class EntityAction { None, Delete, Duplicate, SaveAsPrefab, ComponentsChanged };

/**
 * @brief DrawInspectorPanel's full per-frame report: m_Action drives
 *        EditorPanels.cpp's existing entity-lifecycle/ResolveAssets switch
 *        unchanged; m_FieldChanged (Phase 11) is a separate, broader
 *        "did anything on this entity change at all" signal for marking
 *        the active scene unsaved -- true for every field edit (not just
 *        the narrow set ComponentsChanged covers) plus whenever m_Action
 *        isn't None. Kept apart from m_Action deliberately: a continuously-
 *        dragged field (Position, Zoom, ...) fires every frame it's held,
 *        which is fine to mark dirty every time but not safe to re-run
 *        ResolveAssets on that often -- see Inspector.cpp's DrawInspector
 *        doc comment.
 */
struct InspectorResult
{
    enum class NavFit { None, Window, Sprite, Image };
    EntityAction m_Action = EntityAction::None;
    bool         m_FieldChanged = false;
    bool         m_LayersChanged = false; // collision layer names edited; save the project
    NavFit       m_NavFit = NavFit::None; // NavArea "Fit to ..." button clicked
    std::string  m_NavFitImage{};         // picked texture, for NavFit::Image
};

/**
 * @brief Cross-cutting state for a Path's "Select Waypoints" viewport mode:
 *        owned and driven by ViewportInput.cpp (viewport clicks, ESC-cancel, the
 *        overlay showing points as they're placed), toggled by Path's own
 *        DrawInspector section, whose button flips m_Active and snapshots
 *        the pre-edit m_Waypoints into m_Snapshot so an ESC-cancel can
 *        restore them. m_Entity is the route entity holding the Path. Holding
 *        Shift while placing/dragging constrains a point to the previous
 *        point's X or Y; m_SnapToGrid snaps it to the world grid.
 */
struct WaypointEditState
{
    bool                             m_Active = false;
    asge::ecs::Entity                m_Entity = asge::ecs::Entity::Null();
    std::vector<asge::math::Float2>  m_Snapshot;
    int                              m_SelectedIndex = -1;    // Waypoint highlighted in the viewport and edited numerically, or -1
    bool                             m_SnapToGrid    = false; // Snap placed/dragged waypoints to the world grid; survives Reset()
    float                            m_PreviewProgress = 0.0f; // 0..1 along the Path where followers' ghosts are drawn; survives Reset()

    /** @brief Back to the inactive default, keeping the user's grid-snap and preview-progress settings. */
    void Reset() noexcept { *this = WaypointEditState{ .m_SnapToGrid = m_SnapToGrid, .m_PreviewProgress = m_PreviewProgress }; }
};

/**
 * @brief Cross-cutting state for a Collider's "Draw Collider" viewport mode
 *        (Phase 12 step 4): owned and driven by ViewportInput.cpp (drag-to-define
 *        the shape, ESC-cancel; the shape being drawn live-updates the
 *        actual Collider component, so the existing DrawColliderOverlays
 *        already shows it with no separate preview overlay needed), toggled
 *        by Collider's own DrawInspector section, whose button snapshots
 *        the pre-draw m_LocalBounds into m_Snapshot so an ESC-cancel can
 *        restore it. One-shot: a completed drag (mouse-up) exits the mode
 *        automatically rather than staying open for more edits.
 */
struct ColliderDrawState
{
    bool                                    m_Active = false;
    asge::ecs::Entity                       m_Entity = asge::ecs::Entity::Null();
    asge::game::components::ColliderShape   m_Snapshot{};
};

/**
 * @brief Draws one section per currently-serializable component type
 *        inSelected actually has, each editing the live Registry component
 *        directly (no intermediate copy) -- a fixed, explicit list of known
 *        types (Registry::HasComponent<T> per type), not a generic
 *        reflection system. With inSelected Entity::Null() the docked panel
 *        shows "No entity selected"; the embedded one draws nothing.
 *
 * @param inKnownTextures Every texture virtual path the editor currently
 *        knows about (see editor/AssetBrowser.hpp's KnownTexturePaths) --
 *        both Sprite Add-Component and an existing Sprite's "Virtual Path"
 *        dropdown are restricted to these (plus "None" for the latter)
 *        instead of a hand-typed, unresolved m_VirtualPath.
 * @param inKnownAudio Same as inKnownTextures, for
 *        AudioSource::m_VirtualClipPath (see KnownAudioPaths).
 * @param inKnownFonts Same as inKnownTextures, for UILabel::m_FontPath (see
 *        KnownFontPaths, Phase 16).
 * @param ioWaypointEdit See WaypointEditState's own doc comment.
 * @param ioColliderDraw See ColliderDrawState's own doc comment.
 * @param ioLayers The project's collision layer names; null without a project.
 * @param ioDock Non-null: open the "Inspector" window docked to the right edge,
 *        width-only resizable, written back to m_RightWidth. Null: draw into
 *        the current window or child and hide the Duplicate and Save as
 *        Prefab buttons (the prefab editor modal uses it).
 * @return See InspectorResult's own doc comment.
 */
InspectorResult DrawInspectorPanel(
    asge::ecs::Registry& inRegistry, asge::ecs::Entity inSelected,
    std::vector<std::string> const& inKnownTextures,
    std::vector<std::string> const& inKnownAudio,
    std::vector<std::string> const& inKnownFonts,
    WaypointEditState& ioWaypointEdit,
    ColliderDrawState& ioColliderDraw, CollisionLayerNames* ioLayers, DockLayout* ioDock ) noexcept;

/**
 * @brief Restarts the "Entity #N" fallback numbering (see GetEntityLabel)
 *        at 0 -- call when starting a fresh scene (File > New), so a new
 *        scene's unnamed entities count up from 0 instead of continuing
 *        wherever the previous scene's counter left off.
 */
void ResetEntityDisplayIds() noexcept;

/**
 * @brief inEntity's Name::m_Name if it has one and it's non-empty, else a
 *        type-aware fallback -- "Button #N"/"Label #N" for a UIButton/
 *        UILabel entity (Phase 16), "Entity #N" otherwise -- N a stable,
 *        ever-increasing id assigned the first time this entity is seen
 *        (see ResetEntityDisplayIds). Used by the Entities tree and
 *        Inspector header; exposed here (Phase 14) so AssetBrowser.cpp's
 *        "Attach To" submenu lists entities under the same names.
 */
std::string GetEntityLabel( asge::ecs::Registry& inRegistry, asge::ecs::Entity inEntity ) noexcept;
