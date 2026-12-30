#include <cstring>
#include <unordered_map>

#include "ecs.hpp"
#include "error_handling.hpp"
#include "hash.hpp"
#include "id_generator.hpp"
#include "memory/memory_size.hpp"
#include "utils/types.hpp"

template <>
struct std::hash<std::span<const Age::Core::ComponentType>>
{
    inline std::size_t operator()(std::span<const Age::Core::ComponentType> types) const noexcept
    {
        std::size_t seed{};
        for (auto type : types)
            Age::Core::hash_combine(seed, std::hash<Age::Core::ComponentType>{}(type));
        return seed;
    }
};

namespace Age::Core
{
std::uint32_t ChunkArray::size() const
{
    return _size;
}

std::byte *ChunkArray::operator[](std::uint32_t index) const
{
    VBAIL_ERROR_IF(index >= _size, nullptr, "out of bounds index: {} (size is {})", index, _size);

    if (_capacity == 1)
        return reinterpret_cast<std::byte *>(_chunk_ptrs);
    else
        return _chunk_ptrs[index];
}

std::byte *ChunkArray::back() const
{
    VBAIL_ERROR_IF(_size == 0, nullptr, "ChunkArray is empty");

    return (*this)[_size - 1];
}

void ChunkArray::push_back(std::byte *chunk)
{
    if (_capacity == 1 && _size == 0)
    {
        _chunk_ptrs = reinterpret_cast<std::byte **>(chunk);
        _size = 1;
    }
    else
    {
        if (_size == _capacity)
            grow_capacity();

        _chunk_ptrs[_size] = chunk;
        ++_size;
    }
}

void ChunkArray::grow_capacity()
{
    if (_capacity == 1)
    {
        std::byte *stored_chunk{reinterpret_cast<std::byte *>(_chunk_ptrs)};
        _capacity = DEFAULT_CAPACITY;
        _chunk_ptrs = new std::byte *[_capacity];
        _chunk_ptrs[0] = stored_chunk;
    }
    else
    {
        _capacity = static_cast<std::uint32_t>(_capacity * CAPACITY_GROWTH_FACTOR);
        std::byte **new_chunk_ptrs{new std::byte *[_capacity]};
        std::memcpy(new_chunk_ptrs, _chunk_ptrs, _size);
        delete _chunk_ptrs;
        _chunk_ptrs = new_chunk_ptrs;
    }
}

Memory::PoolAllocator<1U << 18, ARCHETYPE_CHUNK_SIZE> g_chunk_allocator{};

std::vector<Archetype> g_archetypes{};
// Stored ArchetypeIds are +1
static std::unordered_map<std::size_t, ArchetypeId> s_component_types_to_archetype_id{};

std::vector<ArchetypeComponents> g_archetype_components{};
std::vector<ComponentArchetypes> g_component_archetypes{};

static IdGenerator<EntityId> s_entity_id_generator{1};
std::vector<EntityLocation> g_entity_locations{};

void init_ecs(std::size_t user_component_type_count)
{
    std::size_t component_type_count{static_cast<std::size_t>(ComponentType::LAST_VALUE) + user_component_type_count};

    g_archetypes.reserve(256);
    s_component_types_to_archetype_id.reserve(256);

    g_archetype_components.reserve(256);
    g_component_archetypes.resize(component_type_count);
    for (auto &component_archetypes : g_component_archetypes)
    {
        component_archetypes.archetype_ids.reserve(8);
        component_archetypes.component_offsets.reserve(8);
    }

    g_entity_locations.reserve(1ULL << 14);
}

EntityId generate_entity_id()
{
    return s_entity_id_generator.generate();
}

IdentifiedArchetype get_or_create_archetype(
    std::span<const ComponentType> component_types, std::span<const std::size_t> component_sizes
)
{
    std::size_t hash{std::hash<std::span<const ComponentType>>{}(component_types)};
    ArchetypeId &stored_archetype_id{s_component_types_to_archetype_id[hash]};
    if (stored_archetype_id == 0)
    {
        ArchetypeId archetype_id{static_cast<ArchetypeId>(g_archetypes.size())};
        stored_archetype_id = archetype_id + 1;
        return {
            archetype_id, g_archetypes.emplace_back(create_archetype(archetype_id, component_types, component_sizes))
        };
    }
    else
    {
        ArchetypeId archetype_id{static_cast<ArchetypeId>(stored_archetype_id - 1)};
        return {archetype_id, g_archetypes[archetype_id]};
    }
}

Archetype create_archetype(
    ArchetypeId archetype_id,
    std::span<const ComponentType> component_types,
    std::span<const std::size_t> component_sizes
)
{
    using Memory::padding_to;

    Archetype archetype{};

    std::size_t entity_size{sizeof(EntityId)};
    for (auto size : component_sizes)
        entity_size += size;

    archetype.entity_count_per_chunk = static_cast<std::uint16_t>(ARCHETYPE_CHUNK_SIZE / entity_size);

    if (component_sizes.size() > 0)
    {
        while (true)
        {
            std::size_t padding{padding_to<8>(sizeof(EntityId) * archetype.entity_count_per_chunk)};
            for (std::size_t index{}; index < component_sizes.size() - 1; ++index)
                padding += padding_to<8>(component_sizes[index] * archetype.entity_count_per_chunk);

            if (entity_size * archetype.entity_count_per_chunk + padding > ARCHETYPE_CHUNK_SIZE)
                --archetype.entity_count_per_chunk;
            else
                break;
        }
    }

    ArchetypeComponents &archetype_cmpts{g_archetype_components.emplace_back()};
    archetype_cmpts.components.reserve(component_types.size());

    std::size_t in_chunk_offset{sizeof(EntityId) * archetype.entity_count_per_chunk};
    in_chunk_offset += padding_to<8>(in_chunk_offset);
    for (std::size_t index{}; index < component_types.size(); ++index)
    {
        ComponentType cmpt_type{component_types[index]};
        ComponentOffset cmpt_offset{static_cast<ComponentOffset>(in_chunk_offset)};
        ComponentArchetypes &cmpt_archetypes{g_component_archetypes[Utils::to_underlying(cmpt_type)]};

        archetype_cmpts.components.emplace_back(cmpt_type, cmpt_offset);
        cmpt_archetypes.archetype_ids.emplace_back(archetype_id);
        cmpt_archetypes.component_offsets.emplace_back(cmpt_offset);

        std::size_t component_size{component_sizes[index]};
        in_chunk_offset += component_size * archetype.entity_count_per_chunk;
        in_chunk_offset += padding_to<8>(in_chunk_offset);
    }

    return archetype;
}
} // namespace Age::Core
