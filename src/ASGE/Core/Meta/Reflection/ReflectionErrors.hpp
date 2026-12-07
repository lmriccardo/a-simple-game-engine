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
BEGIN_ASGE_TOSTRING(ReflectionError)
    ASGE_TOSTRING_CASE(FieldInfo_NoMatchingType, "no matching type for field")
    ASGE_TOSTRING_CASE(FieldInfo_WrongOwner, "wrong owner for field")
END_ASGE_TOSTRING

}

REGISTER_ASGE_ERROR( asge::errors::ReflectionError, "asge.meta.reflection" )