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
const BAND_RADIUS: f32 = 3.0; // must match avalanche_trajectories_compute.wgsl
const DIST_SCALE: f32 = 32.0; // must match avalanche_trajectories_compute.wgsl
const LINE_WIDTH: f32 = 2.0; // in cells

// travel time in seconds of an encoded cell, see encode_cell in avalanche_trajectories_compute.wgsl
fn decode_tau(cell: u32) -> f32 {
    return f32((~cell) & 0xFFFFFFu) / TAU_SCALE;
}

// -----------------
// Claude Sonnet 5.5 assisted - TEST for smoothing the lines
// distance to the nearest line in cells, empty cells count as far away
fn decode_distance(cell: u32) -> f32 {
    if cell == 0u {
        return BAND_RADIUS;
    }
    return min(f32((~cell) >> 24u) / DIST_SCALE, BAND_RADIUS);
}

// cell value at integer cell coordinates, clamped to the raster
fn load_cell(c: vec2i) -> u32 {
    let cc = clamp(c, vec2i(0), vec2i(settings.dimensions) - 1);
    let index = u32(cc.y) * settings.dimensions.x + u32(cc.x);
    // guard: a disabled layer is only one element long
    if index >= arrayLength(&cells) {
        return 0u;
    }
    return cells[index];
}

const TAU_TOLERANCE: f32 = 2.0; // seconds, cells further from the chosen time belong to another line

// bilinear tau over the 4 cells, using only cells of the same line as the nearest cell
fn blend_tau(c00: u32, c10: u32, c01: u32, c11: u32, f: vec2f, nearest: u32) -> f32 {
    let tau_n = decode_tau(nearest);
    // var, not let: the loop indexes them with a runtime index
    var quad = array<u32, 4>(c00, c10, c01, c11);
    var weights = array<f32, 4>((1.0 - f.x) * (1.0 - f.y), f.x * (1.0 - f.y), (1.0 - f.x) * f.y, f.x * f.y);
    var tau_sum = 0.0;
    var weight_sum = 0.0;
    for (var i = 0; i < 4; i++) {
        let tau_i = decode_tau(quad[i]);
        if quad[i] != 0u && abs(tau_i - tau_n) < TAU_TOLERANCE {
            tau_sum += weights[i] * tau_i;
            weight_sum += weights[i];
        }
    }
    // the nearest cell itself can have weight 0 at the quad corner
    if weight_sum < 1e-4 {
        return tau_n;
    }
    return tau_sum / weight_sum;
}
// -------------------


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

    // position in cell units, and how many cells one screen pixel covers (for the soft edge)
    let cell_pos = uv * vec2f(settings.dimensions);
    let cells_per_pixel = fwidth(cell_pos);

    var src = vec4f(0.0);
    let aabb_max = settings.aabb_min + settings.aabb_size;
    if !(dist <= 0.0 || any(pos_ws.xy < settings.aabb_min) || any(pos_ws.xy > aabb_max)) {
        // -----------------
        // Claude Sonnet 5.5 assisted - TEST for smoothing the lines 
        // the 4 cell centres around this pixel
        let p = cell_pos - 0.5;
        let base = vec2i(floor(p));
        let f = fract(p);
        let c00 = load_cell(base);
        let c10 = load_cell(base + vec2i(1, 0));
        let c01 = load_cell(base + vec2i(0, 1));
        let c11 = load_cell(base + vec2i(1, 1));

        // the largest encoded value is the cell closest to a line (see encode_cell), 0 means no line nearby
        let nearest = max(max(c00, c10), max(c01, c11));
        if nearest != 0u {
            // bilinear interpolation of the distance
            let d = mix(mix(decode_distance(c00), decode_distance(c10), f.x),
                        mix(decode_distance(c01), decode_distance(c11), f.x), f.y);

            // soft edge about one screen pixel wide, but never beyond the band
            let half_width = 0.5 * LINE_WIDTH;
            let aa = clamp(max(cells_per_pixel.x, cells_per_pixel.y), 0.01, BAND_RADIUS - half_width);
            let coverage = 1.0 - smoothstep(half_width - aa, half_width + aa, d);

            // tau blended over the cells of the same line, different lines are not mixed
            let t = clamp(blend_tau(c00, c10, c01, c11, f, nearest) / MAX_TAU, 0.0, 1.0);
            // violet at release point, yellow later
            let colour = mix(vec3f(0.50, 0.31, 0.62), vec3f(1.0, 0.87, 0.43), t);
            let a = coverage * settings.opacity;
            src = vec4f(colour * a, a);
            // -----------------
        }
    }

    //Blend over previous overlay in premultiplied alpha space:
    let bg = textureLoad(background, tci, 0);
    return vec4f(src.rgb + bg.rgb * (1.0 - src.a), src.a + bg.a * (1.0 - src.a));
}
