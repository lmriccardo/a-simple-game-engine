#include "Project/EntityGroups.hpp"

#include <algorithm>
#include <system_error>

#include <ASGE/Core/Formats/TOML/TOML_Builder.hpp>
#include <ASGE/Core/Formats/TOML/TOML_Parser.hpp>

namespace
{

std::unordered_map<std::string, EntityGroupList> g_Groups;

}

EntityGroupList& GroupsFor( std::string const& inScenePath ) noexcept
{
    return g_Groups[inScenePath];
}

void ClearAllGroups() noexcept
{
    g_Groups.clear();
}

void RenameGroupScene( std::string const& inOldScenePath, std::string const& inNewScenePath ) noexcept
{
    if ( inOldScenePath == inNewScenePath ) return;

    auto node = g_Groups.extract( inOldScenePath );
    if ( node.empty() ) return;

    g_Groups.insert_or_assign( inNewScenePath, std::move( node.mapped() ) );
}

void RemapGroupMembers(
    EntityGroupList& ioGroups, std::unordered_map<asge::ecs::Entity, asge::ecs::Entity> const& inRestored ) noexcept
{
    std::erase_if( ioGroups, [&]( EntityGroup const& inGroup )
    {
        return inGroup.m_Parent != asge::ecs::Entity::Null() && !inRestored.contains( inGroup.m_Parent );
    } );

    for ( auto& group : ioGroups )
    {
        if ( group.m_Parent != asge::ecs::Entity::Null() ) group.m_Parent = inRestored.at( group.m_Parent );

        std::vector<asge::ecs::Entity> remapped;
        for ( auto member : group.m_Members )
        {
            if ( auto it = inRestored.find( member ); it != inRestored.end() ) remapped.push_back( it->second );
        }
        group.m_Members = std::move( remapped );
    }
}

std::filesystem::path GroupsFilePath( std::filesystem::path const& inScenePath ) noexcept
{
    return std::filesystem::path( inScenePath.string() + ".groups" );
}

asge::BoolResult SaveGroupsFile(
    std::filesystem::path const& inScenePath, EntityGroupList const& inGroups,
    asge::game::scene::SaveContext const& inCtx ) noexcept
{
    auto const path = GroupsFilePath( inScenePath );

    if ( inGroups.empty() )
    {
        std::error_code ec;
        std::filesystem::remove( path, ec );
        return asge::BoolResult::Ok();
    }

    asge::formats::toml::TOMLBuilder builder;
    for ( auto const& group : inGroups )
    {
        int parentId = -1;
        if ( group.m_Parent != asge::ecs::Entity::Null() )
        {
            parentId = inCtx.Resolve( group.m_Parent );
            if ( parentId < 0 ) continue; // its parent isn't in the saved scene, so neither can the group be
        }

        std::vector<int> ids;
        for ( auto member : group.m_Members )
        {
            if ( int const id = inCtx.Resolve( member ); id >= 0 ) ids.push_back( id );
        }

        auto table = builder.ArrayTable( "Group" );
        table.Set( "Name", group.m_Name );
        if ( parentId >= 0 ) table.Set( "Parent", parentId );
        if ( !ids.empty() ) table.SetArray( "Members", ids );
    }

    return builder.SaveToFile( path );
}

EntityGroupList LoadGroupsFile(
    std::filesystem::path const& inScenePath, asge::game::scene::LoadContext const& inCtx ) noexcept
{
    EntityGroupList groups;

    auto const path = GroupsFilePath( inScenePath );
    std::error_code ec;
    if ( !std::filesystem::exists( path, ec ) ) return groups;

    auto parsed = asge::formats::toml::Parse( path );
    if ( !parsed ) return groups;
    asge::formats::toml::TOMLTableView const doc( parsed.Value() );

    for ( int i = 0;; ++i )
    {
        auto table = doc.GetTable( "Group", i );
        if ( !table ) break;

        EntityGroup group;
        group.m_Name = table.Value().Get<std::string>( "Name", std::string{} );

        int const parentId = table.Value().Get<int>( "Parent", -1 );
        if ( parentId >= 0 )
        {
            group.m_Parent = inCtx.Resolve( parentId );
            if ( group.m_Parent == asge::ecs::Entity::Null() ) continue; // its parent no longer resolves
        }

        for ( int id : table.Value().GetArray<int>( "Members" ) )
        {
            if ( auto entity = inCtx.Resolve( id ); entity != asge::ecs::Entity::Null() ) group.m_Members.push_back( entity );
        }
        groups.push_back( std::move( group ) );
    }

    return groups;
}
