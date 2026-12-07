#pragma once

#include <ASGE/Core/Errors.hpp>

namespace asge::errors
{

/** @brief Errors returned by the reflection layer (FieldInfo and friends). */
enum class ReflectionError
{
    FieldInfo_NoMatchingType, // Requested type differs from the field's
    FieldInfo_WrongOwner,     // Object is not the field's declaring class
};

/** @brief Message text for e, used by the registered error category. */
inline str::String ToErrorString(ReflectionError e) noexcept
{
    switch ( e )
    {
    case ReflectionError::FieldInfo_NoMatchingType: return "no matching type for field";
    case ReflectionError::FieldInfo_WrongOwner: return "wrong owner for field";
    }
    return "unknown reflection error";
}

}

REGISTER_ASGE_ERROR( asge::errors::ReflectionError, "asge.meta.reflection" )