#include "Game.hpp"
#include <ASGE/Application/Application.hpp>

int main(int, char**)
{
    LOG_INSTANCE().SetLogLevel(asge::logger::LogLevel::Debug);

    asge::Application<TextDemoGame> app(asge::ApplicationConfig{});
    app.Run();
    return 0;
}
