#include "native_chunk_mesher.h"
#include "mesher_core.h"

#include <algorithm>
#include <cstring>

#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/packed_vector3_array.hpp>

using namespace godot;

static_assert(sizeof(Vector3) == sizeof(wb::V3), "Vector3 layout");
static_assert(sizeof(Vector2) == sizeof(wb::V2), "Vector2 layout");
static_assert(sizeof(Color) == sizeof(wb::Col), "Color layout");

void NativeChunkMesher::_bind_methods() {
	ClassDB::bind_method(D_METHOD("setup_tables", "cfg"), &NativeChunkMesher::setup_tables);
	ClassDB::bind_method(D_METHOD("build", "blocks", "max_y", "nb_px", "nb_nx", "nb_pz", "nb_nz"), &NativeChunkMesher::build);
	ClassDB::bind_method(D_METHOD("build_slabs", "blocks", "max_y", "nb_px", "nb_nx", "nb_pz", "nb_nz"), &NativeChunkMesher::build_slabs);
	ClassDB::bind_method(D_METHOD("rebuild_slabs", "blocks", "max_y", "nb_px", "nb_nx", "nb_pz", "nb_nz", "cache", "y_lo", "y_hi"), &NativeChunkMesher::rebuild_slabs);
	ClassDB::bind_method(D_METHOD("merge_slabs", "slabs"), &NativeChunkMesher::merge_slabs);
}

static void fill_u8(uint8_t *dst, const Variant &v) {
	PackedByteArray a = v;
	int n = (int)std::min<int64_t>(a.size(), 255);
	for (int i = 0; i < n; i++) {
		dst[i] = a[i];
	}
}

static void fill_i32(int32_t *dst, const Variant &v) {
	PackedInt32Array a = v;
	int n = (int)std::min<int64_t>(a.size(), 255);
	for (int i = 0; i < n; i++) {
		dst[i] = a[i];
	}
}

void NativeChunkMesher::setup_tables(const Dictionary &cfg) {
	wb::Tables &T = wb::tables();
	fill_u8(T.occludes, cfg["occludes"]);
	fill_u8(T.surface_of, cfg["surface_of"]);
	fill_u8(T.t_sol, cfg["t_sol"]);
	fill_u8(T.t_op, cfg["t_op"]);
	fill_u8(T.t_dmp, cfg["t_dmp"]);
	fill_u8(T.t_emit, cfg["t_emit"]);
	fill_i32(T.tile_top, cfg["tile_top"]);
	fill_i32(T.tile_side, cfg["tile_side"]);
	fill_i32(T.tile_bottom, cfg["tile_bottom"]);
	PackedColorArray cols = cfg["colors"];
	int n = (int)std::min<int64_t>(cols.size(), 255);
	for (int i = 0; i < n; i++) {
		Color c = cols[i];
		T.colors[i] = wb::Col{ c.r, c.g, c.b, c.a };
	}
	T.world_height = cfg["world_height"];
	T.heaven_min_y = cfg["heaven_min_y"];
	T.atlas_cols = cfg["atlas_cols"];
	T.atlas_rows = cfg["atlas_rows"];
	T.water = cfg["water"];
	T.portal = cfg["portal"];
	T.aether_portal = cfg["aether_portal"];
	T.tall_grass = cfg["tall_grass"];
	T.dead_bush = cfg["dead_bush"];
}

static wb::ByteView view_of(const PackedByteArray &a) {
	return wb::ByteView{ a.ptr(), (int64_t)a.size() };
}

static Array to_arrays(const wb::Surface &s) {
	if (s.indices.empty()) {
		return Array();
	}
	int64_t n = (int64_t)s.verts.size();
	PackedVector3Array v;
	PackedVector3Array nr;
	PackedColorArray c;
	PackedVector2Array uv;
	PackedVector2Array uv2;
	PackedInt32Array ix;
	v.resize(n);
	nr.resize(n);
	c.resize(n);
	uv.resize(n);
	uv2.resize(n);
	ix.resize((int64_t)s.indices.size());
	std::memcpy(v.ptrw(), s.verts.data(), n * sizeof(wb::V3));
	std::memcpy(nr.ptrw(), s.normals.data(), n * sizeof(wb::V3));
	std::memcpy(c.ptrw(), s.colors.data(), n * sizeof(wb::Col));
	std::memcpy(uv.ptrw(), s.uvs.data(), n * sizeof(wb::V2));
	std::memcpy(uv2.ptrw(), s.uv2s.data(), n * sizeof(wb::V2));
	std::memcpy(ix.ptrw(), s.indices.data(), s.indices.size() * sizeof(int32_t));
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = v;
	arrays[Mesh::ARRAY_NORMAL] = nr;
	arrays[Mesh::ARRAY_COLOR] = c;
	arrays[Mesh::ARRAY_TEX_UV] = uv;
	arrays[Mesh::ARRAY_TEX_UV2] = uv2;
	arrays[Mesh::ARRAY_INDEX] = ix;
	return arrays;
}

static Array faces_to_array(wb::Mesher &m, int y_lo, int y_hi) {
	std::array<wb::Surface, 8> f = m.faces(y_lo, y_hi);
	Array out;
	for (int k = 0; k < 8; k++) {
		out.append(to_arrays(f[k]));
	}
	return out;
}

Array NativeChunkMesher::build(const PackedByteArray &blocks, int max_y, const PackedByteArray &nb_px,
		const PackedByteArray &nb_nx, const PackedByteArray &nb_pz, const PackedByteArray &nb_nz) {
	wb::Mesher m;
	m.prepare(view_of(blocks), max_y, view_of(nb_px), view_of(nb_nx), view_of(nb_pz), view_of(nb_nz), 0, 1 << 30);
	return faces_to_array(m, 0, 1 << 30);
}

Array NativeChunkMesher::build_slabs(const PackedByteArray &blocks, int max_y, const PackedByteArray &nb_px,
		const PackedByteArray &nb_nx, const PackedByteArray &nb_pz, const PackedByteArray &nb_nz) {
	wb::Mesher m;
	m.prepare(view_of(blocks), max_y, view_of(nb_px), view_of(nb_nx), view_of(nb_pz), view_of(nb_nz), 0, 1 << 30);
	Array out;
	int n = m.top() / wb::Mesher::SLAB + 1;
	for (int s = 0; s < n; s++) {
		out.append(faces_to_array(m, s * wb::Mesher::SLAB, s * wb::Mesher::SLAB + wb::Mesher::SLAB - 1));
	}
	return out;
}

Array NativeChunkMesher::rebuild_slabs(const PackedByteArray &blocks, int max_y, const PackedByteArray &nb_px,
		const PackedByteArray &nb_nx, const PackedByteArray &nb_pz, const PackedByteArray &nb_nz,
		const Array &cache, int y_lo, int y_hi) {
	const int SLAB = wb::Mesher::SLAB;
	int n = std::min(max_y, wb::tables().world_height - 1) / SLAB + 1;
	if (cache.size() != n) {
		return build_slabs(blocks, max_y, nb_px, nb_nx, nb_pz, nb_nz);
	}
	int s0 = std::clamp(y_lo / SLAB, 0, n - 1);
	int s1 = std::clamp(y_hi / SLAB, 0, n - 1);
	wb::Mesher m;
	m.prepare(view_of(blocks), max_y, view_of(nb_px), view_of(nb_nx), view_of(nb_pz), view_of(nb_nz),
			s0 * SLAB - wb::Mesher::WIN, (s1 + 1) * SLAB - 1 + wb::Mesher::WIN);
	Array out = cache.duplicate();
	for (int s = s0; s <= s1; s++) {
		out[s] = faces_to_array(m, s * SLAB, s * SLAB + SLAB - 1);
	}
	return out;
}

Array NativeChunkMesher::merge_slabs(const Array &slabs) {
	Array out;
	for (int k = 0; k < 8; k++) {
		PackedVector3Array verts;
		PackedVector3Array normals;
		PackedColorArray colors;
		PackedVector2Array uvs;
		PackedVector2Array uv2s;
		PackedInt32Array indices;
		for (int64_t si = 0; si < slabs.size(); si++) {
			Array sl = slabs[si];
			Array a = sl[k];
			if (a.is_empty()) {
				continue;
			}
			int64_t off = verts.size();
			verts.append_array(PackedVector3Array(a[Mesh::ARRAY_VERTEX]));
			normals.append_array(PackedVector3Array(a[Mesh::ARRAY_NORMAL]));
			colors.append_array(PackedColorArray(a[Mesh::ARRAY_COLOR]));
			uvs.append_array(PackedVector2Array(a[Mesh::ARRAY_TEX_UV]));
			uv2s.append_array(PackedVector2Array(a[Mesh::ARRAY_TEX_UV2]));
			PackedInt32Array ix = a[Mesh::ARRAY_INDEX];
			int64_t base = indices.size();
			indices.resize(base + ix.size());
			int32_t *dst = indices.ptrw();
			const int32_t *src = ix.ptr();
			for (int64_t i = 0; i < ix.size(); i++) {
				dst[base + i] = src[i] + (int32_t)off;
			}
		}
		if (indices.size() == 0) {
			out.append(Array());
			continue;
		}
		Array arrays;
		arrays.resize(Mesh::ARRAY_MAX);
		arrays[Mesh::ARRAY_VERTEX] = verts;
		arrays[Mesh::ARRAY_NORMAL] = normals;
		arrays[Mesh::ARRAY_COLOR] = colors;
		arrays[Mesh::ARRAY_TEX_UV] = uvs;
		arrays[Mesh::ARRAY_TEX_UV2] = uv2s;
		arrays[Mesh::ARRAY_INDEX] = indices;
		out.append(arrays);
	}
	return out;
}
