// ทดสอบ mesher_core แบบไม่ต้องใช้ Godot:  g++ -O2 -std=c++17 -I../src test_core.cpp ../src/mesher_core.cpp -o t && ./t
#include "mesher_core.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>

using namespace wb;
static int fails = 0;
#define CHECK(c, msg) do { if (!(c)) { printf("FAIL: %s (line %d)\n", msg, __LINE__); fails++; } } while (0)

enum { AIR = 0, STONE = 2, WATER = 9, LAVA = 10, GLOW = 24, LEAF = 244, GRASSP = 250, PORTAL = 28 };

static void setup() {
	Tables &T = tables();
	for (int id = 1; id < 255; id++) {
		T.occludes[id] = 1; T.t_sol[id] = 1; T.t_op[id] = 1;
		T.tile_top[id] = id % 300; T.tile_side[id] = id % 300 + 1; T.tile_bottom[id] = id % 300;
		T.colors[id] = Col{ 0.5f, 0.5f, 0.5f, 1.0f };
	}
	T.occludes[WATER] = 0; T.t_sol[WATER] = 0; T.t_op[WATER] = 0; T.surface_of[WATER] = 1;
	T.occludes[LAVA] = 1; T.surface_of[LAVA] = 2; T.t_emit[LAVA] = 15;
	T.surface_of[GLOW] = 2; T.t_emit[GLOW] = 15;
	T.occludes[LEAF] = 0; T.t_op[LEAF] = 0; T.t_dmp[LEAF] = 1;
	T.occludes[PORTAL] = 0; T.t_sol[PORTAL] = 0; T.t_op[PORTAL] = 0;
	for (int id = 250; id <= 254; id++) { T.occludes[id] = 0; T.t_sol[id] = 0; T.t_op[id] = 0; }
	T.world_height = 320; T.heaven_min_y = 100000;
}

struct Chunk { std::vector<uint8_t> b; };
static Chunk make(int h) { Chunk c; c.b.assign((size_t)h << 8, 0); return c; }
static void set(Chunk &c, int x, int y, int z, int id) { c.b[((size_t)y << 8) | (z << 4) | x] = (uint8_t)id; }
static ByteView view(const Chunk &c) { return ByteView{ c.b.data(), (int64_t)c.b.size() }; }

static bool valid(const Surface &s) {
	size_t n = s.verts.size();
	if (s.normals.size() != n || s.colors.size() != n || s.uvs.size() != n || s.uv2s.size() != n) return false;
	if (s.indices.size() % 3) return false;
	for (int i : s.indices) if (i < 0 || (size_t)i >= n) return false;
	return true;
}
static bool same(const Surface &a, const Surface &b) {
	return a.verts.size() == b.verts.size() && a.indices == b.indices &&
		!memcmp(a.verts.data(), b.verts.data(), a.verts.size() * sizeof(V3)) &&
		!memcmp(a.colors.data(), b.colors.data(), a.colors.size() * sizeof(Col)) &&
		!memcmp(a.uv2s.data(), b.uv2s.data(), a.uv2s.size() * sizeof(V2)) &&
		!memcmp(a.uvs.data(), b.uvs.data(), a.uvs.size() * sizeof(V2));
}

int main() {
	setup();
	// 1) พื้นเรียบ 10 ชั้น + เพื่อนบ้านเหมือนกัน → เห็นเฉพาะหน้าบน 256 หน้า
	{
		Chunk c = make(40);
		for (int y = 0; y < 10; y++) for (int z = 0; z < 16; z++) for (int x = 0; x < 16; x++) set(c, x, y, z, STONE);
		Mesher m; m.prepare(view(c), 12, view(c), view(c), view(c), view(c), 0, 1 << 30);
		auto s = m.faces(0, 1 << 30);
		// y=0 ไม่มีบล็อกข้างล่าง (n_dn = 0) → หน้าล่าง 256 + หน้าบน 256 (ตรงกับ GDScript)
		CHECK(s[0].verts.size() == 512 * 4, "flat: 512 faces (บน+ล่าง)");
		CHECK(s[0].indices.size() == 512 * 6, "flat: indices");
		CHECK(valid(s[0]), "flat: valid");
		int top = 0; bool allao = true, allsky = true;
		for (size_t i = 0; i < s[0].verts.size(); i++) {
			if (s[0].normals[i].y == 1.0f) {
				top++;
				if (s[0].colors[i].r != 1.0f) allao = false; // มี texture → ฐานสีขาว
				if (s[0].uv2s[i].x != 1.0f) allsky = false;
			}
		}
		CHECK(top == 256 * 4, "flat: หน้าบน 256");
		CHECK(allao, "flat: AO เต็ม ไม่มีสีเพี้ยน");
		CHECK(allsky, "flat: แสงฟ้า 15/15 เหนือพื้น");
		for (int k = 1; k < 8; k++) CHECK(s[k].empty(), "flat: พื้นผิวอื่นว่าง");
	}
	// 2) บล็อกลอย 1 ก้อน → 6 หน้า
	{
		Chunk c = make(40); Chunk e; set(c, 5, 20, 5, STONE);
		Mesher m; m.prepare(view(c), 21, ByteView{}, ByteView{}, ByteView{}, ByteView{}, 0, 1 << 30);
		auto s = m.faces(0, 1 << 30);
		CHECK(s[0].verts.size() == 24 && s[0].indices.size() == 36, "single: 6 หน้า");
		CHECK(valid(s[0]), "single: valid");
	}
	// 3) น้ำ + พืช + ลาวา + ประตู + ใบไม้
	{
		Chunk c = make(60);
		for (int z = 0; z < 16; z++) for (int x = 0; x < 16; x++) { set(c, x, 0, z, STONE); set(c, x, 1, z, STONE); }
		set(c, 3, 2, 3, WATER); set(c, 4, 2, 3, WATER); set(c, 3, 3, 3, WATER);
		set(c, 8, 2, 8, GRASSP); set(c, 10, 2, 10, LAVA); set(c, 12, 5, 12, PORTAL); set(c, 7, 6, 7, LEAF); set(c, 2, 2, 12, GLOW);
		Mesher m; m.prepare(view(c), 8, ByteView{}, ByteView{}, ByteView{}, ByteView{}, 0, 1 << 30);
		auto s = m.faces(0, 1 << 30);
		for (int k = 0; k < 8; k++) CHECK(valid(s[k]), "mix: valid");
		CHECK(!s[1].empty(), "mix: มีน้ำ");
		CHECK(!s[2].empty(), "mix: มีเรืองแสง");
		CHECK(!s[3].empty(), "mix: มีประตู");
	}
	// 4) สุ่มภูมิประเทศ: แสงแบบหน้าต่าง (rebuild) ต้องได้ผลเท่ากับคำนวณทั้งเสา ทุกแถบ
	{
		std::mt19937 rng(12345);
		int bad = 0, total = 0;
		for (int trial = 0; trial < 12; trial++) {
			const int H = 130;
			Chunk nb[5];
			for (auto &ch : nb) {
				ch = make(H);
				for (int z = 0; z < 16; z++) for (int x = 0; x < 16; x++) {
					int h = 40 + (int)(rng() % 50);
					for (int y = 0; y < h; y++) set(ch, x, y, z, STONE);
					if (rng() % 9 == 0) set(ch, x, h, z, WATER);
					if (rng() % 17 == 0) set(ch, x, h + 1, z, LEAF);
					if (rng() % 40 == 0) set(ch, x, h / 2, z, AIR);
					if (rng() % 80 == 0) set(ch, x, h / 2, z, GLOW);
				}
			}
			Mesher full; full.prepare(view(nb[0]), H - 1, view(nb[1]), view(nb[2]), view(nb[3]), view(nb[4]), 0, 1 << 30);
			int n = (H - 1) / Mesher::SLAB + 1;
			for (int s0 = 0; s0 < n; s0++) {
				auto ref = full.faces(s0 * Mesher::SLAB, s0 * Mesher::SLAB + Mesher::SLAB - 1);
				Mesher win; win.prepare(view(nb[0]), H - 1, view(nb[1]), view(nb[2]), view(nb[3]), view(nb[4]),
						s0 * Mesher::SLAB - Mesher::WIN, (s0 + 1) * Mesher::SLAB - 1 + Mesher::WIN);
				auto got = win.faces(s0 * Mesher::SLAB, s0 * Mesher::SLAB + Mesher::SLAB - 1);
				for (int k = 0; k < 8; k++) { total++; if (!same(ref[k], got[k])) bad++; if (!valid(ref[k])) bad++; }
			}
		}
		printf("window-vs-full: %d/%d พื้นผิวตรงกัน\n", total - bad, total);
		CHECK(bad == 0, "window light == full light");
	}
	printf(fails ? "FAILED %d\n" : "ALL OK\n", fails);
	return fails ? 1 : 0;
}
