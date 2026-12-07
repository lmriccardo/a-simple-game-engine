#pragma once

#include <ASGE/Core/Errors.hpp>

BEGIN_ASGE_ERROR_NS

enum class QuestError
{
    Registry_EventAlreadyExists, // Event name is already registered
    Registry_FieldOwnerMismatch, // A field does not belong to the event type
    Registry_DuplicateFieldName, // Two fields of one event share a name
};

BEGIN_ASGE_TOSTRING(QuestError)
    ASGE_TOSTRING_CASE(Registry_EventAlreadyExists, "quest event is already registered")
    ASGE_TOSTRING_CASE(Registry_FieldOwnerMismatch, "quest event field does not belong to the event type")
    ASGE_TOSTRING_CASE(Registry_DuplicateFieldName, "quest event has two fields with the same name")
END_ASGE_TOSTRING

END_ASGE_ERRORS_NS

REGISTER_ASGE_ERROR( asge::errors::QuestError, "asge.game.quest" )