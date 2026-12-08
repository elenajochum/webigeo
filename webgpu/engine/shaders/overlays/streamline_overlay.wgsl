/*****************************************************************************
* weBIGeo
* Copyright (C) 2026 Elena Jochum
* based on texture_overlay.wgsl by Gerald Kimmersdorfer and Patrick Komon
*
* This program is free software : you can redistribute it and / or modify
* it under the terms of the GNU General Public License as published by
* the Free Software Foundation, either version 3 of the License, or
* (at your option) any later version.
*
* This program is distributed in the hope that it will be useful,
* but WITHOUT ANY WARRANTY; without even the implied warranty of
* MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
* GNU General Public License for more details.
*
* You should have received a copy of the GNU General Public License
* along with this program. If not, see <http : //www.gnu.org/licenses/>.
*****************************************************************************/

// draws avalanche streamlines draped on the terrain

///use util/shared_config
///use util/camera_config
///use screen_pass_vert

@group(0) @binding(0) var<uniform> conf: shared_config;
@group(1) @binding(0) var<uniform> camera: camera_config;
@group(2) @binding(0) var position_texture: texture_2d<f32>;
@group(2) @binding(1) var<uniform> settings: StreamlineOverlaySettings;
@group(2) @binding(2) var background: texture_2d<f32>; // ping-pong: previous overlay state (premultiplied)

struct StreamlineOverlaySettings {
    aabb_min: vec2f,
    aabb_size: vec2f,
    opacity: f32,
}

@fragment
fn fragmentMain(in: VertexOut) -> @location(0) vec4f {
    let tci = vec2i(in.position.xy);
    let pos_dist = textureLoad(position_texture, tci, 0);
    let pos_cws = pos_dist.xyz;
    let dist = length(pos_cws);
    let pos_ws = pos_cws + camera.position.xyz;

    // position inside the simulation region in [0,1], v points south like raster rows
    let uv = vec2f(
        (pos_ws.x - settings.aabb_min.x) / settings.aabb_size.x,
        1.0 - (pos_ws.y - settings.aabb_min.y) / settings.aabb_size.y
    );

    var src = vec4f(0.0);
    let aabb_max = settings.aabb_min + settings.aabb_size;
    if !(dist <= 0.0 || any(pos_ws.xy < settings.aabb_min) || any(pos_ws.xy > aabb_max)) {
        // placeholder: colour the simulation region violet
        let a = 0.3 * settings.opacity;
        src = vec4f(vec3f(0.44, 0.29, 0.59) * a, a);
    }

    //Blend over previous overlay in premultiplied alpha space:
    let bg = textureLoad(background, tci, 0);
    return vec4f(src.rgb + bg.rgb * (1.0 - src.a), src.a + bg.a * (1.0 - src.a));
}
