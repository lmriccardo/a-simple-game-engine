#include "Path.hpp"

#include <algorithm>

void asge::game::components::RebuildPath(Path &inPath) noexcept
{
    inPath.m_Path = math::CatmullRomSpline( inPath.m_Waypoints, inPath.m_Resolution, inPath.m_Linear );
}
