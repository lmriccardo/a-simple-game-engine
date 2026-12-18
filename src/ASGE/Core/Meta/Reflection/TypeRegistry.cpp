#include "TypeRegistry.hpp"

namespace asge::reflection
{

TypeInfo const* TypeRegistry::Find( std::string_view inName ) const noexcept
{
    auto it = m_TypeIdLookup.find( inName );
    return it == m_TypeIdLookup.end() ? nullptr : Find( it->second );
}

TypeInfo const* TypeRegistry::Find( rtti::TypeId inTypeId ) const noexcept
{
    auto it = m_TypeInfoLookup.find( inTypeId );
    return it == m_TypeInfoLookup.end() ? nullptr : &it->second;
}

Result<TypeInfo const*> TypeRegistry::RegisterType( TypeInfo const& inInfo )
{
    using Ret = Result<TypeInfo const*>;
    using errors::ReflectionError;

    if ( auto const* stored = Find( inInfo.m_TypeId ) )
    {
        if ( stored->m_Name == inInfo.m_Name ) return Ret::Ok( stored );
        return Ret::Err( make_error_code( ReflectionError::TypeIdCollision ),
            str::String( inInfo.m_Name ) );
    }

    if ( Find( inInfo.m_Name ) ) return Ret::Err(
        make_error_code( ReflectionError::TypeNameTaken ), str::String( inInfo.m_Name ) );

    m_TypeIdLookup.emplace( str::String( inInfo.m_Name ), inInfo.m_TypeId );
    return Ret::Ok( &m_TypeInfoLookup.emplace( inInfo.m_TypeId, inInfo ).first->second );
}

bool TypeRegistry::UnregisterType( rtti::TypeId inId )
{
    auto it = m_TypeInfoLookup.find( inId );
    if ( it == m_TypeInfoLookup.end() ) return false;
    m_TypeIdLookup.erase( str::String( it->second.m_Name ) );
    m_TypeInfoLookup.erase( it );
    return true;
}

Result<TypeInfo const*> RecordingRegistry::RegisterType( TypeInfo const& inInfo )
{
    bool const existed = m_Target.Find( inInfo.m_TypeId ) != nullptr;
    auto r = m_Target.RegisterType( inInfo );
    if ( r && !existed ) m_Added.push_back( inInfo.m_TypeId );
    return r;
}

} // namespace asge::reflection
