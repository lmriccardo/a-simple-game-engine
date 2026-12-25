#include "Project/ProjectManager.hpp"

#include <algorithm>
#include <vector>

#include <ASGE/Core/Formats/TOML/TOML_Builder.hpp>
#include <ASGE/Core/Errors.hpp>
#include <ASGE/Core/Logger/Logger.hpp>
#include <ASGE/Game/Project/Project.hpp>

#include "Panels/AssetBrowser.hpp"

namespace
{

/** @brief inPath relative to inBase when it lives under it (so a project folder stays movable), else unchanged. */
std::string PortablePath( std::filesystem::path const& inPath, std::filesystem::path const& inBase )
{
    auto const relative = inPath.lexically_relative( inBase );
    if ( relative.empty() || *relative.begin() == ".." ) return inPath.string();
    return relative.generic_string();
}

}

asge::BoolResult SaveProject(
    asge::filesystem::VirtualFileSystem const& inVfs,
    asge::ecs::Registry& inRegistry,
    Project const& inProject,
    float inGridSpacing, int inTargetWidth, int inTargetHeight, int inTargetFps ) noexcept
{
    asge::formats::toml::TOMLBuilder builder;
    auto const projectDir = inProject.m_FilePath.parent_path();

    for ( auto const& mount : inVfs.ListMounts() )
    {
        auto mountTable = builder.ArrayTable( "Mount" );
        mountTable.Set( "Name", std::string( mount.m_VirtualRoot ) );
        mountTable.Set( "RealDirectory", PortablePath( mount.m_RealDirectory, projectDir ) );
    }

    // Flat lists (SetArray), not the array-of-tables .asges used for these
    // -- each entry here is just one string, so there's no second field a
    // table-per-entry would actually be for.
    builder.SetArray( "Textures", KnownTexturePaths( inRegistry ) );
    builder.SetArray( "Animations", KnownAnimationPaths( inRegistry ) );
    builder.SetArray( "Audio", KnownAudioPaths( inRegistry ) );
    builder.SetArray( "Fonts", KnownFontPaths( inRegistry ) );
    builder.SetArray( "StateMachines", KnownMachinePaths() );
    builder.SetArray( "ClipSets", KnownClipSetPaths() );
    builder.SetArray( "Prefabs", KnownPrefabPaths() );

    std::vector<std::string> templatePaths;
    for ( auto const& path : KnownClipTemplatePaths() ) templatePaths.push_back( PortablePath( path, projectDir ) );
    builder.SetArray( "ClipTemplates", templatePaths );

    std::vector<std::string> scenePaths;
    scenePaths.reserve( inProject.m_Scenes.size() );
    for ( auto const& scene : inProject.m_Scenes ) scenePaths.push_back( PortablePath( scene.m_Path, projectDir ) );
    builder.SetArray( "Scenes", scenePaths );
    for ( auto const& scene : inProject.m_Scenes )
    {
        if ( scene.m_IsMain ) builder.Set( "MainScene", PortablePath( scene.m_Path, projectDir ) );
    }
    if ( !inProject.m_QuestSet.empty() ) builder.Set( "QuestSet", inProject.m_QuestSet );

    for ( auto const& screen : inProject.m_Scenes )
    {
        std::vector<std::string> layerFiles;
        for ( auto const& name : screen.m_Layers )
        {
            for ( auto const& layer : inProject.m_Scenes )
            {
                if ( layer.m_Name == name ) layerFiles.push_back( PortablePath( layer.m_Path, projectDir ) );
            }
        }
        if ( layerFiles.empty() ) continue;

        auto entry = builder.ArrayTable( "ScreenLayers" );
        entry.Set( "Screen", PortablePath( screen.m_Path, projectDir ) );
        entry.SetArray( "Layers", layerFiles );
    }

    std::vector<std::string> overlayPaths, layerPaths;
    for ( auto const& scene : inProject.m_Scenes )
    {
        if ( scene.m_Kind == SceneKind::Overlay ) overlayPaths.push_back( PortablePath( scene.m_Path, projectDir ) );
        if ( scene.m_Kind == SceneKind::Layer )   layerPaths.push_back( PortablePath( scene.m_Path, projectDir ) );
    }
    if ( !overlayPaths.empty() ) builder.SetArray( "OverlayScenes", overlayPaths );
    if ( !layerPaths.empty() )   builder.SetArray( "LayerScenes", layerPaths );

    // At least one entry, so "every layer removed" does not load back as the default.
    std::vector<std::string> layerNames( inProject.m_CollisionLayers.begin(), inProject.m_CollisionLayers.end() );
    while ( layerNames.size() > 1 && layerNames.back().empty() ) layerNames.pop_back();
    builder.SetArray( "CollisionLayers", layerNames );

    auto viewTable = builder.Table( "View" );
    viewTable.Set( "GridSpacing", inGridSpacing );
    viewTable.Set( "TargetWidth", inTargetWidth );
    viewTable.Set( "TargetHeight", inTargetHeight );
    viewTable.Set( "TargetFPS", inTargetFps );

    return builder.SaveToFile( inProject.m_FilePath );
}

asge::BoolResult LoadProject(
    asge::filesystem::VirtualFileSystem& inVfs,
    std::filesystem::path const& inPath,
    Project& outProject,
    float& outGridSpacing, int& outTargetWidth, int& outTargetHeight, int& outTargetFps ) noexcept
{
    // Parse first, before touching any live state -- a bad/missing
    // .asgeproject file must not unmount everything and leave the editor
    // half-clobbered.
    auto projectResult = asge::game::project::LoadProjectFile( inPath );
    if ( !projectResult ) return asge::BoolResult::Err( projectResult.Error() );
    auto const& projectData = projectResult.Value();

    auto parseResult = asge::formats::toml::Parse( inPath );
    if ( !parseResult ) return asge::BoolResult::Err( parseResult.Error() );
    asge::formats::toml::TOMLTableView const doc( parseResult.Value() );

    // ListMounts() returns a reference to the live mount table -- copy it
    // before Unmount()ing, since mutating while ranging over the original
    // would invalidate the very range being walked.
    auto const previousMounts = inVfs.ListMounts();
    for ( auto const& mount : previousMounts )
    {
        if ( auto r = inVfs.Unmount( mount.m_VirtualRoot, mount.m_RealDirectory.string() ); !r ) r.LogError();
    }

    for ( auto const& mount : projectData.m_Mounts )
    {
        if ( !std::filesystem::exists( mount.m_RealDirectory ) )
        {
            LOG_WARNING( "Project mount \"", mount.m_Name, "\" -> \"", mount.m_RealDirectory.string(), "\" no longer exists, skipping" );
            continue;
        }

        if ( auto r = inVfs.Mount( mount.m_Name, mount.m_RealDirectory.string() ); !r ) r.LogError();
    }

    ClearKnownAssets();
    ImportAssets(
        doc.GetArray<std::string>( "Textures" ),
        doc.GetArray<std::string>( "Animations" ),
        doc.GetArray<std::string>( "Audio" ),
        doc.GetArray<std::string>( "Fonts" ),
        doc.GetArray<std::string>( "StateMachines" ),
        doc.GetArray<std::string>( "ClipSets" ),
        doc.GetArray<std::string>( "Prefabs" ) );

    std::vector<std::filesystem::path> templatePaths;
    for ( auto const& entry : doc.GetArray<std::string>( "ClipTemplates" ) )
    {
        std::filesystem::path const path = entry;
        templatePaths.push_back( path.is_absolute() ? path : ( inPath.parent_path() / path ).lexically_normal() );
    }
    ImportClipTemplates( templatePaths );

    outProject = Project{};
    outProject.m_FilePath = inPath;
    outProject.m_QuestSet = projectData.m_QuestSet;
    if ( auto const names = doc.GetArray<std::string>( "CollisionLayers" ); !names.empty() )
    {
        outProject.m_CollisionLayers = {};
        std::copy_n( names.begin(), std::min( names.size(), outProject.m_CollisionLayers.size() ),
                     outProject.m_CollisionLayers.begin() );
    }
    for ( auto const& path : projectData.m_Scenes )
    {
        auto const listed = []( auto const& inList, auto const& inPath )
        {
            return std::find( inList.begin(), inList.end(), inPath ) != inList.end();
        };
        auto const kind = listed( projectData.m_OverlayScenes, path ) ? SceneKind::Overlay
                        : listed( projectData.m_LayerScenes, path )   ? SceneKind::Layer
                                                                      : SceneKind::Screen;
        outProject.m_Scenes.push_back( ProjectScene{
            path.stem().string(), path, false, path == projectData.m_MainScene, false, kind } );
    }
    for ( auto const& entry : projectData.m_ScreenLayers )
    {
        for ( auto& screen : outProject.m_Scenes )
        {
            if ( screen.m_Path != entry.m_Screen ) continue;
            for ( auto const& layer : entry.m_Layers ) screen.m_Layers.push_back( layer.stem().string() );
        }
    }

    if ( doc.HasTable( "View" ) )
    {
        auto const viewTable = doc.GetTable( "View" ).Value();
        outGridSpacing = viewTable.Get( "GridSpacing", outGridSpacing );
        outTargetWidth = viewTable.Get( "TargetWidth", outTargetWidth );
        outTargetHeight = viewTable.Get( "TargetHeight", outTargetHeight );
        outTargetFps = viewTable.Get( "TargetFPS", outTargetFps );
    }

    return asge::BoolResult::Ok();
}

asge::BoolResult SaveEditorSession(
    std::optional<std::filesystem::path> const& inProjectPath,
    std::optional<std::filesystem::path> const& inActiveScenePath,
    std::filesystem::path const& inPath ) noexcept
{
    asge::formats::toml::TOMLBuilder builder;

    auto sessionTable = builder.Table( "Session" );
    if ( inProjectPath ) sessionTable.Set( "ProjectPath", inProjectPath->string() );
    if ( inActiveScenePath ) sessionTable.Set( "ActiveScenePath", inActiveScenePath->string() );

    return builder.SaveToFile( inPath );
}

asge::BoolResult LoadEditorSession(
    std::filesystem::path const& inPath,
    std::optional<std::filesystem::path>& outProjectPath,
    std::optional<std::filesystem::path>& outActiveScenePath ) noexcept
{
    auto parseResult = asge::formats::toml::Parse( inPath );
    if ( !parseResult ) return asge::BoolResult::Err( parseResult.Error() );
    asge::formats::toml::TOMLTableView const doc( parseResult.Value() );

    if ( !doc.HasTable( "Session" ) ) return asge::BoolResult::Ok();
    auto const sessionTable = doc.GetTable( "Session" ).Value();

    if ( auto const path = sessionTable.Get<std::string>( "ProjectPath", {} ); !path.empty() )
    {
        outProjectPath = std::filesystem::path( path );
    }
    if ( auto const path = sessionTable.Get<std::string>( "ActiveScenePath", {} ); !path.empty() )
    {
        outActiveScenePath = std::filesystem::path( path );
    }

    return asge::BoolResult::Ok();
}

CppProjectInput CppInputFor( Project const& inProject, asge::filesystem::VirtualFileSystem const& inVfs )
{
    CppProjectInput input;
    input.m_ProjectFile = inProject.m_FilePath;
    for ( auto const& scene : inProject.m_Scenes ) input.m_Scenes.push_back( { scene.m_Name, scene.m_Path, scene.m_Kind, scene.m_Layers } );
    for ( auto const& mount : inVfs.ListMounts() ) input.m_MountDirs.push_back( mount.m_RealDirectory );
    input.m_QuestSet = inProject.m_QuestSet;
    input.m_CollisionLayers.assign( inProject.m_CollisionLayers.begin(), inProject.m_CollisionLayers.end() );
    return input;
}

void SyncCppProject( Project const& inProject, asge::filesystem::VirtualFileSystem const& inVfs ) noexcept
{
    if ( !IsCppProjectLinked( inProject.m_FilePath ) ) return;
    if ( auto result = UpdateCppProject( CppInputFor( inProject, inVfs ) ); !result ) result.LogError();
    else LOG_INFO( "C++ project updated: ", CppProjectDir( inProject.m_FilePath ).string() );
}
