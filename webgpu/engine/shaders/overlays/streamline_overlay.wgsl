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
@group(2) @binding(3) var<storage, read> cells: array<u32>; // row-major raster over the region, row 0 = north

struct StreamlineOverlaySettings {
    aabb_min: vec2f,
    aabb_size: vec2f,
    dimensions: vec2u,
    opacity: f32,
}

const TAU_SCALE: f32 = 100.0; // must match avalanche_trajectories_compute.wgsl
const MAX_TAU: f32 = 60.0; // seconds shown as the brightest colour, debug for now

// travel time in seconds of an encoded cell, see encode_cell in avalanche_trajectories_compute.wgsl
fn decode_tau(cell: u32) -> f32 {
    return f32((~cell) & 0xFFFFFFu) / TAU_SCALE;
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
        // nearest cell for this pixel
        let cell = min(vec2u(uv * vec2f(settings.dimensions)), settings.dimensions - 1u);
        let index = cell.y * settings.dimensions.x + cell.x;
        // guard: a disabled layer is only one element long
        if index < arrayLength(&cells) && cells[index] != 0u {
            let t = clamp(decode_tau(cells[index]) / MAX_TAU, 0.0, 1.0);
            // black at release point, white later (debug)
            let colour = mix(vec3f(0.0, 0.0, 0.0), vec3f(1.0, 1.0, 1.0), t);
            src = vec4f(colour * settings.opacity, settings.opacity);
        }
    }

    //Blend over previous overlay in premultiplied alpha space:
    let bg = textureLoad(background, tci, 0);
    return vec4f(src.rgb + bg.rgb * (1.0 - src.a), src.a + bg.a * (1.0 - src.a));
}
