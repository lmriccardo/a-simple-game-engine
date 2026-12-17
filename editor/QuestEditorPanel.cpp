#include "QuestEditorPanel.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>

#include <SDL3/SDL.h>
#include <imgui.h>

#include <ASGE/Core/Logger/Logger.hpp>

#include "AnimGraph.hpp" // AnimLayout and its sidecar file, shared with the Animation Graph
#include "FileDialog.hpp"
#include "QuestDoc.hpp"

namespace
{

namespace fs = std::filesystem;

constexpr SDL_DialogFileFilter kXmlFilters[]{ { "Quest files (*.xml)", "xml" } };
constexpr ImVec2 kNodeSize{ 150.0f, 46.0f };
constexpr char const* kStatuses[]{ "Locked", "Available", "Active", "Completed", "Failed" };

struct PanelState
{
    fs::path                 m_SetPath;
    QuestSetDoc              m_Set;
    std::vector<QuestDoc>    m_Quests;       // Parallel to m_Set.m_Quests
    std::vector<fs::path>    m_QuestPaths;   // Where each quest is saved
    std::vector<AnimLayout>  m_Layouts;      // Stage box positions of each quest
    std::vector<std::string> m_Problems;     // Loader verdict per quest; empty = valid
    fs::path                 m_VocabPath;
    VocabularyDoc            m_Vocab;        // What is edited against: the file plus the module's events
    VocabularyDoc              m_FileVocab;    // As read from the vocabulary file
    std::vector<VocabEventDoc> m_ModuleEvents; // Read from the game module
    fs::path                   m_ModulePath;   // Module last read
    fs::file_time_type         m_ModuleTime;   // Its write time then
    int                      m_SelQuest = -1;
    int                      m_SelStage = -1;
    ImVec2                   m_Pan{ 20.0f, 20.0f };
    ImVec2                   m_MenuPos{};     // Canvas position of the last right click
    std::string              m_Status;
    bool                     m_Dirty    = true;  // Doc changed since the last validation
    bool                     m_Modified = false;
    FileDialogResult         m_OpenDialog;
    FileDialogResult         m_VocabDialog;
    FileDialogResult         m_NewDialog;
};

PanelState g;

void Touch() noexcept { g.m_Dirty = true; g.m_Modified = true; }

// ─── Widgets: each calls Touch() when it changes something ──────────────────

bool EditText( char const* inLabel, std::string& ioText ) noexcept
{
    char buf[512];
    std::snprintf( buf, sizeof buf, "%s", ioText.c_str() );
    if ( !ImGui::InputText( inLabel, buf, sizeof buf ) ) return false;
    ioText = buf;
    Touch();
    return true;
}

bool NameCombo( char const* inLabel, std::string& ioName, std::vector<std::string> const& inNames, bool inAllowNone )
{
    bool changed = false;
    if ( ImGui::BeginCombo( inLabel, ioName.empty() ? "(none)" : ioName.c_str() ) )
    {
        if ( inAllowNone && ImGui::Selectable( "(none)", ioName.empty() ) ) { ioName.clear(); changed = true; }
        for ( auto const& name : inNames )
        {
            if ( ImGui::Selectable( name.c_str(), name == ioName ) ) { ioName = name; changed = true; }
        }
        ImGui::EndCombo();
    }
    if ( changed ) Touch();
    return changed;
}

bool Check( char const* inLabel, bool& ioValue ) noexcept
{
    if ( !ImGui::Checkbox( inLabel, &ioValue ) ) return false;
    Touch();
    return true;
}

/** @brief A small "x" button; true when pressed. */
bool RemoveButton() noexcept { return ImGui::SmallButton( "x" ); }

// ─── Attribute helpers ──────────────────────────────────────────────────────

std::string* FindAttr( QuestAttrs& inAttrs, std::string_view inName ) noexcept
{
    for ( auto& [ name, value ] : inAttrs ) if ( name == inName ) return &value;
    return nullptr;
}

/** @brief Sets an attribute, or removes it when inValue is empty. */
void SetAttrValue( QuestAttrs& ioAttrs, std::string const& inName, std::string const& inValue )
{
    if ( auto* value = FindAttr( ioAttrs, inName ) )
    {
        if ( inValue.empty() ) std::erase_if( ioAttrs, [&]( auto const& a ) { return a.first == inName; } );
        else *value = inValue;
    }
    else if ( !inValue.empty() ) ioAttrs.emplace_back( inName, inValue );
}

/** @brief A text box bound to one attribute. */
void AttrText( char const* inLabel, QuestAttrs& ioAttrs, std::string const& inName )
{
    auto* found = FindAttr( ioAttrs, inName );
    std::string text = found ? *found : std::string{};
    if ( EditText( inLabel, text ) ) SetAttrValue( ioAttrs, inName, text );
}

/** @brief A dropdown bound to one attribute. */
void AttrCombo( char const* inLabel, QuestAttrs& ioAttrs, std::string const& inName,
                std::vector<std::string> const& inNames, bool inAllowNone = false )
{
    auto* found = FindAttr( ioAttrs, inName );
    std::string text = found ? *found : std::string{};
    if ( NameCombo( inLabel, text, inNames, inAllowNone ) ) SetAttrValue( ioAttrs, inName, text );
}

// ─── Names from the set and the vocabulary ──────────────────────────────────

std::vector<std::string> QuestNames()
{
    std::vector<std::string> names;
    for ( auto const& q : g.m_Set.m_Quests ) names.push_back( q.m_Name );
    return names;
}

std::vector<std::string> EventNames()
{
    std::vector<std::string> names;
    for ( auto const& e : g.m_Vocab.m_Events ) names.push_back( e.m_Name );
    return names;
}

std::vector<std::string> ConditionNames()
{
    std::vector<std::string> names;
    for ( auto const& c : g.m_Vocab.m_Conditions ) names.push_back( c.m_Name );
    return names;
}

std::vector<std::string> StageNames( QuestDoc const& inQuest )
{
    std::vector<std::string> names;
    for ( auto const& s : inQuest.m_Stages ) names.push_back( s.m_Id );
    return names;
}

VocabEventDoc const* FindEventDoc( std::string const& inName ) noexcept
{
    auto it = std::ranges::find( g.m_Vocab.m_Events, inName, &VocabEventDoc::m_Name );
    return it == g.m_Vocab.m_Events.end() ? nullptr : &*it;
}

// ─── Event filters ──────────────────────────────────────────────────────────

/** @brief One editor per vocabulary field of inEvent, then any filter the vocabulary does not know. */
void DrawFilters( std::string const& inEvent, QuestAttrs& ioFilters )
{
    auto const* event = FindEventDoc( inEvent );
    if ( event )
    {
        for ( auto const& field : event->m_Fields )
        {
            if ( field.m_Values.empty() ) AttrText( field.m_Name.c_str(), ioFilters, field.m_Name );
            else AttrCombo( field.m_Name.c_str(), ioFilters, field.m_Name, field.m_Values, true );
        }
    }

    int remove = -1;
    for ( int i = 0; i < static_cast<int>( ioFilters.size() ); ++i )
    {
        auto& [ name, value ] = ioFilters[i];
        if ( event && std::ranges::contains( event->m_Fields, name, &VocabFieldDoc::m_Name ) ) continue;

        ImGui::PushID( i );
        EditText( name.c_str(), value );
        ImGui::SameLine();
        if ( RemoveButton() ) remove = i;
        ImGui::PopID();
    }
    if ( remove >= 0 ) { ioFilters.erase( ioFilters.begin() + remove ); Touch(); }
}

// ─── Conditions ─────────────────────────────────────────────────────────────

void DrawCondList( std::vector<QuestCondDoc>& ioConds );

void DrawCond( QuestCondDoc& ioCond )
{
    std::string_view const kind = ioCond.m_Kind;

    if ( kind == "Flag" )
    {
        AttrCombo( "Flag", ioCond.m_Attrs, "name", g.m_Set.m_Flags );
        auto* value = FindAttr( ioCond.m_Attrs, "value" );
        bool on = !value || *value != "false";
        ImGui::SameLine();
        if ( Check( "is set", on ) ) SetAttrValue( ioCond.m_Attrs, "value", on ? "" : "false" );
    }
    else if ( kind == "QuestCompleted" )
    {
        AttrCombo( "Quest completed", ioCond.m_Attrs, "quest", QuestNames() );
    }
    else if ( kind == "QuestStatus" )
    {
        AttrCombo( "Quest", ioCond.m_Attrs, "quest", QuestNames() );
        AttrCombo( "is", ioCond.m_Attrs, "is", std::vector<std::string>( std::begin( kStatuses ), std::end( kStatuses ) ) );
    }
    else if ( kind == "Condition" )
    {
        AttrCombo( "Condition", ioCond.m_Attrs, "name", ConditionNames() );
        auto* name = FindAttr( ioCond.m_Attrs, "name" );
        auto it = name ? std::ranges::find( g.m_Vocab.m_Conditions, *name, &VocabConditionDoc::m_Name )
                       : g.m_Vocab.m_Conditions.end();
        if ( it != g.m_Vocab.m_Conditions.end() )
        {
            for ( auto const& arg : it->m_Args ) AttrText( arg.c_str(), ioCond.m_Attrs, arg );
        }
    }
    else if ( kind == "Not" || kind == "AllOf" || kind == "AnyOf" )
    {
        if ( ImGui::TreeNodeEx( ioCond.m_Kind.c_str(), ImGuiTreeNodeFlags_DefaultOpen ) )
        {
            DrawCondList( ioCond.m_Children );
            ImGui::TreePop();
        }
    }
    else ImGui::TextDisabled( "%s (unknown condition)", ioCond.m_Kind.c_str() );
}

void DrawCondList( std::vector<QuestCondDoc>& ioConds )
{
    int remove = -1;
    for ( int i = 0; i < static_cast<int>( ioConds.size() ); ++i )
    {
        ImGui::PushID( i );
        if ( RemoveButton() ) remove = i;
        ImGui::SameLine();
        ImGui::BeginGroup();
        DrawCond( ioConds[i] );
        ImGui::EndGroup();
        ImGui::PopID();
    }
    if ( remove >= 0 ) { ioConds.erase( ioConds.begin() + remove ); Touch(); }

    if ( ImGui::Button( "+ Condition" ) ) ImGui::OpenPopup( "addcond" );
    if ( ImGui::BeginPopup( "addcond" ) )
    {
        for ( char const* kind : { "Flag", "QuestCompleted", "QuestStatus", "Condition", "Not", "AllOf", "AnyOf" } )
        {
            if ( !ImGui::Selectable( kind ) ) continue;
            ioConds.push_back( { .m_Kind = kind } );
            Touch();
        }
        ImGui::EndPopup();
    }
}

// ─── Stage inspector ────────────────────────────────────────────────────────

void DrawObjectives( QuestStageDoc& ioStage )
{
    ImGui::SeparatorText( "Objectives" );
    int remove = -1;
    for ( int i = 0; i < static_cast<int>( ioStage.m_Objectives.size() ); ++i )
    {
        auto& objective = ioStage.m_Objectives[i];
        ImGui::PushID( i );
        if ( RemoveButton() ) remove = i;
        ImGui::SameLine();
        ImGui::BeginGroup();
        EditText( "Id", objective.m_Id );
        NameCombo( "Event", objective.m_Type, EventNames(), false );
        int count = static_cast<int>( objective.m_Count );
        if ( ImGui::InputInt( "Count", &count ) ) { objective.m_Count = static_cast<std::uint32_t>( std::max( count, 0 ) ); Touch(); }
        Check( "Optional", objective.m_Optional );
        DrawFilters( objective.m_Type, objective.m_Filters );
        ImGui::EndGroup();
        ImGui::PopID();
        ImGui::Spacing();
    }
    if ( remove >= 0 ) { ioStage.m_Objectives.erase( ioStage.m_Objectives.begin() + remove ); Touch(); }
    if ( ImGui::Button( "+ Objective" ) ) { ioStage.m_Objectives.emplace_back(); Touch(); }
}

void DrawOnEnter( QuestStageDoc& ioStage )
{
    ImGui::SeparatorText( "On enter" );
    int remove = -1;
    for ( int i = 0; i < static_cast<int>( ioStage.m_OnEnter.size() ); ++i )
    {
        auto& step = ioStage.m_OnEnter[i];
        ImGui::PushID( i );
        if ( RemoveButton() ) remove = i;
        ImGui::SameLine();
        ImGui::BeginGroup();
        if ( step.m_Kind == "SetFlag" )
        {
            AttrCombo( "Set flag", step.m_Attrs, "name", g.m_Set.m_Flags );
            auto* value = FindAttr( step.m_Attrs, "value" );
            bool on = !value || *value != "false";
            ImGui::SameLine();
            if ( Check( "to true", on ) ) SetAttrValue( step.m_Attrs, "value", on ? "" : "false" );
        }
        else if ( step.m_Kind == "Action" ) AttrCombo( "Action", step.m_Attrs, "name", g.m_Vocab.m_Actions );
        else ImGui::TextDisabled( "%s (unknown step)", step.m_Kind.c_str() );
        ImGui::EndGroup();
        ImGui::PopID();
    }
    if ( remove >= 0 ) { ioStage.m_OnEnter.erase( ioStage.m_OnEnter.begin() + remove ); Touch(); }

    if ( ImGui::Button( "+ Set flag" ) ) { ioStage.m_OnEnter.push_back( { .m_Kind = "SetFlag" } ); Touch(); }
    ImGui::SameLine();
    if ( ImGui::Button( "+ Action" ) ) { ioStage.m_OnEnter.push_back( { .m_Kind = "Action" } ); Touch(); }
}

void DrawTransitions( QuestDoc const& inQuest, QuestStageDoc& ioStage )
{
    ImGui::SeparatorText( "Transitions (checked in order)" );
    int remove = -1;
    for ( int i = 0; i < static_cast<int>( ioStage.m_Transitions.size() ); ++i )
    {
        auto& transition = ioStage.m_Transitions[i];
        ImGui::PushID( i );
        if ( RemoveButton() ) remove = i;
        ImGui::SameLine();
        ImGui::BeginGroup();
        NameCombo( "Go to", transition.m_Goto, StageNames( inQuest ), false );
        DrawCondList( transition.m_Conditions );
        ImGui::EndGroup();
        ImGui::PopID();
        ImGui::Spacing();
    }
    if ( remove >= 0 ) { ioStage.m_Transitions.erase( ioStage.m_Transitions.begin() + remove ); Touch(); }
    if ( ImGui::Button( "+ Transition" ) ) { ioStage.m_Transitions.emplace_back(); Touch(); }
}

void DrawStageInspector( QuestDoc& ioQuest, QuestStageDoc& ioStage )
{
    ImGui::Text( "Stage" );
    std::string const oldId = ioStage.m_Id;
    if ( EditText( "Id", ioStage.m_Id ) && oldId != ioStage.m_Id )
    {
        if ( auto& layout = g.m_Layouts[g.m_SelQuest]; layout.contains( oldId ) )
        {
            layout[ioStage.m_Id] = layout[oldId];
            layout.erase( oldId );
        }
        // Keep the references to this stage in step with its new id
        for ( auto& stage : ioQuest.m_Stages )
        {
            if ( stage.m_Next == oldId ) stage.m_Next = ioStage.m_Id;
            for ( auto& transition : stage.m_Transitions ) if ( transition.m_Goto == oldId ) transition.m_Goto = ioStage.m_Id;
        }
    }

    NameCombo( "Next", ioStage.m_Next, StageNames( ioQuest ), true );
    Check( "Initial", ioStage.m_Initial );
    ImGui::SameLine();
    Check( "Final", ioStage.m_Final );
    EditText( "Description", ioStage.m_Description );

    DrawObjectives( ioStage );
    DrawOnEnter( ioStage );
    DrawTransitions( ioQuest, ioStage );
}

// ─── Quest inspector ────────────────────────────────────────────────────────

void DrawQuestInspector( QuestDoc& ioQuest, QuestRefDoc& ioRef )
{
    ImGui::Text( "Quest" );
    if ( EditText( "Id", ioQuest.m_Id ) ) ioRef.m_Name = ioQuest.m_Id; // The set lists a quest by its id
    EditText( "Title", ioQuest.m_Title );

    ImGui::SeparatorText( "Prerequisites" );
    ImGui::PushID( "prerequisites" );
    DrawCondList( ioQuest.m_Prerequisites );
    ImGui::PopID();

    ImGui::SeparatorText( "Excludes" );
    int remove = -1;
    for ( int i = 0; i < static_cast<int>( ioQuest.m_Excludes.size() ); ++i )
    {
        ImGui::PushID( i );
        if ( RemoveButton() ) remove = i;
        ImGui::SameLine();
        NameCombo( "##excluded", ioQuest.m_Excludes[i], QuestNames(), false );
        ImGui::PopID();
    }
    if ( remove >= 0 ) { ioQuest.m_Excludes.erase( ioQuest.m_Excludes.begin() + remove ); Touch(); }
    if ( ImGui::Button( "+ Excludes" ) ) { ioQuest.m_Excludes.emplace_back(); Touch(); }

    ImGui::SeparatorText( "Fails if" );
    remove = -1;
    for ( int i = 0; i < static_cast<int>( ioQuest.m_FailIf.size() ); ++i )
    {
        auto& event = ioQuest.m_FailIf[i];
        ImGui::PushID( 1000 + i );
        if ( RemoveButton() ) remove = i;
        ImGui::SameLine();
        ImGui::BeginGroup();
        NameCombo( "Event", event.m_Type, EventNames(), false );
        DrawFilters( event.m_Type, event.m_Filters );
        ImGui::EndGroup();
        ImGui::PopID();
    }
    if ( remove >= 0 ) { ioQuest.m_FailIf.erase( ioQuest.m_FailIf.begin() + remove ); Touch(); }
    if ( ImGui::Button( "+ Event" ) ) { ioQuest.m_FailIf.emplace_back(); Touch(); }
}

// ─── Files ──────────────────────────────────────────────────────────────────

void ValidateAll()
{
    if ( !g.m_Dirty ) return;
    g.m_Dirty = false;
    g.m_Problems.assign( g.m_Quests.size(), std::string{} );
    for ( std::size_t i = 0; i < g.m_Quests.size(); ++i )
    {
        auto const result = ValidateQuest( g.m_Set, g.m_Vocab, g.m_Quests[i] );
        if ( !result.IsOk() ) g.m_Problems[i] = result.Error().String();
    }
}

/**
 * @brief The real path of a quest file given its virtual path; empty if unknown.
 *
 * Tries the mounts first. A set opened from outside the project has none, so
 * then the first folder of the path is looked for among the folders above the set.
 */
fs::path ResolveQuestPath( asge::filesystem::VirtualFileSystem const& inVfs, std::string const& inVirtualPath )
{
    if ( auto const real = inVfs.Resolve( inVirtualPath ); real.IsOk() ) return real.Value();

    fs::path const virtualPath = inVirtualPath;
    if ( virtualPath.empty() ) return {};
    fs::path const first = *virtualPath.begin();

    for ( fs::path dir = g.m_SetPath.parent_path(); dir.has_filename(); dir = dir.parent_path() )
    {
        if ( dir.filename() == first ) return dir / virtualPath.lexically_relative( first );
    }
    return {};
}

/** @brief Rebuilds the vocabulary from the file and the module, and revalidates. */
void ApplyVocabulary()
{
    g.m_Vocab = WithModuleEvents( g.m_FileVocab, g.m_ModuleEvents );
    g.m_Dirty = true;
}

void LoadVocabulary( fs::path const& inPath )
{
    auto vocab = ReadVocabulary( inPath );
    if ( !vocab.IsOk() ) { g.m_Status = "Vocabulary failed: " + vocab.Error().String(); return; }
    g.m_FileVocab = std::move( vocab.Value() );
    g.m_VocabPath = inPath;
    ApplyVocabulary();
}

void OpenSet( fs::path const& inPath, asge::filesystem::VirtualFileSystem const& inVfs )
{
    auto set = ReadQuestSet( inPath );
    if ( !set.IsOk() ) { g.m_Status = "Open failed: " + set.Error().String(); return; }

    g.m_SetPath = inPath;
    g.m_Set = std::move( set.Value() );
    g.m_Quests.clear();
    g.m_QuestPaths.clear();
    g.m_Layouts.clear();
    g.m_FileVocab = {};
    g.m_VocabPath.clear();
    ApplyVocabulary();
    g.m_SelQuest = g.m_SelStage = -1;
    g.m_Status = "Opened " + inPath.filename().string();

    std::string missing;
    for ( auto const& ref : g.m_Set.m_Quests )
    {
        fs::path const real = ResolveQuestPath( inVfs, ref.m_Path );
        auto quest = ReadQuest( real );
        if ( !real.empty() && quest.IsOk() ) g.m_Quests.push_back( std::move( quest.Value() ) );
        else { g.m_Quests.push_back( QuestDoc{ .m_Id = ref.m_Name } ); missing += " " + ref.m_Name; }
        g.m_QuestPaths.push_back( real );
        g.m_Layouts.push_back( real.empty() ? AnimLayout{} : LoadLayout( real ) );
    }
    if ( !missing.empty() ) g.m_Status += ". Could not read:" + missing;

    if ( auto const vocab = inPath.parent_path() / "questvocabulary.xml"; fs::exists( vocab ) ) LoadVocabulary( vocab );
    else g.m_Status += ". No questvocabulary.xml next to it: pick one with Vocabulary...";

    g.m_Modified = false;
    g.m_Dirty = true;
}

void SaveAll()
{
    for ( std::size_t i = 0; i < g.m_Quests.size(); ++i )
    {
        // A quest not yet on disk is filed under its final id, not the one it was created with
        auto& path = g.m_QuestPaths[i];
        auto const& id = g.m_Quests[i].m_Id;
        if ( !path.empty() && !id.empty() && path.stem() != id && !fs::exists( path ) )
        {
            fs::path const renamed = path.parent_path() / ( id + ".xml" );
            if ( !fs::exists( renamed ) )
            {
                path = renamed;
                auto& ref = g.m_Set.m_Quests[i].m_Path;
                ref = ( fs::path( ref ).parent_path() / ( id + ".xml" ) ).generic_string();
            }
        }

        if ( g.m_QuestPaths[i].empty() ) { g.m_Status = "Not saved: no path for " + g.m_Set.m_Quests[i].m_Name; return; }
        if ( auto r = BuildQuestXml( g.m_Quests[i] ).SaveToFile( g.m_QuestPaths[i] ); !r.IsOk() )
        {
            g.m_Status = "Save failed: " + r.Error().String();
            return;
        }
        if ( auto r = SaveLayout( g.m_QuestPaths[i], g.m_Layouts[i] ); !r.IsOk() )
        {
            g.m_Status = "Layout failed: " + r.Error().String();
            return;
        }
    }
    if ( auto r = BuildQuestSetXml( g.m_Set ).SaveToFile( g.m_SetPath ); !r.IsOk() )
    {
        g.m_Status = "Save failed: " + r.Error().String();
        return;
    }
    g.m_Modified = false;
    g.m_Status = "Saved " + g.m_SetPath.filename().string();
}

/** @brief Adds an empty quest whose file sits next to the set. */
void NewQuest( asge::filesystem::VirtualFileSystem const& inVfs )
{
    std::string id;
    for ( int i = 1;; ++i )
    {
        id = i == 1 ? "new_quest" : "new_quest_" + std::to_string( i );
        if ( !std::ranges::contains( g.m_Set.m_Quests, id, &QuestRefDoc::m_Name ) ) break;
    }

    // Next to the set: in its mounted folder, or else under the name of its real folder
    auto const setVirtual = inVfs.ToVirtualPath( g.m_SetPath );
    std::string const dir = setVirtual.IsOk() ? fs::path( setVirtual.Value() ).parent_path().generic_string()
                                              : g.m_SetPath.parent_path().filename().generic_string();
    std::string const virtualPath = ( dir.empty() ? std::string{} : dir + "/" ) + id + ".xml";
    fs::path const real = ResolveQuestPath( inVfs, virtualPath );
    if ( real.empty() ) { g.m_Status = "Cannot place " + virtualPath; return; }

    g.m_Set.m_Quests.push_back( { .m_Name = id, .m_Path = virtualPath } );
    g.m_Quests.push_back( QuestDoc{ .m_Id = id, .m_Title = "New quest" } );
    g.m_QuestPaths.push_back( real );
    g.m_Layouts.emplace_back();
    g.m_SelQuest = static_cast<int>( g.m_Quests.size() ) - 1;
    g.m_SelStage = -1;
    Touch();
}

void DeleteQuest( int inIndex )
{
    g.m_Set.m_Quests.erase( g.m_Set.m_Quests.begin() + inIndex );
    g.m_Quests.erase( g.m_Quests.begin() + inIndex );
    g.m_QuestPaths.erase( g.m_QuestPaths.begin() + inIndex );
    g.m_Layouts.erase( g.m_Layouts.begin() + inIndex );
    if ( inIndex < static_cast<int>( g.m_Problems.size() ) ) g.m_Problems.erase( g.m_Problems.begin() + inIndex );
    g.m_SelQuest = g.m_SelStage = -1;
    Touch();
}

// ─── Columns ────────────────────────────────────────────────────────────────

void DrawQuestList( asge::filesystem::VirtualFileSystem const& inVfs )
{
    ImGui::SeparatorText( "Quests" );
    for ( int i = 0; i < static_cast<int>( g.m_Quests.size() ); ++i )
    {
        bool const bad = i < static_cast<int>( g.m_Problems.size() ) && !g.m_Problems[i].empty();
        std::string const label = g.m_Set.m_Quests[i].m_Name + ( bad ? "  (!)" : "" );
        if ( ImGui::Selectable( label.c_str(), g.m_SelQuest == i ) ) { g.m_SelQuest = i; g.m_SelStage = -1; }
    }
    if ( ImGui::Button( "New quest" ) ) NewQuest( inVfs );
    ImGui::SameLine();
    if ( ImGui::Button( "Remove" ) && g.m_SelQuest >= 0 ) DeleteQuest( g.m_SelQuest );

    ImGui::SeparatorText( "Flags" );
    int remove = -1;
    for ( int i = 0; i < static_cast<int>( g.m_Set.m_Flags.size() ); ++i )
    {
        ImGui::PushID( i );
        if ( RemoveButton() ) remove = i;
        ImGui::SameLine();
        ImGui::SetNextItemWidth( -1.0f );
        EditText( "##flag", g.m_Set.m_Flags[i] );
        ImGui::PopID();
    }
    if ( remove >= 0 ) { g.m_Set.m_Flags.erase( g.m_Set.m_Flags.begin() + remove ); Touch(); }
    if ( ImGui::Button( "+ Flag" ) ) { g.m_Set.m_Flags.emplace_back(); Touch(); }
}

const QuestStageDoc* FindStage( QuestDoc const& inQuest, std::string const& inId ) noexcept
{
    auto it = std::ranges::find( inQuest.m_Stages, inId, &QuestStageDoc::m_Id );
    return it == inQuest.m_Stages.end() ? nullptr : &*it;
}

/** @brief Places stages that have no position: columns by distance from the initial stage, one row each. */
void AutoLayoutStages( QuestDoc const& inQuest, AnimLayout& ioLayout )
{
    std::erase_if( ioLayout, [&]( auto const& entry ) { return !FindStage( inQuest, entry.first ); } );
    if ( inQuest.m_Stages.empty() ) return;

    std::map<std::string, int> depth;
    std::vector<std::string> queue;
    auto visit = [&]( std::string const& inId, int inDepth )
    {
        if ( depth.contains( inId ) || !FindStage( inQuest, inId ) ) return;
        depth[inId] = inDepth;
        queue.push_back( inId );
    };

    for ( auto const& stage : inQuest.m_Stages ) if ( stage.m_Initial ) visit( stage.m_Id, 0 );
    if ( queue.empty() ) visit( inQuest.m_Stages.front().m_Id, 0 );

    int deepest = 0;
    for ( std::size_t i = 0; i < queue.size(); ++i )
    {
        auto const* stage = FindStage( inQuest, queue[i] );
        int const d = depth[queue[i]];
        deepest = std::max( deepest, d );
        visit( stage->m_Next, d + 1 );
        for ( auto const& transition : stage->m_Transitions ) visit( transition.m_Goto, d + 1 );
    }

    std::map<int, int> rows;
    for ( auto const& stage : inQuest.m_Stages )
    {
        if ( ioLayout.contains( stage.m_Id ) ) continue;
        int const column = depth.contains( stage.m_Id ) ? depth[stage.m_Id] : deepest + 1; // Unreachable: last column
        ioLayout[stage.m_Id] = AnimNodePos{ 20.0f + column * 200.0f, 20.0f + rows[column]++ * 80.0f };
    }
}

void AddStage( QuestDoc& ioQuest, AnimLayout& ioLayout, ImVec2 inPos )
{
    QuestStageDoc stage;
    for ( std::size_t n = ioQuest.m_Stages.size() + 1;; ++n )
    {
        stage.m_Id = "stage_" + std::to_string( n );
        if ( !FindStage( ioQuest, stage.m_Id ) ) break;
    }
    stage.m_Initial = ioQuest.m_Stages.empty();
    ioLayout[stage.m_Id] = AnimNodePos{ inPos.x, inPos.y };
    ioQuest.m_Stages.push_back( std::move( stage ) );
    g.m_SelStage = static_cast<int>( ioQuest.m_Stages.size() ) - 1;
    Touch();
}

void DeleteStage( QuestDoc& ioQuest, AnimLayout& ioLayout, int inIndex )
{
    std::string const id = ioQuest.m_Stages[inIndex].m_Id;
    ioQuest.m_Stages.erase( ioQuest.m_Stages.begin() + inIndex );
    ioLayout.erase( id );
    for ( auto& stage : ioQuest.m_Stages )
    {
        if ( stage.m_Next == id ) stage.m_Next.clear();
        std::erase_if( stage.m_Transitions, [&]( QuestTransitionDoc const& t ) { return t.m_Goto == id; } );
    }
    g.m_SelStage = -1;
    Touch();
}

ImVec2 BorderPoint( ImVec2 inCenter, ImVec2 inToward ) noexcept
{
    float const dx = inToward.x - inCenter.x, dy = inToward.y - inCenter.y;
    float const ax = std::abs( dx ) < 1e-3f ? 1e-3f : std::abs( dx );
    float const ay = std::abs( dy ) < 1e-3f ? 1e-3f : std::abs( dy );
    float const t = std::min( kNodeSize.x * 0.5f / ax, kNodeSize.y * 0.5f / ay );
    return ImVec2( inCenter.x + dx * t, inCenter.y + dy * t );
}

void DrawArrow( ImDrawList* inList, ImVec2 inFrom, ImVec2 inTo, ImU32 inCol, std::string const& inLabel )
{
    inList->AddLine( inFrom, inTo, inCol, 1.5f );
    float const dx = inTo.x - inFrom.x, dy = inTo.y - inFrom.y;
    float const len = std::sqrt( dx * dx + dy * dy );
    if ( len < 1.0f ) return;
    ImVec2 const d( dx / len, dy / len ), n( -d.y, d.x );
    inList->AddTriangleFilled( inTo, ImVec2( inTo.x - d.x * 10 + n.x * 5, inTo.y - d.y * 10 + n.y * 5 ),
                               ImVec2( inTo.x - d.x * 10 - n.x * 5, inTo.y - d.y * 10 - n.y * 5 ), inCol );
    if ( !inLabel.empty() )
        inList->AddText( ImVec2( ( inFrom.x + inTo.x ) * 0.5f + n.x * 4, ( inFrom.y + inTo.y ) * 0.5f + n.y * 4 ), inCol, inLabel.c_str() );
}

/** @brief The stage graph: `next` is a grey arrow, transitions are orange and numbered in checking order. */
void DrawGraph( QuestDoc& ioQuest, AnimLayout& ioLayout )
{
    AutoLayoutStages( ioQuest, ioLayout );

    ImDrawList* list = ImGui::GetWindowDrawList();
    ImVec2 const origin = ImGui::GetCursorScreenPos();
    ImVec2 const canvasSize = ImGui::GetContentRegionAvail();

    // Background: drag to pan, click to deselect, right click to add a stage
    ImGui::SetNextItemAllowOverlap();
    ImGui::InvisibleButton( "bg", canvasSize,
        ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle );
    if ( ImGui::IsItemActive() && ( ImGui::IsMouseDragging( ImGuiMouseButton_Left ) || ImGui::IsMouseDragging( ImGuiMouseButton_Middle ) ) )
    {
        g.m_Pan.x += ImGui::GetIO().MouseDelta.x;
        g.m_Pan.y += ImGui::GetIO().MouseDelta.y;
    }
    if ( ImGui::IsItemClicked( ImGuiMouseButton_Left ) ) g.m_SelStage = -1;
    if ( ImGui::IsItemClicked( ImGuiMouseButton_Right ) )
    {
        ImVec2 const m = ImGui::GetMousePos();
        g.m_MenuPos = ImVec2( m.x - origin.x - g.m_Pan.x, m.y - origin.y - g.m_Pan.y );
        ImGui::OpenPopup( "graphMenu" );
    }
    if ( ImGui::BeginPopup( "graphMenu" ) )
    {
        if ( ImGui::MenuItem( "Add Stage" ) ) AddStage( ioQuest, ioLayout, g.m_MenuPos );
        ImGui::EndPopup();
    }

    auto center = [&]( std::string const& inId ) -> ImVec2
    {
        auto const it = ioLayout.find( inId );
        AnimNodePos const p = it == ioLayout.end() ? AnimNodePos{} : it->second;
        return ImVec2( origin.x + g.m_Pan.x + p.m_X + kNodeSize.x * 0.5f, origin.y + g.m_Pan.y + p.m_Y + kNodeSize.y * 0.5f );
    };

    // Edges: a small sideways offset keeps a pair of opposite edges apart
    auto edge = [&]( std::string const& inFrom, std::string const& inTo, ImU32 inCol, std::string const& inLabel )
    {
        ImVec2 const a = center( inFrom ), b = center( inTo );
        if ( inFrom == inTo )
        {
            ImVec2 const top( a.x, a.y - kNodeSize.y * 0.5f );
            list->AddCircle( ImVec2( top.x, top.y - 12.0f ), 12.0f, inCol, 24, 1.5f );
            list->AddText( ImVec2( top.x + 14.0f, top.y - 28.0f ), inCol, inLabel.c_str() );
            return;
        }
        float const dx = b.x - a.x, dy = b.y - a.y, len = std::max( std::sqrt( dx * dx + dy * dy ), 1.0f );
        ImVec2 const off( -dy / len * 7.0f, dx / len * 7.0f );
        ImVec2 const a2( a.x + off.x, a.y + off.y ), b2( b.x + off.x, b.y + off.y );
        DrawArrow( list, BorderPoint( a2, b2 ), BorderPoint( b2, a2 ), inCol, inLabel );
    };

    ImU32 const nextCol = ImGui::GetColorU32( ImGuiCol_Text, 0.7f );
    ImU32 const transitionCol = IM_COL32( 235, 160, 70, 255 );
    for ( auto const& stage : ioQuest.m_Stages )
    {
        if ( !stage.m_Final && FindStage( ioQuest, stage.m_Next ) ) edge( stage.m_Id, stage.m_Next, nextCol, "" );
        for ( std::size_t i = 0; i < stage.m_Transitions.size(); ++i )
        {
            if ( FindStage( ioQuest, stage.m_Transitions[i].m_Goto ) )
                edge( stage.m_Id, stage.m_Transitions[i].m_Goto, transitionCol, "(" + std::to_string( i + 1 ) + ")" );
        }
    }

    int deleteIndex = -1;
    for ( int i = 0; i < static_cast<int>( ioQuest.m_Stages.size() ); ++i )
    {
        auto& stage = ioQuest.m_Stages[i];
        ImVec2 const c = center( stage.m_Id );
        ImVec2 const tl( c.x - kNodeSize.x * 0.5f, c.y - kNodeSize.y * 0.5f );
        ImGui::SetCursorScreenPos( tl );
        ImGui::PushID( i );
        ImGui::InvisibleButton( "node", kNodeSize );
        if ( ImGui::IsItemClicked( ImGuiMouseButton_Left ) || ImGui::IsItemClicked( ImGuiMouseButton_Right ) ) g.m_SelStage = i;
        if ( ImGui::IsItemActive() && ImGui::IsMouseDragging( ImGuiMouseButton_Left ) )
        {
            auto& p = ioLayout[stage.m_Id];
            p.m_X += ImGui::GetIO().MouseDelta.x;
            p.m_Y += ImGui::GetIO().MouseDelta.y;
            g.m_Modified = true;
        }
        if ( ImGui::BeginPopupContextItem( "nodeMenu", ImGuiPopupFlags_MouseButtonRight ) )
        {
            if ( ImGui::MenuItem( "Set Initial" ) )
            {
                for ( auto& other : ioQuest.m_Stages ) other.m_Initial = false;
                stage.m_Initial = true;
                Touch();
            }
            if ( ImGui::BeginMenu( "Next Stage" ) )
            {
                for ( auto const& other : ioQuest.m_Stages )
                {
                    if ( ImGui::MenuItem( other.m_Id.c_str(), nullptr, stage.m_Next == other.m_Id ) ) { stage.m_Next = other.m_Id; Touch(); }
                }
                ImGui::EndMenu();
            }
            if ( ImGui::BeginMenu( "Add Transition To" ) )
            {
                for ( auto const& other : ioQuest.m_Stages )
                {
                    if ( !ImGui::MenuItem( other.m_Id.c_str() ) ) continue;
                    stage.m_Transitions.push_back( { .m_Goto = other.m_Id } );
                    Touch();
                }
                ImGui::EndMenu();
            }
            if ( ImGui::MenuItem( "Delete" ) ) deleteIndex = i;
            ImGui::EndPopup();
        }
        ImGui::PopID();

        bool const selected = i == g.m_SelStage;
        ImVec2 const br( tl.x + kNodeSize.x, tl.y + kNodeSize.y );
        list->AddRectFilled( tl, br, ImGui::GetColorU32( selected ? ImGuiCol_FrameBgActive : ImGuiCol_FrameBg ), 6.0f );
        list->AddRect( tl, br, selected ? IM_COL32( 255, 200, 60, 255 ) : ImGui::GetColorU32( ImGuiCol_Border ), 6.0f, 0, selected ? 2.5f : 1.0f );
        if ( stage.m_Initial )
            list->AddRect( ImVec2( tl.x - 3, tl.y - 3 ), ImVec2( br.x + 3, br.y + 3 ), IM_COL32( 90, 200, 120, 255 ), 8.0f, 0, 1.5f );
        if ( stage.m_Final )
            list->AddRect( ImVec2( tl.x + 3, tl.y + 3 ), ImVec2( br.x - 3, br.y - 3 ), IM_COL32( 220, 90, 90, 255 ), 4.0f, 0, 1.5f );

        list->AddText( ImVec2( tl.x + 8, tl.y + 6 ), ImGui::GetColorU32( ImGuiCol_Text ), stage.m_Id.c_str() );
        std::string const sub = std::to_string( stage.m_Objectives.size() ) + " objective(s)"
            + ( stage.m_Initial ? "  start" : "" ) + ( stage.m_Final ? "  end" : "" );
        list->AddText( ImVec2( tl.x + 8, tl.y + 25 ), ImGui::GetColorU32( ImGuiCol_TextDisabled ), sub.c_str() );
    }
    if ( deleteIndex >= 0 ) DeleteStage( ioQuest, ioLayout, deleteIndex );
}

void DrawProblems()
{
    ImGui::SeparatorText( "Problems" );
    bool any = false;
    for ( std::size_t i = 0; i < g.m_Problems.size() && i < g.m_Set.m_Quests.size(); ++i )
    {
        if ( g.m_Problems[i].empty() ) continue;
        any = true;
        std::string const text = g.m_Set.m_Quests[i].m_Name + ": " + g.m_Problems[i];
        if ( ImGui::Selectable( text.c_str() ) ) { g.m_SelQuest = static_cast<int>( i ); g.m_SelStage = -1; }
    }
    if ( !any ) ImGui::TextDisabled( "None" );
}

}

void AskOpenQuestSet( SDL_Window* inWindow ) noexcept
{
    SDL_ShowOpenFileDialog( OnFileDialogResult, &g.m_OpenDialog, inWindow, kXmlFilters, 1, nullptr, false );
}

void AskNewQuestSet( SDL_Window* inWindow ) noexcept
{
    SDL_ShowSaveFileDialog( OnFileDialogResult, &g.m_NewDialog, inWindow, kXmlFilters, 1, nullptr );
}

void AskOpenQuestVocabulary( SDL_Window* inWindow ) noexcept
{
    SDL_ShowOpenFileDialog( OnFileDialogResult, &g.m_VocabDialog, inWindow, kXmlFilters, 1, nullptr, false );
}

void RefreshQuestModule( std::filesystem::path const& inModule ) noexcept
{
    std::error_code ec;
    auto const time = inModule.empty() ? fs::file_time_type{} : fs::last_write_time( inModule, ec );
    if ( inModule == g.m_ModulePath && time == g.m_ModuleTime ) return;

    g.m_ModulePath = inModule;
    g.m_ModuleTime = time;
    g.m_ModuleEvents.clear();

    if ( !inModule.empty() )
    {
        if ( auto events = ReadModuleEvents( inModule ) )
        {
            g.m_ModuleEvents = std::move( events.Value() );
            g.m_Status = "Events from the game module: " + std::to_string( g.m_ModuleEvents.size() );
        }
        else g.m_Status = "Game module failed: " + events.Error().String();
    }
    ApplyVocabulary();
}

bool HasQuestSet() noexcept { return !g.m_SetPath.empty(); }

std::filesystem::path QuestSetPath() noexcept { return g.m_SetPath; }

void SaveAllQuests() noexcept { if ( HasQuestSet() ) SaveAll(); }

void DrawQuestEditorPanel(
    bool& ioOpen, SDL_Window* inWindow, asge::filesystem::VirtualFileSystem const& inVfs ) noexcept
{
    std::string chosen;
    if ( DrainFileDialogResult( g.m_OpenDialog, chosen ) && !chosen.empty() )
    {
        OpenSet( chosen, inVfs );
        ioOpen = true;
    }
    if ( DrainFileDialogResult( g.m_NewDialog, chosen ) && !chosen.empty() )
    {
        fs::path path = chosen;
        if ( path.extension() != ".xml" ) path += ".xml";

        // An empty set, and a starter vocabulary next to it unless one is already there
        auto written = BuildQuestSetXml( QuestSetDoc{} ).SaveToFile( path );
        if ( written.IsOk() )
        {
            if ( auto const vocabulary = path.parent_path() / "questvocabulary.xml"; !fs::exists( vocabulary ) )
                written = BuildVocabularyXml( StarterVocabulary() ).SaveToFile( vocabulary );
        }

        if ( written.IsOk() ) { OpenSet( path, inVfs ); ioOpen = true; }
        else g.m_Status = "Create failed: " + written.Error().String();
    }
    if ( DrainFileDialogResult( g.m_VocabDialog, chosen ) && !chosen.empty() ) LoadVocabulary( chosen );

    if ( !ioOpen ) return;

    ImGui::SetNextWindowPos( ImVec2( 80.0f, 90.0f ), ImGuiCond_FirstUseEver );
    ImGui::SetNextWindowSize( ImVec2( 1100.0f, 640.0f ), ImGuiCond_FirstUseEver );
    if ( !ImGui::Begin( "Quest Editor", &ioOpen ) ) { ImGui::End(); return; }

    ValidateAll();

    if ( ImGui::Button( "Open..." ) ) AskOpenQuestSet( inWindow );
    ImGui::SameLine();
    ImGui::BeginDisabled( g.m_SetPath.empty() );
    if ( ImGui::Button( "Save All" ) ) SaveAll();
    ImGui::SameLine();
    if ( ImGui::Button( "Vocabulary..." ) ) AskOpenQuestVocabulary( inWindow );
    ImGui::EndDisabled();

    ImGui::PushStyleColor( ImGuiCol_Text, ImGui::GetStyleColorVec4( ImGuiCol_TextDisabled ) );
    ImGui::TextWrapped( "%s%s  %s", g.m_SetPath.empty() ? "(no quest set)" : g.m_SetPath.string().c_str(),
                        g.m_Modified ? " *" : "", g.m_Status.c_str() );
    ImGui::PopStyleColor();

    if ( g.m_SetPath.empty() ) { ImGui::End(); return; }

    float const problemsHeight = 110.0f;
    float const height = ImGui::GetContentRegionAvail().y - problemsHeight - ImGui::GetStyle().ItemSpacing.y;
    // Read after the quest list is drawn: its buttons can delete the selected quest
    auto const hasQuest = []() { return g.m_SelQuest >= 0 && g.m_SelQuest < static_cast<int>( g.m_Quests.size() ); };

    if ( ImGui::BeginChild( "quests", ImVec2( 220.0f, height ), ImGuiChildFlags_Borders ) ) DrawQuestList( inVfs );
    ImGui::EndChild();
    ImGui::SameLine();

    float const inspectorWidth = 380.0f;
    float const graphWidth = ImGui::GetContentRegionAvail().x - inspectorWidth - ImGui::GetStyle().ItemSpacing.x;
    if ( ImGui::BeginChild( "graph", ImVec2( graphWidth, height ), ImGuiChildFlags_Borders,
                            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoMove ) && hasQuest() )
        DrawGraph( g.m_Quests[g.m_SelQuest], g.m_Layouts[g.m_SelQuest] );
    ImGui::EndChild();
    ImGui::SameLine();

    if ( ImGui::BeginChild( "inspector", ImVec2( 0.0f, height ), ImGuiChildFlags_Borders ) && hasQuest() )
    {
        auto& quest = g.m_Quests[g.m_SelQuest];
        if ( g.m_SelStage >= 0 && g.m_SelStage < static_cast<int>( quest.m_Stages.size() ) )
            DrawStageInspector( quest, quest.m_Stages[g.m_SelStage] );
        else
            DrawQuestInspector( quest, g.m_Set.m_Quests[g.m_SelQuest] );
    }
    ImGui::EndChild();

    if ( ImGui::BeginChild( "problems", ImVec2( 0.0f, 0.0f ), ImGuiChildFlags_Borders ) ) DrawProblems();
    ImGui::EndChild();

    ImGui::End();
}
