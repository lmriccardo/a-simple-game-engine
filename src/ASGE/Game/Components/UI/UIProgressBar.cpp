#include "UIProgressBar.hpp"
#include <ASGE/Core/Math/Scalar.hpp>

void asge::game::components::Step(UIProgressBar &inBar, float inStep) noexcept
{
    if ( inBar.m_IsAtMax ) return;

    float const prevVal = inBar.m_CurrValue;
    float const newVal = math::Clamp( prevVal + inStep, inBar.m_Min, inBar.m_Max );
    if ( newVal == prevVal ) return;

    inBar.m_CurrValue = newVal;

    if ( newVal >= inBar.m_Max )
    {
        inBar.m_OnMaxReached.Emit( inBar.m_Max );
        inBar.m_IsAtMax = true;
        return;
    }

    inBar.m_OnValueChange.Emit( inBar.m_CurrValue );
}

void asge::game::components::Step(UIProgressBar &inBar) noexcept
{
    Step( inBar, inBar.m_DefaultStep );
}
