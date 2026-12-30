#include <algorithm>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>

#include "memory/best_fit_linear_allocator.hpp"
#include "transform.hpp"
#include "transform_event_receivers.hpp"
#include "transformations.hpp"

namespace Age::Core
{
/*
 * Single hierarchy in parent-child order with possible holes (heap)
 * r1
 *   c1
 *   c2
 *     d1
 *     d2
 *   c3
 *
 * r2
 * r3
 *   c1
 *     d1
 *
 * Reading:
 *   hierarchy index of the transform stored in the component counterpart
 *   access the transform through the component index each time needed
 * Reparenting:
 *   3 types of operation: add, remove, move (remove then add)
 *   store add and remove operations in separate lists and in parent-child order
 *   perform the reparenting at the end of the frame: remove first, add second
 *   perform the remove operations in reverse order, the add operations in order
 *   use the EntityIds to specify the parent-child relationships in the API
 *   use the EntityId returned on entity creation to parent to a newly created entity during the same frame
 *   use separate ids to express parent-child relationships in assets, convert the ids to EntityIds on instantiation
 * Transforming:
 *   update the dirty transforms in parent-child order
 *   use parent local-world matrices to calculate children local-world matrices
 */

// Add root transform: allocate transform through allocator (size 1), add entity_id to vector
// Add child transform:
//   - find root transform, if capacity == size reallocate hierarchy with increased size, set offset in update info
//   - (copy transforms to new location), update descendants of parent transforms
//   - write new transform to location, set start of shift in update info
//   - shift following transforms to final location
//   - move entity_ids in vector to final location
//   - update transform refs by using stored entity_ids and update info
//   - update dirty transforms by using update info
// Remove root transform: deallocate transform through allocator, remove entity_id from vector
// Remove child transform:
// Move child transform:
// Dirty transform: add transform pointer to vector, sort in increasing order at end of frame
// Update transform tree: loop over dirty transform vector, update subtrees, clear dirty transform vector

namespace
{
using Allocator = Memory::BestFitLinearAllocator<TransformNode>;

Allocator::State s_node_allocator_state{1 << 20};
Allocator s_node_allocator{s_node_allocator_state};

using AllocatorTraits = std::allocator_traits<Allocator>;

std::vector<EntityId> s_node_entity_ids;
std::vector<Math::Matrix4> s_node_lw_matrices;

std::vector<TransformNode *> s_dirty_nodes; // Sorted in increasing order

TransformNode &transform_node(Transform &transform)
{
    return *reinterpret_cast<TransformNode *>(
        reinterpret_cast<std::byte *>(&transform) - offsetof(TransformNode, transform)
    );
}

std::uint32_t node_offset(const TransformNode *pointer)
{
    return s_node_allocator_state.offset(pointer);
}

TransformNode *node_pointer(std::uint32_t offset)
{
    return s_node_allocator_state.pointer(offset);
}

EntityId *node_entity_id(const TransformNode *node)
{
    return &s_node_entity_ids[node_offset(node)];
}

Math::Matrix4 *node_lw_matrix(const TransformNode *node)
{
    return &s_node_lw_matrices[node_offset(node)];
}

std::uint32_t entity_id_offset(const EntityId *entity_id)
{
    return static_cast<std::uint32_t>(entity_id - s_node_entity_ids.data());
}

EntityId *entity_id_pointer(std::uint32_t offset)
{
    return &s_node_entity_ids[offset];
}

TransformNode *entity_id_node(const EntityId *entity_id)
{
    return node_pointer(entity_id_offset(entity_id));
}

Math::Matrix4 *lw_matrix_pointer(std::uint32_t offset)
{
    return &s_node_lw_matrices[offset];
}

void relocate_transform_refs(const EntityId *begin, const EntityId *end, TransformNode *node_begin)
{
    for (const EntityId *it{begin}; it != end; ++it)
    {
        TransformNode *node{node_begin + (it - begin)};
        set_entity_component(*it, TransformRef{*node});
    }
}

void relocate_transform_refs(
    const EntityId *begin, const EntityId *end, const EntityId *shift_start, TransformNode *node_begin
)
{
    for (const EntityId *it{begin}; it != end; ++it)
    {
        TransformNode *node{node_begin + (it - begin) + (it >= shift_start)};
        set_entity_component(*it, TransformRef{*node});
    }
}

void set_entity_id(std::uint32_t offset, EntityId entity_id)
{
    s_node_entity_ids[offset] = entity_id;
}

void set_lw_matrix(std::uint32_t offset, const Math::Matrix4 &lw_matrix)
{
    s_node_lw_matrices[offset] = lw_matrix;
}

template <typename T>
void shift_and_set(std::remove_reference_t<T> *begin, std::remove_reference_t<T> *end, T &&object)
{
    std::shift_right(begin, end + 1, 1);
    *begin = std::forward<T>(object);
}

template <typename T>
void relocate_and_set(
    std::remove_reference_t<T> *begin,
    std::remove_reference_t<T> *end,
    std::remove_reference_t<T> *dest,
    std::uint32_t index,
    T &&object
)
{
    std::copy(begin, begin + index, dest);
    dest[index] = std::forward<T>(object);
    std::copy(begin + index, end, dest + index + 1);
}

void relocate_dirty_node_ptrs(const TransformNode *begin, const TransformNode *end, const TransformNode *dest)
{
    for (auto &node_ptr : s_dirty_nodes)
    {
        if (begin <= node_ptr && node_ptr < end)
            node_ptr += dest - begin;
    }
}

void relocate_dirty_node_ptrs(
    const TransformNode *begin, const TransformNode *end, const TransformNode *shift_start, const TransformNode *dest
)
{
    for (auto &node_ptr : s_dirty_nodes)
    {
        if (begin <= node_ptr && node_ptr < end)
            node_ptr += (dest - begin) + (node_ptr >= shift_start);
    }
}

void notify_event_receivers(TransformNode *begin, TransformNode *end)
{
    const EntityId *entity_id_begin{node_entity_id(begin)};

    for (TransformNode *it{begin}; it != end; ++it)
        Gfx::update_renderer_transform(entity_id_begin[it - begin], TransformRef{*it});
}

void notify_event_receivers(TransformNode *begin, TransformNode *end, std::uint32_t skipped_index)
{
    const EntityId *entity_id_begin{node_entity_id(begin)};

    TransformNode *it{begin};
    for (; it - begin < skipped_index; ++it)
        Gfx::update_renderer_transform(entity_id_begin[it - begin], TransformRef{*it});
    ++it;
    for (; it != end; ++it)
        Gfx::update_renderer_transform(entity_id_begin[it - begin], TransformRef{*it});
}

TransformNode &find_root_node(TransformNode &node)
{
    TransformNode *node_ptr{&node};
    while (node_ptr->is_root == false)
        node_ptr -= node_ptr->offset;
    return *node_ptr;
}

void update_transform_tree(TransformNode &node, const Math::Matrix4 &lw_matrix)
{
    set_lw_matrix(node_offset(&node), lw_matrix);
    node.is_dirty = false;

    for (std::uint32_t index{}; index < node.descendant_count;)
    {
        TransformNode &child{(&node)[index + 1]};
        update_transform_tree(child, lw_matrix * transform_matrix(child.transform));
        index += 1 + child.descendant_count;
    }
}

void update_transform_tree(TransformNode &node)
{
    if (node.is_root)
    {
        update_transform_tree(node, transform_matrix(node.transform));
    }
    else
    {
        std::uint32_t parent_offset{node_offset(&node) - node.offset};
        update_transform_tree(node, *lw_matrix_pointer(parent_offset) * transform_matrix(node.transform));
    }
}
} // namespace

std::ostream &operator<<(std::ostream &out, const Transform &transform)
{
    out << "{.position" << transform.position << ", .rotation" << transform.rotation << ", .scale" << transform.scale
        << "}";
    return out;
}

TransformRef::TransformRef(TransformNode &transform_node)
    : transform_node{transform_node}
{
}

const Transform &TransformRef::transform() const
{
    return transform_node.transform;
}

Transform &TransformRef::transform()
{
    set_dirty();
    return transform_node.transform;
}

const Math::Vector3 &TransformRef::position() const
{
    return transform_node.transform.position;
}

const Math::Quaternion &TransformRef::rotation() const
{
    return transform_node.transform.rotation;
}

const Math::Vector3 &TransformRef::scale() const
{
    return transform_node.transform.scale;
}

const Math::Matrix4 &TransformRef::local_to_world_matrix() const
{
    return *node_lw_matrix(&transform_node);
}

void TransformRef::set_dirty()
{
    if (transform_node.is_dirty == false)
    {
        s_dirty_nodes.emplace_back(&transform_node);
        transform_node.is_dirty = true;
    }
}

void init_transform_system()
{
    s_node_entity_ids.resize(1 << 20);  // TODO: avoid value-initialization (implicit lifetime type)
    s_node_lw_matrices.resize(1 << 20); // TODO: avoid value-initialization (not an implicit lifetime type)
    s_dirty_nodes.reserve(1 << 16);
}

TransformNode &add_transform(EntityId entity_id, const Transform &transform)
{
    TransformNode *node{AllocatorTraits::allocate(s_node_allocator, 1)};
    AllocatorTraits::construct(s_node_allocator, node, false, true, 1, 0, transform);
    std::uint32_t offset{node_offset(node)};
    set_entity_id(offset, entity_id);
    set_lw_matrix(offset, transform_matrix(transform));
    return *node;
}

TransformNode &add_transform(EntityId entity_id, const Transform &transform, TransformNode &parent_node)
{
    TransformNode &root{find_root_node(parent_node)};
    std::uint32_t capacity{root.offset};
    std::uint32_t parent_index{static_cast<std::uint32_t>(&parent_node - &root)};

    if (1 + root.descendant_count == capacity)
    {
        std::uint32_t new_capacity{capacity * 2}; // TODO: clamp the increase past a certain threshold
        TransformNode *new_root{AllocatorTraits::allocate(s_node_allocator, new_capacity)};
        AllocatorTraits::construct(
            s_node_allocator,
            new_root,
            std::as_const(root).is_dirty,
            true,
            new_capacity,
            root.descendant_count + 1,
            root.transform
        );

        std::uint32_t index{1};
        for (; index <= parent_index; ++index)
        {
            const TransformNode &old_node{(&root)[index]};
            bool new_node_is_descendant{parent_index <= index + old_node.descendant_count};
            AllocatorTraits::construct(
                s_node_allocator,
                new_root + index,
                old_node.is_dirty,
                false,
                old_node.offset,
                old_node.descendant_count + new_node_is_descendant,
                old_node.transform
            );
        }

        const TransformNode &new_parent{new_root[index - 1]};

        for (; index <= parent_index + new_parent.descendant_count - 1; ++index)
        {
            const TransformNode &old_node{(&root)[index]};
            AllocatorTraits::construct(s_node_allocator, new_root + index, old_node);
        }

        std::uint32_t new_node_index{index++};
        TransformNode *new_node{&new_root[new_node_index]};
        AllocatorTraits::construct(
            s_node_allocator, new_node, new_parent.is_dirty, false, new_parent.descendant_count, 0, transform
        );

        for (; index <= new_root->descendant_count; ++index)
        {
            std::uint32_t old_index{index - 1};
            const TransformNode &old_node{(&root)[old_index]};
            std::uint32_t old_node_parent_index{old_index - old_node.offset};
            bool old_node_parent_is_predecessor{parent_index >= old_node_parent_index};
            AllocatorTraits::construct(
                s_node_allocator,
                new_root + index,
                old_node.is_dirty,
                false,
                old_node.offset + old_node_parent_is_predecessor,
                old_node.descendant_count,
                old_node.transform
            );
        }

        TransformNode *old_tree_begin{&root};
        TransformNode *old_tree_end{&root + capacity};
        TransformNode *old_tree_shift_start{&root + new_node_index};
        TransformNode *new_tree_begin{new_root};
        TransformNode *new_tree_end{new_root + 1 + new_root->descendant_count};
        relocate_transform_refs(
            node_entity_id(old_tree_begin),
            node_entity_id(old_tree_end),
            node_entity_id(old_tree_shift_start),
            new_tree_begin
        );
        relocate_and_set(
            node_entity_id(old_tree_begin),
            node_entity_id(old_tree_end),
            node_entity_id(new_tree_begin),
            new_node_index,
            entity_id
        );
        relocate_and_set(
            node_lw_matrix(old_tree_begin),
            node_lw_matrix(old_tree_end),
            node_lw_matrix(new_tree_begin),
            new_node_index,
            *node_lw_matrix(&parent_node) * transform_matrix(transform)
        );
        relocate_dirty_node_ptrs(old_tree_begin, old_tree_end, old_tree_shift_start, new_tree_begin);

        notify_event_receivers(new_tree_begin, new_tree_end, new_node_index);

        AllocatorTraits::deallocate(s_node_allocator, &root, capacity);

        return *new_node;
    }
    else
    {
        ++root.descendant_count;

        std::uint32_t index{1};
        for (; index <= parent_index; ++index)
        {
            TransformNode &node{(&root)[index]};
            bool new_node_is_descendant{parent_index <= index + node.descendant_count};
            node.descendant_count += new_node_is_descendant;
        }

        index = parent_index + parent_node.descendant_count; // descendant_count already updated
        TransformNode *new_node{&root + index};

        if (index == root.descendant_count)
        {
            AllocatorTraits::construct(
                s_node_allocator,
                new_node,
                std::as_const(parent_node).is_dirty,
                false,
                parent_node.descendant_count,
                0,
                transform
            );
            std::uint32_t offset{node_offset(new_node)};
            set_entity_id(offset, entity_id);
            set_lw_matrix(offset, *node_lw_matrix(&parent_node) * transform_matrix(transform));

            return *new_node;
        }
        else
        {
            std::uint32_t new_node_index{index};
            TransformNode moved_node{std::exchange(
                *new_node, TransformNode{parent_node.is_dirty, false, parent_node.descendant_count, 0, transform}
            )};

            ++index;
            for (; index < root.descendant_count; ++index)
            {
                std::uint32_t moved_node_parent_index{index - 1 - moved_node.offset};
                bool moved_node_parent_is_predecessor{parent_index >= moved_node_parent_index};
                moved_node.offset += moved_node_parent_is_predecessor;
                TransformNode &node{(&root)[index]};
                moved_node = std::exchange(node, moved_node);
            }

            std::uint32_t moved_node_parent_index{index - 1 - moved_node.offset};
            bool moved_node_parent_is_predecessor{parent_index >= moved_node_parent_index};
            AllocatorTraits::construct(
                s_node_allocator,
                &root + index,
                std::as_const(moved_node).is_dirty,
                false,
                moved_node.offset + moved_node_parent_is_predecessor,
                moved_node.descendant_count,
                moved_node.transform
            );

            TransformNode *shift_begin{&root + new_node_index};
            TransformNode *shift_end{&root + index};
            relocate_transform_refs(node_entity_id(shift_begin), node_entity_id(shift_end), shift_begin + 1);
            shift_and_set(node_entity_id(shift_begin), node_entity_id(shift_end), entity_id);
            shift_and_set(
                node_lw_matrix(shift_begin),
                node_lw_matrix(shift_end),
                *node_lw_matrix(&parent_node) * transform_matrix(transform)
            );
            relocate_dirty_node_ptrs(shift_begin, shift_end, shift_begin + 1);

            notify_event_receivers(shift_begin + 1, shift_end + 1);

            return *new_node;
        }
    }
}

void update_dirty_transforms()
{
    std::sort(s_dirty_nodes.begin(), s_dirty_nodes.end());

    TransformNode *last_node{};
    for (auto it = s_dirty_nodes.begin(), end = s_dirty_nodes.end(); it != end; ++it)
    {
        TransformNode *node{*it};
        if (last_node != nullptr && node < last_node)
            continue;

        update_transform_tree(*node);
        last_node = node + 1 + node->descendant_count;
    }

    s_dirty_nodes.clear();
}

Math::Matrix4 transform_matrix(const Transform &transform)
{
    return Math::translation_matrix(transform.position) * Math::affine_rotation_matrix(transform.rotation) *
           Math::affine_scaling_matrix(transform.scale);
}
} // namespace Age::Core
