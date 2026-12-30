#pragma once

#include <tuple>

namespace Age::Utils
{
template <typename T, typename TTuple, typename = TTuple>
struct TupleElement
{
};

template <typename TTuple, typename T, typename... Ts>
struct TupleElement<T, std::tuple<T, Ts...>, TTuple>
{
    using QualifiedType = T;

    static T &deref_element(TTuple &tuple)
    {
        return std::get<T>(tuple);
    }

    static const T &deref_element(const TTuple &tuple)
    {
        return std::get<T>(tuple);
    }
};

template <typename TTuple, typename T, typename... Ts>
struct TupleElement<T, std::tuple<T *, Ts...>, TTuple>
{
    using QualifiedType = T *;

    static T &deref_element(TTuple &tuple)
    {
        return *std::get<T *>(tuple);
    }

    static T &deref_element(const TTuple &tuple)
    {
        return *std::get<T *>(tuple);
    }
};

template <typename TTuple, typename T, typename... Ts>
struct TupleElement<T, std::tuple<const T *, Ts...>, TTuple>
{
    using QualifiedType = const T *;

    static const T &deref_element(TTuple &tuple)
    {
        return *std::get<const T *>(tuple);
    }

    static const T &deref_element(const TTuple &tuple)
    {
        return *std::get<const T *>(tuple);
    }
};

template <typename TTuple, typename T, typename... Ts>
struct TupleElement<T, std::tuple<T &, Ts...>, TTuple>
{
    using QualifiedType = T &;

    static T &get_ref(TTuple &tuple)
    {
        return std::get<T &>(tuple);
    }

    static T &get_ref(const TTuple &tuple)
    {
        return std::get<T &>(tuple);
    }

    static const T &get_const_ref(TTuple &tuple)
    {
        return std::get<T &>(tuple);
    }

    static const T &get_const_ref(const TTuple &tuple)
    {
        return std::get<T &>(tuple);
    }

    static T &deref_element(TTuple &tuple)
    {
        return std::get<T &>(tuple);
    }

    static T &deref_element(const TTuple &tuple)
    {
        return std::get<T &>(tuple);
    }
};

template <typename TTuple, typename T, typename... Ts>
struct TupleElement<T, std::tuple<const T &, Ts...>, TTuple>
{
    using QualifiedType = const T &;

    static const T &get_const_ref(TTuple &tuple)
    {
        return std::get<const T &>(tuple);
    }

    static const T &get_const_ref(const TTuple &tuple)
    {
        return std::get<const T &>(tuple);
    }

    static const T &deref_element(TTuple &tuple)
    {
        return std::get<const T &>(tuple);
    }

    static const T &deref_element(const TTuple &tuple)
    {
        return std::get<const T &>(tuple);
    }
};

template <typename TTuple, typename T, typename U, typename... Ts>
struct TupleElement<T, std::tuple<U, Ts...>, TTuple> : TupleElement<T, std::tuple<Ts...>, TTuple>
{
};

template <typename T, typename... Ts>
auto get_ref(std::tuple<Ts...> &tuple) -> decltype(TupleElement<T, std::tuple<Ts...>>::get_ref(tuple))
{
    return TupleElement<T, std::tuple<Ts...>>::get_ref(tuple);
}

template <typename T, typename... Ts>
auto get_ref(const std::tuple<Ts...> &tuple) -> decltype(TupleElement<T, std::tuple<Ts...>>::get_ref(tuple))
{
    return TupleElement<T, std::tuple<Ts...>>::get_ref(tuple);
}

template <typename T, typename... Ts>
auto get_const_ref(std::tuple<Ts...> &tuple) -> decltype(TupleElement<T, std::tuple<Ts...>>::get_const_ref(tuple))
{
    return TupleElement<T, std::tuple<Ts...>>::get_const_ref(tuple);
}

template <typename T, typename... Ts>
auto get_const_ref(const std::tuple<Ts...> &tuple) -> decltype(TupleElement<T, std::tuple<Ts...>>::get_const_ref(tuple))
{
    return TupleElement<T, std::tuple<Ts...>>::get_const_ref(tuple);
}

template <typename T, typename... Ts>
auto deref_element(std::tuple<Ts...> &tuple) -> decltype(TupleElement<T, std::tuple<Ts...>>::deref_element(tuple))
{
    return TupleElement<T, std::tuple<Ts...>>::deref_element(tuple);
}

template <typename T, typename... Ts>
auto deref_element(const std::tuple<Ts...> &tuple) -> decltype(TupleElement<T, std::tuple<Ts...>>::deref_element(tuple))
{
    return TupleElement<T, std::tuple<Ts...>>::deref_element(tuple);
}
} // namespace Age::Utils
