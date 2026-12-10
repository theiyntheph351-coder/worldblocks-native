#pragma once
// พอร์ตจาก scripts/world/chunk_mesher.gd — C++ ล้วน ไม่พึ่ง Godot (ทดสอบแยกได้)
#include <array>
#include <cstdint>
#include <vector>

namespace wb {

struct V3 { float x, y, z; };
struct V2 { float x, y; };
struct Col { float r, g, b, a; };

struct Surface {
	std::vector<V3> verts, normals;
	std::vector<Col> colors;
	std::vector<V2> uvs, uv2s;
	std::vector<int32_t> indices;

	bool empty() const { return indices.empty(); }
	// ao = nullptr หรือ float[12] (ต่อมุม: ao, sky, block)
	void add_face(int face, float x, float y, float z, Col color, int tile, const float *ao, V2 lv);
	void add_water_face(int face, float x, float y, float z, Col color, double y0, double y1, V2 lv, bool two_sided);
	void add_cross(float x, float y, float z, int tile, V2 lv);
	void add_pane(float x, float y, float z, Col col, bool along_z);
};

struct Tables {
	uint8_t occludes[256] = {};
	uint8_t surface_of[256] = {};
	uint8_t t_sol[256] = {};
	uint8_t t_op[256] = {};
	uint8_t t_dmp[256] = {};
	uint8_t t_emit[256] = {};
	int32_t tile_top[256] = {};
	int32_t tile_side[256] = {};
	int32_t tile_bottom[256] = {};
	Col colors[256] = {};
	int world_height = 960;
	int heaven_min_y = 512;
	int atlas_cols = 16;
	int atlas_rows = 20;
	int water = 9;
	int portal = 28;
	int aether_portal = 34;
	int tall_grass = 250;
	int dead_bush = 254;
};

Tables &tables();

struct ByteView {
	const uint8_t *p = nullptr;
	int64_t n = 0;
};

class Mesher {
public:
	static constexpr int LW = 18;
	static constexpr int SLAB = 32;
	static constexpr int WIN = 16;

	// คำนวณแสงเฉพาะชั้น w_lo..w_hi (ปกติ 0..1<<30 = ทั้งเสา)
	void prepare(ByteView blocks, int max_y, ByteView px, ByteView nx, ByteView pz, ByteView nz, int w_lo, int w_hi);
	int top() const { return _top; }
	// 8 พื้นผิว (0-3 พื้นโลก/นรก, 4-7 สวรรค์)
	std::array<Surface, 8> faces(int y_lo, int y_hi);

private:
	std::vector<uint8_t> _sol, _op, _sky, _blk, _dmp;
	std::vector<uint8_t> _lay_all, _lay_self;
	ByteView _b, _px, _nx, _pz, _nz;
	int _gh = 0;
	int _top = 0;

	int raw(int x, int y, int z) const;
	int solid(int x, int y, int z) const;
	int sol_at(int x, int y, int z) const;
	V2 cell_light(int x, int y, int z) const;
	void ao(int face, int x, int y, int z, float out[12]) const;
	void add_water(Surface &b, int x, int y, int z, int n_up, const int sides[4]) const;
	static bool layer_empty(ByteView arr, int64_t lo);
	void layer_flags(int top_y);
	void compute_light(int top_y, int w_lo, int w_hi);
	int sky_start(int xx, int zz, int y_from, int top_y) const;
	void spread(std::vector<uint8_t> &light, std::vector<int32_t> &queue);
};

} // namespace wb
