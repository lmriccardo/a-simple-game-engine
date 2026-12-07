#include "QuestEventRegistry.hpp"

asge::game::quest::QuestEventRegistry::QuestEventRegistry(asge::events::EventBus &inBus)
: m_EventBus( inBus ), m_Alive( std::make_shared<char>() )
{}