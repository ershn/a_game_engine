#pragma once

#include "ecs.hpp"
#include "transform.hpp"

namespace Age::Gfx
{
void update_renderer_transform(Core::EntityId entity_id, const Core::TransformRef &transform_ref);
}
