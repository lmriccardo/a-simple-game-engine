#include "Game.hpp"
#include <ASGE/Application/Application.hpp>

int main(int, char**)
{
    LOG_INSTANCE().SetLogLevel(asge::logger::LogLevel::Debug);

    asge::Application<SceneDemoGame> app(asge::ApplicationConfig{ .s_Title = "ASGE - Scene Demo" });
    app.Run();
    return 0;
}
