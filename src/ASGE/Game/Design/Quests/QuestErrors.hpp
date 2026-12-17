#pragma once

#include <ASGE/Core/Errors.hpp>

BEGIN_ASGE_ERROR_NS

enum class QuestError
{
    // -----------------------------------
    // QUEST EVENT REGISTRY ERRORS
    // -----------------------------------
    Registry_EventAlreadyExists, // Event name is already registered
    Registry_DuplicateFieldName, // Two fields of one event share a name
    Registry_CommandAlreadyExists,       // An action or condition name is already registered

    // -----------------------------------
    // QUEST LOADER ERRORS
    // -----------------------------------
    Loader_InvalidXmlNodeName,           // Invalid XML Node name
    Loader_RequiredAttributeNotFound,    // A required attribute is not found
    Loader_InvalidChildName,             // Invalid Child name for a node
    Loader_InvalidAttributeValue,        // An attribute value cannot be converted
    Loader_DuplicateId,                  // Two stages or two objectives share an id
    Loader_UnknownStage,                 // A next names a stage that does not exist
    Loader_NoFinalStage,                 // No stage is marked final
    Loader_UnknownEvent,                 // An objective type is not a registered event
    Loader_UnknownEventField,            // A filter names a field the event does not expose
    Loader_NoInitialStage,               // No stage is marked initial
    Loader_MultipleInitialStages,        // More than one stage is marked initial
    Loader_InitialStageIsFinal,          // A stage is both initial and final
    Loader_FinalStageHasNext,            // A final stage names a next stage
    Loader_FinalStageHasObjectives,      // A final stage has objectives
    Loader_StageHasNoNext,               // A non-final stage has no next stage
    Loader_StageHasNoRequiredObjectives, // A non-final stage has no non-optional objective
    Loader_StageCycle,                   // Following next from the initial stage loops
    Loader_InvalidFilterValue,           // A filter value is rejected by its field's filter type
    Loader_MultipleFlagsetDefined,       // Two flagset has been defined in the XML
    Loader_InvalidQuestName,             // The quest name is not registered
    Loader_InvalidFlagName,              // Invalid flag name
    Loader_InvalidActionName,            // Invalid action name
    Loader_UnknownCondition,             // A condition is not registered
    Loader_InvalidConditionGroup,        // A transition or group is empty, or a Not has several children
    Loader_FinalStageHasTransitions,     // A final stage has transitions
    Loader_InvalidArgument,              // An argument the action or condition does not take

    // -----------------------------------
    // QUEST MANAGER ERRORS
    // -----------------------------------
    Manager_DuplicatedQuestId,  // Two quest definitions share an id
    Manager_NoSuchQuest,        // There is no such registered quest id 
    Manager_LockedQuest,        // The quest is locked
    Manager_InvalidSave,        // Saved quest progress is malformed or does not fit the quest
};

BEGIN_ASGE_TOSTRING(QuestError)
    ASGE_TOSTRING_CASE(Registry_EventAlreadyExists,         "quest event is already registered")
    ASGE_TOSTRING_CASE(Registry_DuplicateFieldName,         "quest event has two fields with the same name")
    ASGE_TOSTRING_CASE(Registry_CommandAlreadyExists,       "quest action or condition is already registered")

    ASGE_TOSTRING_CASE(Loader_InvalidXmlNodeName,           "invalid XML node name")
    ASGE_TOSTRING_CASE(Loader_RequiredAttributeNotFound,    "required attribute not found")
    ASGE_TOSTRING_CASE(Loader_InvalidChildName,             "invalid child name for a node")
    ASGE_TOSTRING_CASE(Loader_InvalidAttributeValue,        "invalid attribute value")
    ASGE_TOSTRING_CASE(Loader_DuplicateId,                  "duplicate stage or objective id")
    ASGE_TOSTRING_CASE(Loader_UnknownStage,                 "next refers to an unknown stage")
    ASGE_TOSTRING_CASE(Loader_NoFinalStage,                 "quest has no final stage")
    ASGE_TOSTRING_CASE(Loader_UnknownEvent,                 "objective type is not a registered quest event")
    ASGE_TOSTRING_CASE(Loader_UnknownEventField,            "filter field is not exposed by the quest event")
    ASGE_TOSTRING_CASE(Loader_NoInitialStage,               "quest has no initial stage")
    ASGE_TOSTRING_CASE(Loader_MultipleInitialStages,        "quest has more than one initial stage")
    ASGE_TOSTRING_CASE(Loader_InitialStageIsFinal,          "a stage cannot be both initial and final")
    ASGE_TOSTRING_CASE(Loader_FinalStageHasNext,            "a final stage cannot have a next stage")
    ASGE_TOSTRING_CASE(Loader_FinalStageHasObjectives,      "a final stage cannot have objectives")
    ASGE_TOSTRING_CASE(Loader_StageHasNoNext,               "a non-final stage must have a next stage")
    ASGE_TOSTRING_CASE(Loader_StageHasNoRequiredObjectives, "a non-final stage needs at least one required objective")
    ASGE_TOSTRING_CASE(Loader_StageCycle,                   "following next from the initial stage loops")
    ASGE_TOSTRING_CASE(Loader_InvalidFilterValue,           "filter value is not valid for its field type")
    ASGE_TOSTRING_CASE(Loader_MultipleFlagsetDefined,       "multiple flagsets in the same file")
    ASGE_TOSTRING_CASE(Loader_InvalidQuestName,             "quest name not registered")
    ASGE_TOSTRING_CASE(Loader_InvalidFlagName,              "unregistered flag name")
    ASGE_TOSTRING_CASE(Loader_InvalidActionName,            "unregistered action name")
    ASGE_TOSTRING_CASE(Loader_UnknownCondition,             "unregistered condition name")
    ASGE_TOSTRING_CASE(Loader_InvalidConditionGroup,        "wrong number of conditions")
    ASGE_TOSTRING_CASE(Loader_FinalStageHasTransitions,     "a final stage cannot have transitions")
    ASGE_TOSTRING_CASE(Loader_InvalidArgument,              "argument is unknown or its value is not valid")
    
    ASGE_TOSTRING_CASE(Manager_DuplicatedQuestId,           "duplicated quest id")
    ASGE_TOSTRING_CASE(Manager_NoSuchQuest,                 "no such quest id")
    ASGE_TOSTRING_CASE(Manager_LockedQuest,                 "this quest is locked")
    ASGE_TOSTRING_CASE(Manager_InvalidSave,                 "saved quest progress is invalid")
END_ASGE_TOSTRING

END_ASGE_ERRORS_NS

REGISTER_ASGE_ERROR( asge::errors::QuestError, "asge.game.quest" )