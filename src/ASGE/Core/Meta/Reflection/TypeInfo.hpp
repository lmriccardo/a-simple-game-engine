#pragma once

#include <new>

#include "Reflect.hpp"

namespace asge::reflection
{

/** @brief Runtime description of a reflected class: fields, ancestors and lifecycle. */
struct TypeInfo
{
    using LifecycleFn = void (*)( void* );

    std::string_view                m_Name;      // Qualified type name
    rtti::TypeId                    m_TypeId;    // TypeIdOf the class
    std::size_t                     m_Alignment; // alignof the class
    std::size_t                     m_Size;      // sizeof the class
    std::span<FieldInfo const>      m_OwnFields; // Declared by the class
    std::span<InheritedField const> m_Inherited; // Declared by ancestors
    std::span<rtti::TypeId const>   m_Ancestors; // Every ancestor's id
    LifecycleFn                     m_Construct; // Default-constructs in place
    LifecycleFn                     m_Destroy;   // Destroys in place

    /** @brief True if inId is this class or one of its ancestors. */
    [[nodiscard]] bool IsA( rtti::TypeId inId ) const noexcept;

    /** @brief Number of own and inherited fields. */
    [[nodiscard]] std::size_t FieldCount() const noexcept
    {
        return m_OwnFields.size() + m_Inherited.size();
    }

    /** @brief Own fields first, then inherited ones; empty FieldRef if out of range. */
    [[nodiscard]] FieldRef FieldAt( std::size_t i ) const noexcept;

    /** @brief First field named inName, own ones first; empty FieldRef if none. */
    [[nodiscard]] FieldRef GetField( std::string_view inName ) const noexcept;

    /**
     * @brief Default-constructs a new object on the heap.
     *
     * Release it with Destroy().
     */
    [[nodiscard]] ObjectRef Construct() const;

    /**
     * @brief Destroys an object made by Construct().
     *
     * Fails with NullObject or WrongObjectType, leaving the object alone.
     */
    BoolResult Destroy( ObjectRef inObj ) const;
};

/** @brief Builds the TypeInfo of a reflected, default-constructible class. */
template<HasReflector T>
[[nodiscard]] TypeInfo MakeTypeInfo()
{
    return TypeInfo {
        .m_Name      = rtti::TypeName<T>(),
        .m_TypeId    = rtti::TypeIdOf<T>(),
        .m_Alignment = alignof(T),
        .m_Size      = sizeof(T),
        .m_OwnFields = [] {
            if constexpr ( HasReflectorFields<T> ) return FieldInfoOf<T>();
            else return std::span<FieldInfo const>{};
        }(),
        .m_Inherited = InheritedFieldsOf<T>(),
        .m_Ancestors = AncestorIdsOf<T>(),
        .m_Construct = []( void* where ){ ::new (where) T{}; },
        .m_Destroy   = []( void* obj ){ static_cast<T*>( obj )->~T(); }
    };
}

} // namespace asge::reflection
