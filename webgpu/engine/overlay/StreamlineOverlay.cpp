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

#include "StreamlineOverlay.h"

#include "webgpu/engine/Context.h"
#include <webgpu/base/RenderResourceRegistry.h>
#include <webgpu/base/raii/BindGroup.h>
#include <webgpu/base/raii/BindGroupLayout.h>
#include <webgpu/base/raii/RenderPassEncoder.h>

namespace webgpu_engine {

void StreamlineOverlay::init(Context& context)
{
    webgpu::Context& ctx = context.webgpu_ctx();
    m_ctx = &ctx;

    // shader and layout are shared by all instances, the registry ignores repeated registrations
    auto& reg = ctx.resource_registry();
    reg.register_shader("streamline_overlay", "webgpu_engine::overlays/streamline_overlay");
    reg.register_bind_group_layout("streamline_overlay", [](WGPUDevice device) {
        WGPUBindGroupLayoutEntry position_entry {};
        position_entry.binding = 0;
        position_entry.visibility = WGPUShaderStage_Fragment;
        position_entry.texture.sampleType = WGPUTextureSampleType_UnfilterableFloat;
        position_entry.texture.viewDimension = WGPUTextureViewDimension_2D;

        WGPUBindGroupLayoutEntry settings_entry {};
        settings_entry.binding = 1;
        settings_entry.visibility = WGPUShaderStage_Fragment;
        settings_entry.buffer.type = WGPUBufferBindingType_Uniform;

        WGPUBindGroupLayoutEntry background_entry {};
        background_entry.binding = 2;
        background_entry.visibility = WGPUShaderStage_Fragment;
        background_entry.texture.sampleType = WGPUTextureSampleType_UnfilterableFloat;
        background_entry.texture.viewDimension = WGPUTextureViewDimension_2D;

        WGPUBindGroupLayoutEntry cells_entry {};
        cells_entry.binding = 3;
        cells_entry.visibility = WGPUShaderStage_Fragment;
        cells_entry.buffer.type = WGPUBufferBindingType_ReadOnlyStorage;

        return std::make_unique<webgpu::raii::BindGroupLayout>(device,
            std::vector<WGPUBindGroupLayoutEntry> { position_entry, settings_entry, background_entry, cells_entry },
            "streamline overlay bind group layout");
    });

    // the pipeline belongs to this instance, it is rebuilt on shader hot reload (F5)
    reg.register_pipeline([this](WGPUDevice device, const webgpu::RenderResourceRegistry& reg) {
        webgpu::FramebufferFormat format {};
        format.depth_format = WGPUTextureFormat_Undefined;
        format.color_formats = { WGPUTextureFormat_RGBA8Unorm };

        m_pipeline = std::make_unique<webgpu::raii::GenericRenderPipeline>(device,
            reg.shader("streamline_overlay"),
            reg.shader("streamline_overlay"),
            std::vector<webgpu::util::SingleVertexBufferInfo> {},
            format,
            std::vector<const webgpu::raii::BindGroupLayout*> {
                &reg.bind_group_layout("shared_config"),
                &reg.bind_group_layout("camera"),
                &reg.bind_group_layout("streamline_overlay"),
            });
    });

    m_settings_uniform = std::make_unique<webgpu::Buffer<GpuSettings>>(ctx.device(), WGPUBufferUsage_CopyDst | WGPUBufferUsage_Uniform);
    // one empty cell until graph delivers data, bind group needs valid buffer
    m_cells = std::make_unique<webgpu::raii::RawBuffer<uint32_t>>(ctx.device(), WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst, 1, "streamline overlay cells");
    update_gpu_settings();
}

void StreamlineOverlay::update_gpu_settings()
{
    m_settings_uniform->data.aabb_min = glm::vec2(settings.aabb.min);
    m_settings_uniform->data.aabb_size = glm::vec2(settings.aabb.size());
    m_settings_uniform->data.dimensions = m_dimensions;
    m_settings_uniform->data.opacity = settings.opacity;
    m_settings_uniform->update_gpu_data(m_ctx->queue());
}

// overlay reads simulation buffer
void StreamlineOverlay::set_buffer(webgpu::raii::RawBuffer<uint32_t>& source, glm::uvec2 dimensions)
{
    // simulation recreates its buffers on every run, so keep own copy
    if (m_cells->size() != source.size())
        m_cells = std::make_unique<webgpu::raii::RawBuffer<uint32_t>>(
            m_ctx->device(), WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst, source.size(), "streamline overlay cells");
    source.copy_to_buffer(m_ctx->device(), *m_cells); // gpu to gpu, queued after the simulation's work
    m_dimensions = dimensions;
    update_gpu_settings();
}


void StreamlineOverlay::draw(const WGPUCommandEncoder& command_encoder,
    const webgpu::raii::TextureView& position_view,
    const webgpu::raii::TextureView& /*normal_view*/,
    const webgpu::raii::TextureView& /*overlay_view*/,
    const WGPUBindGroup& shared_config_bg,
    const WGPUBindGroup& camera_bg,
    const webgpu::raii::TextureWithSampler& current_input,
    webgpu::raii::TextureWithSampler& target_output,
    glm::uvec2 /*output_size*/)
{
    assert(m_pipeline);

    // binding numbers must match streamline_overlay.wgsl
    webgpu::raii::BindGroup bind_group(m_ctx->device(),
        m_ctx->resource_registry().bind_group_layout("streamline_overlay"),
        std::vector<WGPUBindGroupEntry> {
            position_view.create_bind_group_entry(0),
            m_settings_uniform->raw_buffer().create_bind_group_entry(1),
            current_input.texture_view().create_bind_group_entry(2),
            m_cells->create_bind_group_entry(3),
        },
        "streamline overlay bind group");

    // the fullscreen triangle writes every pixel, so the load op does not matter
    WGPURenderPassColorAttachment color_attachment {};
    color_attachment.view = target_output.texture_view().handle();
    color_attachment.depthSlice = WGPU_DEPTH_SLICE_UNDEFINED;
    color_attachment.loadOp = WGPULoadOp_Clear;
    color_attachment.storeOp = WGPUStoreOp_Store;
    color_attachment.clearValue = { 0.0, 0.0, 0.0, 0.0 };

    WGPURenderPassDescriptor render_pass_desc {};
    render_pass_desc.label = WGPUStringView { .data = "streamline overlay render pass", .length = WGPU_STRLEN };
    render_pass_desc.colorAttachmentCount = 1;
    render_pass_desc.colorAttachments = &color_attachment;

    webgpu::raii::RenderPassEncoder render_pass(command_encoder, render_pass_desc);
    wgpuRenderPassEncoderSetPipeline(render_pass.handle(), m_pipeline->pipeline().handle());
    wgpuRenderPassEncoderSetBindGroup(render_pass.handle(), 0, shared_config_bg, 0, nullptr);
    wgpuRenderPassEncoderSetBindGroup(render_pass.handle(), 1, camera_bg, 0, nullptr);
    wgpuRenderPassEncoderSetBindGroup(render_pass.handle(), 2, bind_group.handle(), 0, nullptr);
    wgpuRenderPassEncoderDraw(render_pass.handle(), 3, 1, 0, 0); // one triangle covering the screen
}

} // namespace webgpu_engine
