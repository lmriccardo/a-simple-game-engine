// Built several times; ASGE_TEST_* picks how each module behaves
#include <string>

#include <ASGE/Core/Meta/Reflection/Module.hpp>

namespace module_test
{
struct Quest     { int m_Reward{}; std::string m_Title{ "untitled" }; };
struct BossQuest : Quest { float m_Rage{}; };
struct Extra     { bool m_On{ true }; };
}

ASGE_REFLECT( module_test::Quest, &T::m_Reward, &T::m_Title );
ASGE_REFLECT_DERIVED( module_test::BossQuest, module_test::Quest, &T::m_Rage );
ASGE_REFLECT( module_test::Extra, &T::m_On );

#if defined( ASGE_TEST_GOOD )
ASGE_MODULE( registry )
{
    return registry.Register<module_test::Quest>() && registry.Register<module_test::BossQuest>();
}
#elif defined( ASGE_TEST_EXTRA )
ASGE_MODULE( registry )
{
    return static_cast<bool>( registry.Register<module_test::Extra>() );
}
#elif defined( ASGE_TEST_FAILING )
ASGE_MODULE( registry )
{
    (void)registry.Register<module_test::Extra>();
    return false;
}
#elif defined( ASGE_TEST_WRONG_ABI )
ASGE_MODULE_EXPORT std::uint64_t asge_module_abi() { return 0; }
ASGE_MODULE_EXPORT bool asge_register_types( asge::reflection::ITypeRegistry& ) { return true; }
#else
ASGE_MODULE_EXPORT void unrelated() {}
#endif
