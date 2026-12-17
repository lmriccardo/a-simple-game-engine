#include "TypeInfo.hpp"

namespace asge::reflection
{

bool TypeInfo::IsA( rtti::TypeId inId ) const noexcept
{
    if ( inId == m_TypeId ) return true;
    for ( rtti::TypeId a : m_Ancestors ) if ( a == inId ) return true;
    return false;
}

FieldRef TypeInfo::FieldAt( std::size_t i ) const noexcept
{
    if ( i < m_OwnFields.size() ) return { &m_OwnFields[i], m_TypeId, nullptr };
    i -= m_OwnFields.size();
    if ( i < m_Inherited.size() ) return {
        m_Inherited[i].m_Info, m_TypeId, m_Inherited[i].m_Upcast };
    return {};
}

FieldRef TypeInfo::GetField( std::string_view inName ) const noexcept
{
    for ( std::size_t i = 0; i < FieldCount(); ++i )
        if ( FieldRef f = FieldAt( i ); f.m_Info->Name() == inName ) return f;
    return {};
}

ObjectRef TypeInfo::Construct() const
{
    void* ptr = ::operator new( m_Size, std::align_val_t{ m_Alignment } );
    try { m_Construct( ptr ); }
    catch ( ... )
    {
        ::operator delete( ptr, std::align_val_t{ m_Alignment } );
        throw;
    }
    return { ptr, m_TypeId };
}

BoolResult TypeInfo::Destroy( ObjectRef inObj ) const
{
    using errors::ReflectionError;
    auto fail = [this]( ReflectionError inError ) {
        return BoolResult::Err( make_error_code( inError ), str::String( m_Name ) );
    };

    if ( !inObj.m_Ptr ) return fail( ReflectionError::NullObject );
    if ( inObj.m_Type != m_TypeId ) return fail( ReflectionError::WrongObjectType );

    m_Destroy( inObj.m_Ptr );
    ::operator delete( inObj.m_Ptr, std::align_val_t{ m_Alignment } );
    return BoolResult::Ok();
}

} // namespace asge::reflection
