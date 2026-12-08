#pragma once

#include <ASGE/Core/Errors.hpp>

BEGIN_ASGE_ERROR_NS

enum class QuestError
{
    // -----------------------------------
    // QUEST EVENT REGISTRY ERRORS
    // -----------------------------------
    Registry_EventAlreadyExists, // Event name is already registered
    Registry_FieldOwnerMismatch, // A field does not belong to the event type
    Registry_DuplicateFieldName, // Two fields of one event share a name

    // -----------------------------------
    // QUEST LOADER ERRORS
    // -----------------------------------
    Loader_InvalidXmlNodeName, // Invalid XML Node name
    Loader_RequiredAttributeNotFound, // A required attribute is not found
    Loader_InvalidChildName, // Invalid Child name for a node
    Loader_InvalidAttributeValue, // An attribute value cannot be converted
    Loader_DuplicateId,           // Two stages or two objectives share an id
    Loader_UnknownStage,          // A next names a stage that does not exist
    Loader_NoFinalStage,          // No stage is marked final
    Loader_UnknownEvent,          // An objective type is not a registered event
    Loader_UnknownEventField,     // A filter names a field the event does not expose
};

BEGIN_ASGE_TOSTRING(QuestError)
    ASGE_TOSTRING_CASE(Registry_EventAlreadyExists, "quest event is already registered")
    ASGE_TOSTRING_CASE(Registry_FieldOwnerMismatch, "quest event field does not belong to the event type")
    ASGE_TOSTRING_CASE(Registry_DuplicateFieldName, "quest event has two fields with the same name")
    ASGE_TOSTRING_CASE(Loader_InvalidXmlNodeName,   "invalid XML node name")
    ASGE_TOSTRING_CASE(Loader_RequiredAttributeNotFound, "required attribute not found")
    ASGE_TOSTRING_CASE(Loader_InvalidChildName, "invalid child name for a node")
    ASGE_TOSTRING_CASE(Loader_InvalidAttributeValue, "invalid attribute value")
    ASGE_TOSTRING_CASE(Loader_DuplicateId,           "duplicate stage or objective id")
    ASGE_TOSTRING_CASE(Loader_UnknownStage,          "next refers to an unknown stage")
    ASGE_TOSTRING_CASE(Loader_NoFinalStage,          "quest has no final stage")
    ASGE_TOSTRING_CASE(Loader_UnknownEvent,          "objective type is not a registered quest event")
    ASGE_TOSTRING_CASE(Loader_UnknownEventField,     "filter field is not exposed by the quest event")
END_ASGE_TOSTRING

END_ASGE_ERRORS_NS

REGISTER_ASGE_ERROR( asge::errors::QuestError, "asge.game.quest" )