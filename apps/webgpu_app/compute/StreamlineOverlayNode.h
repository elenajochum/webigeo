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

#pragma once

#include <memory>
#include <radix/geometry.h>
#include <webgpu/compute/nodes/Node.h>

namespace webgpu_engine {
class Context;
class StreamlineOverlay;
} // namespace webgpu_engine

namespace webgpu_compute::nodes {

// forwards streamline data from the graph to a StreamlineOverlay managed by the OverlayRenderer
// Unlike a base compute node it knows the rendering layer.
class StreamlineOverlayNode : public Node {
    Q_OBJECT

public:
    NODE_TYPE_NAME(StreamlineOverlayNode)

    explicit StreamlineOverlayNode(webgpu_engine::Context& context);

public slots:
    void run_impl() override;

private:
    webgpu_engine::Context* m_context;
    
    std::weak_ptr<webgpu_engine::StreamlineOverlay> m_overlay; // weak: the user may delete it in the gui
};

} // namespace webgpu_compute::nodes
