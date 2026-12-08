/*****************************************************************************
 * weBIGeo
 * Copyright (C) 2026 Elena Jochum
 * based on TextureOverlay by Gerald Kimmersdorfer and Patrick Komon
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *****************************************************************************/

 // draws avalanche streamlines on the terrain

#pragma once

#include "Overlay.h"
#include <memory>
#include <radix/geometry.h>
#include <webgpu/base/Buffer.h>
#include <webgpu/base/Framebuffer.h>
#include <webgpu/base/raii/Pipeline.h>
#include <webgpu/base/raii/RawBuffer.h>

namespace webgpu_engine {

class StreamlineOverlay : public Overlay {
public:
    struct Settings {
        radix::geometry::Aabb<2, double> aabb = { { 0.0, 0.0 }, { 1.0, 1.0 } }; // world-space extent
        float opacity = 1.0f;
    };
    Settings settings;

    void init(Context& ctx) override;
    void update_gpu_settings();
    // copies the cell buffer (row-major, dimensions.x * dimensions.y values) into the overlay's own buffer
    void set_buffer(webgpu::raii::RawBuffer<uint32_t>& source, glm::uvec2 dimensions);
    void draw(const WGPUCommandEncoder& command_encoder,
        const webgpu::raii::TextureView& position_view,
        const webgpu::raii::TextureView& normal_view,
        const webgpu::raii::TextureView& overlay_view,
        const WGPUBindGroup& shared_config_bg,
        const WGPUBindGroup& camera_bg,
        const webgpu::raii::TextureWithSampler& current_input,
        webgpu::raii::TextureWithSampler& target_output,
        glm::uvec2 output_size) override;

private:
// must match StreamlineOverlaySettings in streamline_overlay.wgsl: same order, same size
    struct GpuSettings {
        glm::vec2 aabb_min = glm::vec2(0.0f);
        glm::vec2 aabb_size = glm::vec2(1.0f);
        glm::uvec2 dimensions = glm::uvec2(1u); // raster size of the cell buffer
        float opacity = 1.0f;
        float _pad = 0.0f; // wgsl rounds struct up to a multiple of 8 bytes, buffer must not be smaller
    };

    webgpu::Context* m_ctx = nullptr;

    std::unique_ptr<webgpu::raii::GenericRenderPipeline> m_pipeline;
    std::unique_ptr<webgpu::Buffer<GpuSettings>> m_settings_uniform;
    std::unique_ptr<webgpu::raii::RawBuffer<uint32_t>> m_cells; // own copy of the cell buffer
    glm::uvec2 m_dimensions = glm::uvec2(1u);
};

} // namespace webgpu_engine
