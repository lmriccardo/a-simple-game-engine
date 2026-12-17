#pragma once

#include <ASGE/Core/Errors.hpp>

namespace asge::errors
{

/** @brief Errors returned by the reflection layer. */
enum class ReflectionError
{
    EmptyField = 1,  // The FieldRef refers to no field
    NullObject,      // The object reference is null
    WrongObjectType, // The object is not of the expected class
    WrongFieldType,  // Requested type differs from the field's
    TypeNameTaken,   // Another type is registered under that name
    TypeIdCollision, // Another type is registered under that id
};

/** @brief Errors returned when loading a module. */
enum class ModuleError
{
    CopyFailed = 1,     // The file could not be copied for loading
    OpenFailed,         // Not a loadable library
    MissingEntryPoint,  // The module exports are missing
    AbiMismatch,        // Built against another engine version or build type
    RegistrationFailed, // The entry point rejected the load
};

/** @brief Message text for e, used by the registered error category. */
BEGIN_ASGE_TOSTRING(ReflectionError)
    ASGE_TOSTRING_CASE(EmptyField, "no such field")
    ASGE_TOSTRING_CASE(NullObject, "null object")
    ASGE_TOSTRING_CASE(WrongObjectType, "wrong object type")
    ASGE_TOSTRING_CASE(WrongFieldType, "wrong field type")
    ASGE_TOSTRING_CASE(TypeNameTaken, "type name already registered")
    ASGE_TOSTRING_CASE(TypeIdCollision, "type id already registered")
END_ASGE_TOSTRING

/** @brief Message text for e, used by the registered error category. */
BEGIN_ASGE_TOSTRING(ModuleError)
    ASGE_TOSTRING_CASE(CopyFailed, "could not copy the module")
    ASGE_TOSTRING_CASE(OpenFailed, "could not open the module")
    ASGE_TOSTRING_CASE(MissingEntryPoint, "not an ASGE module")
    ASGE_TOSTRING_CASE(AbiMismatch, "module built for another engine version or build type")
    ASGE_TOSTRING_CASE(RegistrationFailed, "module registration failed")
END_ASGE_TOSTRING

}

REGISTER_ASGE_ERROR( asge::errors::ReflectionError, "asge.meta.reflection" )
REGISTER_ASGE_ERROR( asge::errors::ModuleError, "asge.meta.module" )
