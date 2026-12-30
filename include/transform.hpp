#pragma once

#include <iostream>

#include "ecs.hpp"
#include "matrix.hpp"
#include "quaternion.hpp"
#include "vector.hpp"

namespace Age::Core
{
struct Transform
{
    Math::Vector3 position{0.0f, 0.0f, 0.0f};
    Math::Quaternion rotation{1.0f, 0.0f, 0.0f, 0.0f};
    Math::Vector3 scale{1.0f, 1.0f, 1.0f};
};

std::ostream &operator<<(std::ostream &out, const Transform &transform);

struct TransformNode
{
    std::uint32_t is_dirty : 1 {};
    std::uint32_t is_root : 1 {};
    std::uint32_t offset : 30 {}; // root: capacity, non-root: offset from parent
    std::uint32_t descendant_count{};
    Transform transform{};
};

class TransformRef
{
  public:
    static constexpr auto TYPE{ComponentType::TRANSFORM_REF};

  private:
    TransformNode &transform_node;

  public:
    TransformRef(TransformNode &transform_node);

    const Transform &transform() const;
    // Accessing the transform marks it as dirty.
    Transform &transform();

    const Math::Vector3 &position() const;
    const Math::Quaternion &rotation() const;
    const Math::Vector3 &scale() const;

    const Math::Matrix4 &local_to_world_matrix() const;

  private:
    void set_dirty();

    template <typename... TComponents>
    friend IdentifiedComponents<TransformRef, TComponents...> create_entity(const Transform &, const TComponents &...);
    template <typename... TComponents>
    friend IdentifiedComponents<TransformRef, TComponents...> create_entity(
        const Transform &, const TransformRef &, const TComponents &...
    );
};

void init_transform_system();

TransformNode &add_transform(EntityId entity_id, const Transform &transform);
TransformNode &add_transform(EntityId entity_id, const Transform &transform, TransformNode &parent_node);

template <typename... TComponents>
IdentifiedComponents<TransformRef, TComponents...> create_entity(
    const Transform &transform, const TComponents &...components
)
{
    EntityId entity_id{generate_entity_id()};
    return IdentifiedComponents{
        entity_id, create_entity(entity_id, TransformRef{add_transform(entity_id, transform)}, components...)
    };
}

template <typename... TComponents>
IdentifiedComponents<TransformRef, TComponents...> create_entity(
    const Transform &transform, const TransformRef &parent, const TComponents &...components
)
{
    EntityId entity_id{generate_entity_id()};
    return IdentifiedComponents{
        entity_id,
        create_entity(
            entity_id, TransformRef{add_transform(entity_id, transform, parent.transform_node)}, components...
        )
    };
}

void update_dirty_transforms();

Math::Matrix4 transform_matrix(const Transform &transform);
} // namespace Age::Core
