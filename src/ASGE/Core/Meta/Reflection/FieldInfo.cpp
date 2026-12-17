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

} // namespace asge::reflection
