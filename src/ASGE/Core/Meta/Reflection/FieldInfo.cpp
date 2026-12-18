#include "FieldInfo.hpp"

namespace asge::reflection
{

Result<void const*> FieldInfo::Address( ConstObjectRef inRef ) const
{
    using Ret = Result<void const*>;
    using errors::ReflectionError;

    if ( !inRef.m_Ptr ) return Ret::Err( make_error_code( ReflectionError::NullObject ), m_Name );
    if ( inRef.m_Type != m_Owner ) return Ret::Err(
        make_error_code( ReflectionError::WrongObjectType ), m_Name );

    return Ret::Ok( m_Get( const_cast<void*>( inRef.m_Ptr ) ) );
}

Result<void const*> FieldRef::Address( ConstObjectRef inRef ) const
{
    using Ret = Result<void const*>;
    using errors::ReflectionError;

    if ( !m_Info ) return Ret::Err( make_error_code( ReflectionError::EmptyField ) );

    auto fail = [this]( ReflectionError inError ) {
        return Ret::Err( make_error_code( inError ), m_Info->Name() );
    };
    if ( !inRef.m_Ptr ) return fail( ReflectionError::NullObject );
    if ( inRef.m_Type != m_ObjType ) return fail( ReflectionError::WrongObjectType );

    void* object = const_cast<void*>( inRef.m_Ptr );
    if ( m_Upcast ) object = m_Upcast( object );
    return m_Info->Address( ConstObjectRef{ object, m_Info->Owner() } );
}

} // namespace asge::reflection
