#pragma once

#include <cstdint>
#include <limits>

#include "camera.hpp"
#include "comparisons.hpp"
#include "framebuffer.hpp"
#include "glfw.hpp"
#include "material.hpp"
#include "matrix.hpp"
#include "mesh.hpp"
#include "transform.hpp"

namespace Age::Gfx
{
struct DrawCall
{
    const Math::Matrix4 *lw_matrix{};
    MaterialId material_id{};
    MeshId mesh_id{};
};

using DrawCallSortKey = std::uint64_t;
using DrawCallIndex = std::uint32_t;

struct DrawCallKey
{
    DrawCallSortKey sort_key{std::numeric_limits<DrawCallSortKey>::max()};
    DrawCallIndex index{std::numeric_limits<DrawCallIndex>::max()};
};

struct Renderer
{
    static constexpr auto TYPE{Core::ComponentType::RENDERER};

    DrawCallKey draw_call_key{};
    Layer layer{};
    bool enabled{true};
};

template <typename T>
concept IsRenderable = requires(T t) {
    Utils::get_ref<Renderer>(t);
    Utils::get_const_ref<Core::TransformRef>(t);
    Utils::get_const_ref<MeshRef>(t);
    Utils::get_const_ref<MaterialRef>(t);
};

void init_rendering_system(GLFWwindow *window);

void init_renderer(
    Core::EntityId entity_id,
    Renderer &renderer,
    const Core::TransformRef &transform_ref,
    const MeshRef &mesh,
    const MaterialRef &material
);

template <IsRenderable T>
void init_renderer(Core::EntityId entity_id, const T &components)
{
    init_renderer(
        entity_id,
        Utils::get_ref<Renderer>(components),
        Utils::get_const_ref<Core::TransformRef>(components),
        Utils::get_const_ref<MeshRef>(components),
        Utils::get_const_ref<MaterialRef>(components)
    );
}

void update_renderer_transform(Core::EntityId entity_id, const Core::TransformRef &transform_ref);

void enable_renderer(Renderer &renderer);
void disable_renderer(Renderer &renderer);
void set_renderer_layer(Renderer &renderer, Layer layer);

void update_lighting(const WorldToViewMatrix &wv_matrix);

std::vector<DrawCallKey> &get_layer_draw_calls(Layer layer);
void sort_draw_calls(std::vector<DrawCallKey> &draw_call_keys);

std::vector<DrawCallKey>::const_iterator execute_draw_calls(
    Core::Less,
    DrawQueue max_draw_queue,
    std::vector<DrawCallKey>::const_iterator dc_key_it,
    std::vector<DrawCallKey>::const_iterator dc_key_end,
    const WorldToViewMatrix &wv_matrix,
    const ProjectionUniformBuffer &projection_buffer
);

std::vector<DrawCallKey>::const_iterator execute_draw_calls(
    Core::LessOrEqual,
    DrawQueue max_draw_queue,
    std::vector<DrawCallKey>::const_iterator dc_key_it,
    std::vector<DrawCallKey>::const_iterator dc_key_end,
    const WorldToViewMatrix &wv_matrix,
    const ProjectionUniformBuffer &projection_buffer
);

void prepare_rendering();
void default_render();
void complete_rendering();

using Render = void (*)();

template <Render Render>
void render()
{
    prepare_rendering();
    Render();
    complete_rendering();
}

void update_render_state();
} // namespace Age::Gfx
