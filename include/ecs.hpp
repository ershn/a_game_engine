#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "components.hpp"
#include "memory/pool_allocator.hpp"
#include "multi_span.hpp"
#include "utils/types.hpp"

namespace Age::Core
{
class ChunkArray
{
    static constexpr std::uint32_t DEFAULT_CAPACITY{8};
    static constexpr double CAPACITY_GROWTH_FACTOR{2.0};

    std::byte **_chunk_ptrs{};
    std::uint32_t _capacity{1};
    std::uint32_t _size{0};

  public:
    std::uint32_t size() const;

    std::byte *operator[](std::uint32_t index) const;

    std::byte *back() const;

    void push_back(std::byte *chunk);

  private:
    void grow_capacity();
};

inline constexpr std::uint16_t ARCHETYPE_CHUNK_SIZE{1U << 14};

using EntityId = std::uint64_t;
using ArchetypeId = std::uint16_t;
using ComponentOffset = std::uint16_t;

struct EntityLocation
{
    ArchetypeId archetype_id{};
    std::uint32_t entity_index{};
};

struct Archetype
{
    ChunkArray chunks{};
    std::uint32_t entity_count{};
    std::uint16_t entity_count_per_chunk{};
};

struct IdentifiedArchetype
{
    ArchetypeId id{};
    Archetype &archetype;
};

struct ArchetypeComponent
{
    ComponentType type{};
    ComponentOffset offset{};
};

struct ArchetypeComponents
{
    std::vector<ArchetypeComponent> components{};
};

struct ComponentArchetypes
{
    std::vector<ArchetypeId> archetype_ids{};
    std::vector<ComponentOffset> component_offsets{};
};

template <typename... TComponents>
struct IdentifiedComponents
{
    EntityId entity_id{};
    std::tuple<TComponents &...> components;
};

extern Memory::PoolAllocator<1U << 18, ARCHETYPE_CHUNK_SIZE> g_chunk_allocator;

extern std::vector<Archetype> g_archetypes;

extern std::vector<ArchetypeComponents> g_archetype_components;
extern std::vector<ComponentArchetypes> g_component_archetypes;

extern std::vector<EntityLocation> g_entity_locations;

template <typename... TComponents>
struct SortedComponents
{
    std::array<ComponentType, sizeof...(TComponents)> sorted_types{};
    std::array<std::uint16_t, sizeof...(TComponents)> order_in_sorted_types{};
};

template <typename... TComponents, std::size_t... IS>
consteval SortedComponents<TComponents...> get_sorted_components_impl(std::index_sequence<IS...>)
{
    using TypeAndIndex = std::pair<ComponentType, std::size_t>;

    std::array<TypeAndIndex, sizeof...(TComponents)> types_and_indices{std::make_pair(TComponents::TYPE, IS)...};
    std::sort(types_and_indices.begin(), types_and_indices.end(), [](auto a, auto b) {
        return a.first < b.first;
    });

    SortedComponents<TComponents...> sorted_cmpts{};
    for (std::size_t index{}; index < sizeof...(TComponents); ++index)
    {
        sorted_cmpts.sorted_types[index] = types_and_indices[index].first;
        sorted_cmpts.order_in_sorted_types[index] = static_cast<std::uint16_t>(
            std::find_if(
                types_and_indices.cbegin(),
                types_and_indices.cend(),
                [index](auto type_and_index) {
                    return type_and_index.second == index;
                }
            ) -
            types_and_indices.cbegin()
        );
    }

    return sorted_cmpts;
}

template <typename... TComponents>
consteval SortedComponents<TComponents...> get_sorted_components()
{
    return get_sorted_components_impl<TComponents...>(std::index_sequence_for<TComponents...>{});
}

void init_ecs(std::size_t user_component_type_count);

EntityId generate_entity_id();

IdentifiedArchetype get_or_create_archetype(
    std::span<const ComponentType> component_types, std::span<const std::size_t> component_sizes
);

Archetype create_archetype(
    ArchetypeId archetype_id,
    std::span<const ComponentType> component_types,
    std::span<const std::size_t> component_sizes
);

template <typename... TComponents, std::size_t... IS>
std::tuple<TComponents &...> add_entity_to_archetype(
    ArchetypeId archetype_id,
    Archetype &archetype,
    EntityId entity_id,
    const TComponents &...components,
    std::index_sequence<IS...>
)
{
    std::uint32_t entity_index{archetype.entity_count % archetype.entity_count_per_chunk};

    std::byte *chunk{};
    if (entity_index == 0)
    {
        chunk = g_chunk_allocator.get_chunk();
        archetype.chunks.push_back(chunk);
    }
    else
    {
        chunk = archetype.chunks.back();
    }

    EntityId *entity_id_array{std::launder(reinterpret_cast<EntityId *>(chunk))};
    entity_id_array[entity_index] = entity_id;

    static constexpr auto sorted_cmpts = get_sorted_components<TComponents...>();
    const std::vector<ArchetypeComponent> &archetype_cmpts{g_archetype_components[archetype_id].components};
    std::array<std::byte *, sizeof...(TComponents)> cmpt_ptrs{
        chunk + archetype_cmpts[sorted_cmpts.order_in_sorted_types[IS]].offset + entity_index * sizeof(TComponents)...
    };
    (std::construct_at(std::launder(reinterpret_cast<TComponents *>(cmpt_ptrs[IS])), components), ...);

    ++archetype.entity_count;

    if (entity_id - 1 == g_entity_locations.size())
        g_entity_locations.emplace_back(archetype_id, entity_index);
    else
        g_entity_locations[entity_id - 1] = {archetype_id, entity_index};

    return std::tie(*std::launder(reinterpret_cast<TComponents *>(cmpt_ptrs[IS]))...);
}

template <typename... TComponents>
struct SortedComponentSizes
{
    std::array<ComponentType, sizeof...(TComponents)> types{};
    std::array<std::size_t, sizeof...(TComponents)> sizes{};
};

template <typename... TComponents>
consteval SortedComponentSizes<TComponents...> get_sorted_component_sizes()
{
    using TypeAndSize = std::pair<ComponentType, std::size_t>;

    std::array<TypeAndSize, sizeof...(TComponents)> types_and_sizes{
        std::make_pair(TComponents::TYPE, sizeof(TComponents))...
    };
    std::sort(types_and_sizes.begin(), types_and_sizes.end(), [](auto a, auto b) {
        return a.first < b.first;
    });

    SortedComponentSizes<TComponents...> sorted_cmpt_sizes{};
    for (std::size_t index{}; index < sizeof...(TComponents); ++index)
    {
        sorted_cmpt_sizes.types[index] = types_and_sizes[index].first;
        sorted_cmpt_sizes.sizes[index] = types_and_sizes[index].second;
    }
    return sorted_cmpt_sizes;
}

template <typename... TComponents>
std::tuple<TComponents &...> create_entity(EntityId entity_id, const TComponents &...components)
{
    static constexpr auto sorted_cmpt_sizes = get_sorted_component_sizes<TComponents...>();
    auto [archetype_id, archetype] = get_or_create_archetype(sorted_cmpt_sizes.types, sorted_cmpt_sizes.sizes);
    return add_entity_to_archetype<TComponents...>(
        archetype_id, archetype, entity_id, components..., std::index_sequence_for<TComponents...>{}
    );
}

template <typename... TComponents>
IdentifiedComponents<TComponents...> create_entity(const TComponents &...components)
{
    EntityId entity_id{generate_entity_id()};
    return IdentifiedComponents{entity_id, create_entity(entity_id, components...)};
}

template <typename TComponent>
TComponent *get_entity_component_ptr(EntityId entity_id)
{
    const EntityLocation &entity_location{g_entity_locations[entity_id - 1]};
    const std::vector<ArchetypeComponent> &archetype_cmpts{
        g_archetype_components[entity_location.archetype_id].components
    };

    const ArchetypeComponent &archetype_cmpt{
        *std::find_if(archetype_cmpts.cbegin(), archetype_cmpts.cend(), [](const auto &cmpt) {
            return cmpt.type == TComponent::TYPE;
        })
    };

    Archetype &archetype{g_archetypes[entity_location.archetype_id]};
    std::uint32_t chunk_index{entity_location.entity_index / archetype.entity_count_per_chunk};
    std::uint32_t chunk_entity_index{entity_location.entity_index % archetype.entity_count_per_chunk};
    std::byte *chunk_ptr{archetype.chunks[chunk_index]};
    return &std::launder(reinterpret_cast<TComponent *>(chunk_ptr + archetype_cmpt.offset))[chunk_entity_index];
}

template <typename TComponent>
TComponent &get_entity_component(EntityId entity_id)
{
    return *get_entity_component_ptr<TComponent>(entity_id);
}

template <typename TComponent>
TComponent &set_entity_component(EntityId entity_id, TComponent &&component)
{
    std::remove_reference_t<TComponent> *cmpt_ptr{
        get_entity_component_ptr<std::remove_reference_t<TComponent>>(entity_id)
    };
    std::destroy_at(cmpt_ptr);
    std::construct_at(cmpt_ptr, std::forward<TComponent>(component));
    return *cmpt_ptr;
}

template <typename... TComponents, std::size_t... IS>
std::tuple<TComponents *...> get_entity_component_ptrs_impl(EntityId entity_id, std::index_sequence<IS...>)
{
    static constexpr auto sorted_cmpts = get_sorted_components<TComponents...>();

    const EntityLocation &entity_location{g_entity_locations[entity_id - 1]};
    const std::vector<ArchetypeComponent> &archetype_cmpts{
        g_archetype_components[entity_location.archetype_id].components
    };

    std::array<ComponentOffset, sizeof...(TComponents)> cmpt_offsets;
    std::size_t archetype_cmpt_index{0};
    for (std::size_t index{}; index < sizeof...(TComponents); ++index)
    {
        while (archetype_cmpts[archetype_cmpt_index].type != sorted_cmpts.sorted_types[index])
            ++archetype_cmpt_index;

        cmpt_offsets[index] = archetype_cmpts[archetype_cmpt_index++].offset;
    }

    Archetype &archetype{g_archetypes[entity_location.archetype_id]};
    std::uint32_t chunk_index{entity_location.entity_index / archetype.entity_count_per_chunk};
    std::uint32_t chunk_entity_index{entity_location.entity_index % archetype.entity_count_per_chunk};
    std::byte *chunk_ptr{archetype.chunks[chunk_index]};
    return std::make_tuple(&reinterpret_cast<TComponents *>(
        chunk_ptr + cmpt_offsets[sorted_cmpts.order_in_sorted_types[IS]]
    )[chunk_entity_index]...);
}

template <typename... TComponents>
std::tuple<TComponents &...> get_entity_components(EntityId entity_id)
{
    return std::apply(
        [](TComponents *...ptrs) {
            return std::tie(*ptrs...);
        },
        get_entity_component_ptrs_impl<TComponents...>(entity_id, std::index_sequence_for<TComponents...>{})
    );
}

template <typename... TComponents>
std::tuple<TComponents &...> set_entity_components(EntityId entity_id, TComponents &&...components)
{
    return std::apply(
        [cmpts = std::forward_as_tuple(std::forward<TComponents>(components)...)](
            std::remove_reference_t<TComponents> *...ptrs
        ) {
            (std::destroy_at(ptrs), ...);
            (std::construct_at(ptrs, std::get<TComponents &&>(std::move(cmpts))), ...);
            return std::tie(*ptrs...);
        },
        get_entity_component_ptrs_impl<std::remove_reference_t<TComponents>...>(
            entity_id, std::index_sequence_for<TComponents...>{}
        )
    );
}

template <typename... TComponents, typename TFunctor, std::size_t... ISLess1, std::size_t... IS>
void execute_impl(TFunctor functor, std::index_sequence<ISLess1...>, std::index_sequence<IS...>)
{
    std::array<const ComponentArchetypes *, sizeof...(TComponents)> cmpt_archetypes{
        &g_component_archetypes[static_cast<std::size_t>(TComponents::TYPE)]...
    };

    std::array<std::size_t, sizeof...(TComponents)> cmpt_archetype_indices{};
    std::array<std::size_t, sizeof...(TComponents)> cmpt_archetype_counts{cmpt_archetypes[IS]->archetype_ids.size()...};

    while (((cmpt_archetype_indices[IS] < cmpt_archetype_counts[IS]) && ...))
    {
        std::array<ArchetypeId, sizeof...(TComponents)> cmpt_archetype_ids{
            cmpt_archetypes[IS]->archetype_ids[cmpt_archetype_indices[IS]]...
        };

        if (((cmpt_archetype_ids[0] == cmpt_archetype_ids[ISLess1 + 1]) && ...))
        {
            const Archetype &archetype{g_archetypes[cmpt_archetype_ids[0]]};
            std::array<ComponentOffset, sizeof...(TComponents)> cmpt_offsets{
                cmpt_archetypes[IS]->component_offsets[cmpt_archetype_indices[IS]]...
            };

            for (std::uint32_t chunk_index{}; chunk_index < archetype.chunks.size(); ++chunk_index)
            {
                std::byte *chunk_ptr{archetype.chunks[chunk_index]};

                functor(
                    (archetype.entity_count - chunk_index * archetype.entity_count_per_chunk) %
                        archetype.entity_count_per_chunk,
                    reinterpret_cast<const EntityId *>(chunk_ptr),
                    reinterpret_cast<TComponents *>(chunk_ptr + cmpt_offsets[IS])...
                );
            }

            (++cmpt_archetype_indices[IS], ...);
        }
        else
        {
            for (std::size_t index{}; index < sizeof...(TComponents); ++index)
                cmpt_archetype_indices[index] += ((cmpt_archetype_ids[index] <= cmpt_archetype_ids[IS]) && ...);
        }
    }
}

template <typename... TComponents, typename TFunctor>
void execute_impl(TFunctor functor)
{
    execute_impl<TComponents...>(
        functor, std::make_index_sequence<sizeof...(TComponents) - 1>{}, std::index_sequence_for<TComponents...>{}
    );
}

// Pointer variants

template <typename... TComponents, typename TFunctor>
void execute_functor_impl(TFunctor functor, void (TFunctor::*)(std::uint32_t, TComponents *...) const)
{
    execute_impl<TComponents...>([functor](std::uint32_t entity_count, const EntityId *, TComponents *...components) {
        functor(entity_count, components...);
    });
}

template <typename... TComponents, typename TFunctor>
void execute_functor_impl(TFunctor functor, void (TFunctor::*)(std::uint32_t, TComponents *...))
{
    execute_impl<TComponents...>([functor](std::uint32_t entity_count, const EntityId *, TComponents *...components) {
        functor(entity_count, components...);
    });
}

template <typename... TComponents, typename TFunctor>
void execute_functor_impl(TFunctor functor, void (TFunctor::*)(std::uint32_t, const EntityId *, TComponents *...) const)
{
    execute_impl<TComponents...>(functor);
}

template <typename... TComponents, typename TFunctor>
void execute_functor_impl(TFunctor functor, void (TFunctor::*)(std::uint32_t, const EntityId *, TComponents *...))
{
    execute_impl<TComponents...>(functor);
}

// std::span variants

template <typename TComponent, typename TFunctor>
void execute_functor_impl(TFunctor functor, void (TFunctor::*)(std::span<TComponent>) const)
{
    execute_impl<TComponent>([functor](std::uint32_t entity_count, const EntityId *, TComponent *components) {
        functor(std::span{components, entity_count});
    });
}

template <typename TComponent, typename TFunctor>
void execute_functor_impl(TFunctor functor, void (TFunctor::*)(std::span<TComponent>))
{
    execute_impl<TComponent>([functor](std::uint32_t entity_count, const EntityId *, TComponent *components) {
        functor(std::span{components, entity_count});
    });
}

template <typename TComponent, typename TFunctor>
void execute_functor_impl(TFunctor functor, void (TFunctor::*)(std::span<const EntityId>) const)
{
    execute_impl<TComponent>([functor](std::uint32_t entity_count, const EntityId *entity_ids, TComponent *) {
        functor(std::span{entity_ids, entity_count});
    });
}

template <typename TComponent, typename TFunctor>
void execute_functor_impl(TFunctor functor, void (TFunctor::*)(std::span<const EntityId>))
{
    execute_impl<TComponent>([functor](std::uint32_t entity_count, const EntityId *entity_ids, TComponent *) {
        functor(std::span{entity_ids, entity_count});
    });
}

// MultiSpan variants

template <typename... TComponents, typename TFunctor>
void execute_functor_impl(TFunctor functor, void (TFunctor::*)(const MultiSpan<TComponents...> &) const)
{
    execute_impl<TComponents...>([functor](std::uint32_t entity_count, const EntityId *, TComponents *...components) {
        functor(MultiSpan{entity_count, components...});
    });
}

template <typename... TComponents, typename TFunctor>
void execute_functor_impl(TFunctor functor, void (TFunctor::*)(const MultiSpan<TComponents...> &))
{
    execute_impl<TComponents...>([functor](std::uint32_t entity_count, const EntityId *, TComponents *...components) {
        functor(MultiSpan{entity_count, components...});
    });
}

template <typename... TComponents, typename TFunctor>
void execute_functor_impl(TFunctor functor, void (TFunctor::*)(const MultiSpan<const EntityId, TComponents...> &) const)
{
    execute_impl<TComponents...>(
        [functor](std::uint32_t entity_count, const EntityId *entity_ids, TComponents *...components) {
            functor(MultiSpan{entity_count, entity_ids, components...});
        }
    );
}

template <typename... TComponents, typename TFunctor>
void execute_functor_impl(TFunctor functor, void (TFunctor::*)(const MultiSpan<const EntityId, TComponents...> &))
{
    execute_impl<TComponents...>(
        [functor](std::uint32_t entity_count, const EntityId *entity_ids, TComponents *...components) {
            functor(MultiSpan{entity_count, entity_ids, components...});
        }
    );
}

template <typename TFunctor>
void execute(TFunctor functor)
{
    execute_functor_impl(functor, &TFunctor::operator());
}

template <typename... TComponents>
void execute(void (*function)(std::uint32_t, TComponents *...))
{
    execute_impl<TComponents...>([function](std::uint32_t entity_count, const EntityId *, TComponents *...components) {
        function(entity_count, components...);
    });
}

template <typename... TComponents>
void execute(void (*function)(std::uint32_t, const EntityId *, TComponents *...))
{
    execute_impl<TComponents...>(function);
}

template <typename... TComponents, typename TFunctor>
void process_components_functor_impl(TFunctor functor, void (TFunctor::*)(TComponents &...) const)
{
    execute_impl<TComponents...>(
        [functor](std::uint32_t entity_count, const EntityId *entity_ids, TComponents *...components) {
            for (std::uint32_t index{}; index < entity_count; ++index)
                functor(components[index]...);
        }
    );
}

template <typename... TComponents, typename TFunctor>
void process_components_functor_impl(TFunctor functor, void (TFunctor::*)(TComponents &...))
{
    execute_impl<TComponents...>(
        [functor](std::uint32_t entity_count, const EntityId *entity_ids, TComponents *...components) {
            for (std::uint32_t index{}; index < entity_count; ++index)
                functor(components[index]...);
        }
    );
}

template <typename... TComponents, typename TFunctor>
void process_components_functor_impl(TFunctor functor, void (TFunctor::*)(EntityId, TComponents &...) const)
{
    execute_impl<TComponents...>(
        [functor](std::uint32_t entity_count, const EntityId *entity_ids, TComponents *...components) {
            for (std::uint32_t index{}; index < entity_count; ++index)
                functor(entity_ids[index], components[index]...);
        }
    );
}

template <typename... TComponents, typename TFunctor>
void process_components_functor_impl(TFunctor functor, void (TFunctor::*)(EntityId, TComponents &...))
{
    execute_impl<TComponents...>(
        [functor](std::uint32_t entity_count, const EntityId *entity_ids, TComponents *...components) {
            for (std::uint32_t index{}; index < entity_count; ++index)
                functor(entity_ids[index], components[index]...);
        }
    );
}

template <typename TFunctor>
void process_components(TFunctor functor)
{
    process_components_functor_impl(functor, &TFunctor::operator());
}

template <typename... TComponents>
void process_components(void (*function)(TComponents &...))
{
    execute_impl<TComponents...>(
        [function](std::uint32_t entity_count, const EntityId *entity_ids, TComponents *...components) {
            for (std::uint32_t index{}; index < entity_count; ++index)
                function(components[index]...);
        }
    );
}

template <typename... TComponents>
void process_components(void (*function)(EntityId, TComponents &...))
{
    execute_impl<TComponents...>(
        [function](std::uint32_t entity_count, const EntityId *entity_ids, TComponents *...components) {
            for (std::uint32_t index{}; index < entity_count; ++index)
                function(entity_ids[index], components[index]...);
        }
    );
}

template <typename TContainer, typename... TComponents>
void fill_with_entity_components_impl(TContainer &cmpts_container, Utils::TypePack<TComponents &...>)
{
    std::uint32_t entity_count{};
    execute([&](std::uint32_t count, TComponents *...components) {
        for (std::uint32_t index{}; index < count && entity_count < cmpts_container.max_size(); ++index, ++entity_count)
            cmpts_container.emplace_back(components[index]...);
    });
}

template <typename TContainer, typename... TComponents>
void fill_with_entity_components_impl(TContainer &cmpts_container, Utils::TypePack<TComponents *...>)
{
    std::uint32_t entity_count{};
    execute([&](std::uint32_t count, TComponents *...components) {
        for (std::uint32_t index{}; index < count && entity_count < cmpts_container.max_size(); ++index, ++entity_count)
            cmpts_container.emplace_back(&components[index]...);
    });
}

template <typename TContainer, typename... TComponents>
void fill_with_entity_components_impl(TContainer &cmpts_container, Utils::TypePack<EntityId, TComponents &...>)
{
    std::uint32_t entity_count{};
    execute([&](std::uint32_t count, const EntityId *entity_ids, TComponents *...components) {
        for (std::uint32_t index{}; index < count && entity_count < cmpts_container.max_size(); ++index, ++entity_count)
            cmpts_container.emplace_back(entity_ids[index], components[index]...);
    });
}

template <typename TContainer, typename... TComponents>
void fill_with_entity_components_impl(TContainer &cmpts_container, Utils::TypePack<EntityId, TComponents *...>)
{
    std::uint32_t entity_count{};
    execute([&](std::uint32_t count, const EntityId *entity_ids, TComponents *...components) {
        for (std::uint32_t index{}; index < count && entity_count < cmpts_container.max_size(); ++index, ++entity_count)
            cmpts_container.emplace_back(entity_ids[index], &components[index]...);
    });
}

template <typename TContainer>
void fill_with_entity_components(TContainer &cmpts_container)
{
    fill_with_entity_components_impl(
        cmpts_container, typename Utils::TypeArgs<typename TContainer::value_type>::TypePack{}
    );
}
} // namespace Age::Core
