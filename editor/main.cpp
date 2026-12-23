#include "App/EditorApp.hpp"

int main(int, char**)
{
    EditorState state;
    if ( !InitEditor( state ) ) return 1;
    while ( state.m_Running ) RunFrame( state );
    ShutdownEditor( state );
    return 0;
}
