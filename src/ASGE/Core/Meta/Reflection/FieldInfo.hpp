#pragma once

#include <span>

#include <ASGE/Core/Meta/RTTI/TypeInfo.hpp>
#include <ASGE/Core/Errors.hpp>
#include <ASGE/Core/Strings.hpp>
#include <ASGE/Core/Traits.hpp>

#include "ReflectionErrors.hpp"

namespace asge::reflect
{

/**
 * @brief A non-owning reference to an object that remembers its type.
 *
 * Captures the object's static type where it is still known, so FieldInfo
 * can check it instead of trusting a bare void pointer. The type is the
 * static one: a Derived seen through a Base& is recorded as Base, and a
 * pointer is recorded as the pointer type, not the object it points to.
 */
struct ObjectRef
{
    void const*  m_Ptr;  // The object
    rtti::TypeId m_Type; // TypeIdOf its static type

    /**
     * @brief Refers to inObj, recording rtti::TypeIdOf<T>.
     *
     * Implicit, so any object can be passed where an ObjectRef is expected.
     * Must not outlive inObj; binding a temporary is only safe within the call.
     */
    template<typename T>
    ObjectRef( T const& inObj )
        : m_Ptr( &inObj ), m_Type( rtti::TypeIdOf<T>() )
    {}
};

/**
 * @brief Reflection data for one data member of a class, type-checked on every read.
 *
 * Built with Make<&Class::m_Field>(name); stores the field name, the owner
 * and field type ids and a plain function pointer that resolves the member,
 * so it is a regular value that fits in a std::vector with fields of any
 * class. Reads go through ObjectRef: the object must be exactly the owner
 * class (no derived classes, no pointers), else the read fails with
 * FieldInfo_WrongOwner instead of reinterpreting memory.
 */
class FieldInfo
{
    str::String     m_Name;                     // Field name
    rtti::TypeId    m_Owner;                    // Declaring class
    rtti::TypeId    m_Type;                     // Field type, cv stripped
    void const*     (*m_Get)( void const* );    // Resolves the member on an owner object

    /**
     * @brief Stores the parts Make() derived from a member pointer.
     *
     * Private: only Make() can guarantee inGetter matches the two type ids.
     */
    FieldInfo(
        str::StringView inName, rtti::TypeId inObjectType,
        rtti::TypeId inMemberType, void const* (*inGetter)( void const* )
    ) : m_Name( inName ), m_Owner( inObjectType ), m_Type( inMemberType ), m_Get( inGetter )
    {}

public:
    /**
     * @brief Describes the data member Member under the name inName.
     *
     * Usage: FieldInfo::Make<&Player::m_Health>( "health" ). Only pointers
     * to data members are accepted. const/volatile are stripped from the
     * field type, so a `const int` member reads back with Get<int>(). The
     * owner is the class the member is declared in: a field inherited from
     * Base is owned by Base, even when named as &Derived::m_Field.
     */
    template<auto Member>
    requires std::is_member_object_pointer_v<decltype(Member)>
    static FieldInfo Make( str::StringView inName )
    {
        using Class = traits::MemberClassT<decltype(Member)>;
        using Field = std::remove_cv_t<traits::MemberTypeT<decltype(Member)>>;

        return { inName, rtti::TypeIdOf<Class>(), rtti::TypeIdOf<Field>(),
            []( void const* p ) -> void const* {
                return &( static_cast<Class const*>(p)->*Member );
            } };
    }

    /** @brief The name the field was registered under. */
    str::StringCRef Name()      const noexcept { return m_Name;  }

    /** @brief rtti::TypeIdOf the field's type, cv stripped. */
    rtti::TypeId    Type()      const noexcept { return m_Type;  }

    /** @brief rtti::TypeIdOf the class that declares the field. */
    rtti::TypeId    OwnerType() const noexcept { return m_Owner; }

    /**
     * @brief Returns a pointer to the field inside inObj, untyped.
     *
     * Fails with FieldInfo_WrongOwner unless inObj's static type is exactly
     * the owner class; derived objects must be passed as the owner type.
     * The pointer refers into inObj and is valid only as long as it is.
     */
    Result<void const*> Get( ObjectRef inObj ) const
    {
        if ( inObj.m_Type != m_Owner ) return Result<void const*>::Err(
            make_error_code( errors::ReflectionError::FieldInfo_WrongOwner ), m_Name );

        return Result<void const*>::Ok( m_Get( inObj.m_Ptr ) );
    }

    /**
     * @brief Returns a copy of the field's value in inObj, checked against T.
     *
     * cv/ref qualifiers on T are ignored. Fails with FieldInfo_NoMatchingType
     * if T is not exactly the field type (no conversions, e.g. int vs long),
     * then with FieldInfo_WrongOwner as the untyped Get(). Error detail is
     * the field name. T must be copyable.
     */
    template<typename T>
    Result<std::remove_cvref_t<T>> Get( ObjectRef inObj ) const
    {
        using U = std::remove_cvref_t<T>;
        if ( rtti::TypeIdOf<U>() != m_Type ) return Result<U>::Err(
            make_error_code( errors::ReflectionError::FieldInfo_NoMatchingType ), m_Name
        );
        auto ptr = Get( inObj );
        if ( !ptr ) return Result<U>::Err( ptr.Error() );
        return Result<U>::Ok( *static_cast<U const*>( ptr.Value() ) );
    }
};

/**
 * @brief True if every field in inFields is declared by ClassT.
 *
 * Exact match, like FieldInfo::Get: a field inherited from a base of ClassT
 * is owned by the base and fails. An empty span gives true.
 */
template<typename ClassT>
bool AllFieldInfoMatchOwner( std::span<FieldInfo const> inFields ) noexcept
{
    for ( auto const& field : inFields )
    {
        if ( field.OwnerType() != rtti::TypeIdOf<ClassT>() )
            return false;
    }
    return true;
}

}
