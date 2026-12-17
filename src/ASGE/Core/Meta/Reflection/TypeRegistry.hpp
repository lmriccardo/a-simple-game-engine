#pragma once

#include <unordered_map>
#include <vector>

#include "TypeInfo.hpp"

namespace asge::reflection
{

/** @brief Destination for type registrations. */
class ITypeRegistry
{
public:
    virtual ~ITypeRegistry() = default;

    /**
     * @brief Stores a copy of inInfo and returns it.
     *
     * Re-registering returns the stored one. Fails with TypeNameTaken or TypeIdCollision.
     */
    virtual Result<TypeInfo const*> RegisterType( TypeInfo const& inInfo ) = 0;

    /** @brief Registers the reflected class T. */
    template<typename T>
    Result<TypeInfo const*> Register() { return RegisterType( MakeTypeInfo<T>() ); }

    /** @brief Registers every class of a std::tuple; stops at the first failure. */
    template<typename Tuple>
    BoolResult RegisterAll()
    {
        return [this]<typename... Ts>( std::type_identity<std::tuple<Ts...>> )
        {
            auto result = BoolResult::Ok();
            [[maybe_unused]] auto const add = [&]<typename T>( std::type_identity<T> )
            {
                auto added = Register<T>();
                if ( !added ) result = BoolResult::Err( added.Error() );
                return static_cast<bool>( added );
            };
            (void)( add( std::type_identity<Ts>{} ) && ... );
            return result;
        }( std::type_identity<Tuple>{} );
    }
};

/**
 * @brief Owns the registered types, found by name or id.
 *
 * Returned pointers stay valid until that type is unregistered.
 */
class TypeRegistry final : public ITypeRegistry
{
    str::StringMapLookup<rtti::TypeId>         m_TypeIdLookup;   // Name -> id
    std::unordered_map<rtti::TypeId, TypeInfo> m_TypeInfoLookup; // Id -> info

public:
    /** @brief The type named inName; nullptr if not registered. */
    [[nodiscard]] TypeInfo const* Find( std::string_view inName ) const noexcept;

    /** @brief The type with id inTypeId; nullptr if not registered. */
    [[nodiscard]] TypeInfo const* Find( rtti::TypeId inTypeId ) const noexcept;

    Result<TypeInfo const*> RegisterType( TypeInfo const& inInfo ) override;

    /** @brief Removes the type with id inId; false if it was not registered. */
    bool UnregisterType( rtti::TypeId inId );
};

/**
 * @brief Forwards to a TypeRegistry and remembers which types it newly added.
 *
 * Lets a module unregister exactly its own types. Must not outlive the target.
 */
class RecordingRegistry final : public ITypeRegistry
{
    TypeRegistry&             m_Target; // Where types are stored
    std::vector<rtti::TypeId> m_Added;  // Newly added ids, in order

public:
    /** @brief Records registrations made into inTarget. */
    explicit RecordingRegistry( TypeRegistry& inTarget ) : m_Target( inTarget ) {}

    Result<TypeInfo const*> RegisterType( TypeInfo const& inInfo ) override;

    /** @brief Ids of the types this recorder added. */
    [[nodiscard]] std::vector<rtti::TypeId> const& Added() const noexcept { return m_Added; }
};

} // namespace asge::reflection
