#pragma once

#include <ASGE/Core/Errors.hpp>

namespace asge::errors
{

// ---------------------------------------------------------------------------------------------
// ASSET LOADING ERRORS
// ---------------------------------------------------------------------------------------------

enum class AssetError
{
    ScenePrefab_AtLeastOneEntity,
    ScenePrefab_TooManyRoots,
    ScenePrefab_MissingRootEntity,
    ScenePrefab_UnresolvedRootEntity,
    ScenePrefab_RootNotFirst
};

BEGIN_ASGE_TOSTRING(AssetError)
    ASGE_TOSTRING_CASE(ScenePrefab_AtLeastOneEntity, "at least one entity must be defined in the prefab")
    ASGE_TOSTRING_CASE(ScenePrefab_TooManyRoots, "too many root entities")
    ASGE_TOSTRING_CASE(ScenePrefab_MissingRootEntity, "missing root entity in the scene prefab")
    ASGE_TOSTRING_CASE(ScenePrefab_UnresolvedRootEntity, "unresolved root entity with Id 0")
    ASGE_TOSTRING_CASE(ScenePrefab_RootNotFirst, "the root entity must be the first entity, with Id 0")
END_ASGE_TOSTRING

}

REGISTER_ASGE_ERROR(asge::errors::AssetError, "asge.asset")