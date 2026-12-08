/*****************************************************************************
 * weBIGeo
 * Copyright (C) 2026 Elena Jochum
 * based on OverlayRenderNode by Gerald Kimmersdorfer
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

#include "StreamlineOverlayNode.h"

#include "nucleus/srs.h"
#include <webgpu/base/raii/RawBuffer.h>
#include <webgpu/engine/Context.h>
#include <webgpu/engine/overlay/OverlayRenderer.h>
#include <webgpu/engine/overlay/StreamlineOverlay.h>

namespace webgpu_compute::nodes {

StreamlineOverlayNode::StreamlineOverlayNode(webgpu_engine::Context& context)
    : Node(
          {
              InputSocket(*this, "region aabb", data_type<const radix::geometry::Aabb<2, double>*>()),
              InputSocket(*this, "raster dimensions", data_type<glm::uvec2>()),
              InputSocket(*this, "streamline buffer", data_type<webgpu::raii::RawBuffer<uint32_t>*>()),
          },
          {})
    , m_context(&context)
{
}

void StreamlineOverlayNode::run_impl()
{
    if (!input_socket("region aabb").is_socket_connected() || !input_socket("raster dimensions").is_socket_connected()
        || !input_socket("streamline buffer").is_socket_connected()) {
        complete_run();
        return;
    }
    const auto* aabb = std::get<data_type<const radix::geometry::Aabb<2, double>*>()>(input_socket("region aabb").get_connected_data());
    const auto dimensions = std::get<data_type<glm::uvec2>()>(input_socket("raster dimensions").get_connected_data());
    auto* buffer = std::get<data_type<webgpu::raii::RawBuffer<uint32_t>*>()>(input_socket("streamline buffer").get_connected_data());

    // create the overlay on the first run, or again if the user deleted it in the overlay panel
    auto overlay = m_overlay.lock();
    if (!overlay) {
        overlay = std::make_shared<webgpu_engine::StreamlineOverlay>();
        overlay->name = "Streamlines";
        m_context->overlay_renderer()->add_overlay(overlay);
        m_overlay = overlay;
    }

    // same trim as OverlayRenderNode so both overlays line up (see the TODO there)
    radix::geometry::Aabb<2, double> trimmed = *aabb;
    trimmed.max -= glm::dvec2(nucleus::srs::tile_width(18) / 65, nucleus::srs::tile_height(18) / 65);
    overlay->settings.aabb = trimmed;
    overlay->set_buffer(*buffer, dimensions); // also uploads the settings

    m_context->request_redraw(); // rendering is on demand
    complete_run();
}

} // namespace webgpu_compute::nodes