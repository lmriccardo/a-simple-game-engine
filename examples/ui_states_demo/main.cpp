#include "Game.hpp"
#include <ASGE/Application/Application.hpp>

int main(int, char**)
{
    LOG_INSTANCE().SetLogLevel(asge::logger::LogLevel::Debug);
    LOG_INFO("Hover and click the two buttons; press SPACE to disable/enable them.");

    asge::Application<UIStatesDemoGame> app(asge::ApplicationConfig{
        .s_Width = 640, .s_Height = 360, .s_Title = "ASGE - UI States Demo"
    });
    app.Run();
    return 0;
}
