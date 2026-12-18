#pragma once

#include <memory>
#include <span>
#include <type_traits>

#include <ASGE/Core/Meta/RTTI/RTTI.hpp>
#include <ASGE/Core/Strings.hpp>
#include <ASGE/Core/Traits.hpp>

#include "ReflectionErrors.hpp"

namespace asge::reflection
{

/**
 * @brief A non-owning, type-erased reference to an object that remembers its type.
 *
 * Built with MakeRef; must not outlive the object.
 */
template<typename VoidT>
struct BasicObjectRef
{
    VoidT*       m_Ptr;  // The object
    rtti::TypeId m_Type; // TypeIdOf its static type

    /** @brief A mutable reference converts to a const one. */
    operator BasicObjectRef<void const>() const noexcept
    requires ( !std::is_const_v<VoidT> )
    {
        return { m_Ptr, m_Type };
    }
};

using ObjectRef      = BasicObjectRef<void>;
using ConstObjectRef = BasicObjectRef<void const>;

/** @brief Refers to inObj, as a ConstObjectRef if inObj is const. */
template<typename T>
[[nodiscard]] auto MakeRef( T& inObj ) noexcept
{
    using VoidT = std::conditional_t< std::is_const_v<T>, void const, void >;
    return BasicObjectRef<VoidT>{ std::addressof( inObj ), rtti::TypeIdOf<T>() };
}

/** @brief One attribute attached to a field: its type and a pointer to its static value. */
struct AttrEntry
{
    rtti::TypeId m_Type;  // TypeIdOf the attribute
    void const*  m_Value; // The attribute; static lifetime
};

/** @brief Stock attribute: tools should not offer the field. */
struct Hidden {};

/**
 * @brief Stock attribute: the field holds a number between m_Min and m_Max.
 *
 * T must be the field's exact type; Field() rejects any other at compile time.
 */
template<typename T>
requires ( std::is_arithmetic_v<T> && !std::is_same_v<T, bool> )
struct Range
{
    T m_Min; // Lowest allowed value
    T m_Max; // Highest allowed value
};

/** @brief Whether attribute A may be attached to a member of type Member; true unless specialized. */
template<typename A, typename Member>
inline constexpr bool k_AttributeFits = true;

template<typename T, typename Member>
inline constexpr bool k_AttributeFits<Range<T>, Member> = std::is_same_v<T, Member>;

/** @brief Type-erased descriptor of one data member of a class. */
class FieldInfo
{
    str::String  m_Name;          // Field name
    rtti::TypeId m_Owner;         // Declaring class
    rtti::TypeId m_Type;          // Field type, cv stripped
    std::size_t  m_Size;          // sizeof the field
    void* ( *m_Get )( void* );    // Resolves the member on an owner object
    std::span<AttrEntry const> m_Attrs {}; // Attached attributes

    /** @brief Stores the parts Make() derived from a member pointer. */
    FieldInfo( str::StringView inName, rtti::TypeId inOwner, rtti::TypeId inType,
               std::size_t inSize, void* (*inGetter)( void* ) )
        : m_Name( inName ), m_Owner( inOwner ), m_Type( inType )
        , m_Size( inSize ), m_Get( inGetter )
    {}

public:
    /**
     * @brief Describes the data member Ptr, named after it unless inName is given.
     *
     * The owner is the declaring class: &Derived::m_Field inherited from Base is owned by Base.
     */
    template<auto Ptr>
    requires std::is_member_object_pointer_v<decltype(Ptr)>
    [[nodiscard]] static FieldInfo Make( str::StringView inName = rtti::MemberName<Ptr>() )
    {
        using Class  = traits::MemberClassT<decltype(Ptr)>;
        using Member = traits::MemberTypeT<decltype(Ptr)>;

        static_assert( !std::is_const_v<Member>, "const members are not supported" );

        return FieldInfo{
            inName,
            rtti::TypeIdOf<Class>(),
            rtti::TypeIdOf<Member>(),
            sizeof( Member ),
            []( void* p ) -> void* {
                return std::addressof( static_cast<Class*>( p )->*Ptr );
            }
        };
    }

    /**
     * @brief Describes the data member Ptr with attributes attached.
     *
     * inAttrs must outlive the field; ASGE_REFLECT passes static ones.
     */
    template<auto Ptr>
    [[nodiscard]] static FieldInfo Make(
        std::span<AttrEntry const> inAttrs, str::StringView inName = rtti::MemberName<Ptr>() )
    {
        FieldInfo info = Make<Ptr>( inName );
        info.m_Attrs = inAttrs;
        return info;
    }

    /** @brief The attribute of type A attached to the field; nullptr if none. */
    template<typename A>
    [[nodiscard]] A const* Attribute() const noexcept
    {
        for ( AttrEntry const& entry : m_Attrs )
            if ( entry.m_Type == rtti::TypeIdOf<A>() ) return static_cast<A const*>( entry.m_Value );
        return nullptr;
    }

    /** @brief True if an attribute of type A is attached. */
    template<typename A>
    [[nodiscard]] bool Has() const noexcept { return Attribute<A>() != nullptr; }

    /**
     * @brief Untyped address of the field inside inRef.
     *
     * Fails with NullObject, or WrongObjectType unless inRef is exactly the owner class.
     */
    [[nodiscard]] Result<void const*> Address( ConstObjectRef inRef ) const;

    /** @brief The name the field was registered under. */
    [[nodiscard]] str::String const& Name() const noexcept { return m_Name; }

    /** @brief TypeIdOf the field's type. */
    [[nodiscard]] rtti::TypeId Type() const noexcept { return m_Type; }

    /** @brief TypeIdOf the class that declares the field. */
    [[nodiscard]] rtti::TypeId Owner() const noexcept { return m_Owner; }

    /** @brief sizeof the field's type. */
    [[nodiscard]] std::size_t Size() const noexcept { return m_Size; }
};

/**
 * @brief A field as seen from a given class, own or inherited.
 *
 * Obtained from TypeInfo; empty (false) when the lookup failed. Error detail is the field name.
 */
struct FieldRef
{
    FieldInfo const* m_Info    { nullptr };   // The field
    rtti::TypeId     m_ObjType { 0 };         // Class the field is accessed through
    void* ( *m_Upcast )( void* ) = nullptr;   // Object -> declaring ancestor; null if own

    /** @brief True if this refers to a field. */
    explicit operator bool() const noexcept { return m_Info != nullptr; }

    /**
     * @brief Untyped address of the field inside inRef.
     *
     * Fails with EmptyField, NullObject or WrongObjectType.
     */
    [[nodiscard]] Result<void const*> Address( ConstObjectRef inRef ) const;

    /**
     * @brief Pointer to the field of inRef.
     *
     * Fails as Address() does, or with WrongFieldType.
     */
    template<typename T>
    [[nodiscard]] Result<T*> Get( ObjectRef inRef ) const
    {
        using Ret = Result<T*>;

        auto address = Address( inRef );
        if ( !address ) return Ret::Err( address.Error() );
        if ( rtti::TypeIdOf<T>() != m_Info->Type() ) return Ret::Err(
            make_error_code( errors::ReflectionError::WrongFieldType ), m_Info->Name() );

        return Ret::Ok( static_cast<T*>( const_cast<void*>( address.Value() ) ) );
    }

    /** @brief Read-only access to the field of inRef. */
    template<typename T>
    [[nodiscard]] Result<T const*> Get( ConstObjectRef inRef ) const
    {
        return Result<T const*>::From(
            Get<T>( ObjectRef{ const_cast<void*>( inRef.m_Ptr ), inRef.m_Type } ) );
    }

    /** @brief Assigns inValue to the field; fails as Get() does. */
    template<typename T>
    requires std::is_copy_assignable_v<T>
    [[nodiscard]] BoolResult Set( ObjectRef inRef, std::type_identity_t<T> const& inValue ) const
    {
        auto field = Get<T>( inRef );
        if ( !field ) return BoolResult::Err( field.Error() );
        *field.Value() = inValue;
        return BoolResult::Ok();
    }
};

} // namespace asge::reflection
