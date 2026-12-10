#include "mesher_core.h"

#include <algorithm>
#include <cmath>

namespace wb {

namespace {

const V3 FACE_NORMALS[6] = {
	{ 0, 1, 0 }, { 0, -1, 0 }, { 1, 0, 0 }, { -1, 0, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
};
const V3 FACE_CORNERS[6][4] = {
	{ { 0, 1, 0 }, { 0, 1, 1 }, { 1, 1, 1 }, { 1, 1, 0 } },
	{ { 0, 0, 0 }, { 1, 0, 0 }, { 1, 0, 1 }, { 0, 0, 1 } },
	{ { 1, 0, 0 }, { 1, 1, 0 }, { 1, 1, 1 }, { 1, 0, 1 } },
	{ { 0, 0, 0 }, { 0, 0, 1 }, { 0, 1, 1 }, { 0, 1, 0 } },
	{ { 0, 0, 1 }, { 1, 0, 1 }, { 1, 1, 1 }, { 0, 1, 1 } },
	{ { 1, 0, 0 }, { 0, 0, 0 }, { 0, 1, 0 }, { 1, 1, 0 } },
};
const double FACE_SHADE[6] = { 1.0, 0.5, 0.6, 0.6, 0.8, 0.8 };
const double AO_LEVELS[4] = { 0.45, 0.62, 0.8, 1.0 };
const double WATER_H = 8.0 / 9.0;
const Col WATER_TINT = { 0.247f, 0.463f, 0.894f, 1.0f };
const Col PORTAL_TINT = { 0.62f, 0.22f, 1.0f, 1.0f };
const Col AETHER_TINT = { 0.55f, 0.85f, 1.0f, 1.0f };

struct UVTab {
	V2 uv[6][4];
	UVTab() {
		for (int face = 0; face < 6; face++) {
			for (int i = 0; i < 4; i++) {
				V3 c = FACE_CORNERS[face][i];
				double u, v;
				switch (face) {
					case 0:
					case 1:
						u = c.x;
						v = c.z;
						break;
					case 2:
						u = 1.0 - c.z;
						v = 1.0 - c.y;
						break;
					case 3:
						u = c.z;
						v = 1.0 - c.y;
						break;
					case 4:
						u = c.x;
						v = 1.0 - c.y;
						break;
					default:
						u = 1.0 - c.x;
						v = 1.0 - c.y;
						break;
				}
				uv[face][i] = V2{ (float)(0.0005 + u * 0.999), (float)(0.0005 + v * 0.999) };
			}
		}
	}
};
const UVTab &uv_tab() {
	static const UVTab t;
	return t;
}

// แกนในระนาบของแต่ละหน้า: a1, a2 (ตรงกับ AXES ใน GDScript)
void face_axes(int face, int a1[3], int a2[3]) {
	a1[0] = 1; a1[1] = 0; a1[2] = 0;
	a2[0] = 0; a2[1] = 0; a2[2] = 1;
	if (face >= 4) {
		a2[0] = 0; a2[1] = 1; a2[2] = 0;
	} else if (face >= 2) {
		a1[0] = 0; a1[1] = 1; a1[2] = 0;
	}
}

inline Col shade(Col c, double k) {
	return Col{ (float)((double)c.r * k), (float)((double)c.g * k), (float)((double)c.b * k), c.a };
}

inline V3 add3(V3 a, V3 b) { return V3{ a.x + b.x, a.y + b.y, a.z + b.z }; }

} // namespace

Tables &tables() {
	static Tables t;
	return t;
}

// ------------------------------------------------------------------ Surface

void Surface::add_face(int face, float x, float y, float z, Col color, int tile, const float *ao, V2 lv) {
	const Tables &T = tables();
	int base = (int)verts.size();
	V3 origin{ x, y, z };
	V3 normal = FACE_NORMALS[face];
	float tu = (float)(tile % T.atlas_cols);
	float tv = (float)(tile / T.atlas_cols);
	const V2 *uvt = uv_tab().uv[face];
	for (int i = 0; i < 4; i++) {
		verts.push_back(add3(origin, FACE_CORNERS[face][i]));
		V2 uvc = uvt[i];
		uvs.push_back(V2{ (float)(((double)tu + (double)uvc.x) / (double)T.atlas_cols),
				(float)(((double)tv + (double)uvc.y) / (double)T.atlas_rows) });
		normals.push_back(normal);
		if (ao == nullptr) {
			colors.push_back(color);
			uv2s.push_back(lv);
		} else {
			int k = i * 3;
			double a = (double)ao[k];
			colors.push_back(Col{ (float)((double)color.r * a), (float)((double)color.g * a), (float)((double)color.b * a), color.a });
			uv2s.push_back(V2{ ao[k + 1], ao[k + 2] });
		}
	}
	if (ao != nullptr && (double)ao[0] + (double)ao[6] > (double)ao[3] + (double)ao[9]) {
		const int idx[6] = { base + 1, base, base + 3, base + 1, base + 3, base + 2 };
		indices.insert(indices.end(), idx, idx + 6);
		return;
	}
	const int idx[6] = { base, base + 2, base + 1, base, base + 3, base + 2 };
	indices.insert(indices.end(), idx, idx + 6);
}

void Surface::add_water_face(int face, float x, float y, float z, Col color, double y0, double y1, V2 lv, bool two_sided) {
	int base = (int)verts.size();
	V3 origin{ x, y, z };
	V3 normal = FACE_NORMALS[face];
	const V2 *uvt = uv_tab().uv[face];
	for (int i = 0; i < 4; i++) {
		V3 c = FACE_CORNERS[face][i];
		double cy = c.y > 0.5f ? y1 : y0;
		verts.push_back(add3(origin, V3{ c.x, (float)cy, c.z }));
		V2 uvc = uvt[i];
		uvs.push_back(face < 2 ? uvc : V2{ uvc.x, (float)(1.0 - cy) });
		normals.push_back(normal);
		colors.push_back(color);
		uv2s.push_back(lv);
	}
	const int a[6] = { base, base + 2, base + 1, base, base + 3, base + 2 };
	indices.insert(indices.end(), a, a + 6);
	if (two_sided) {
		const int b[6] = { base, base + 1, base + 2, base, base + 2, base + 3 };
		indices.insert(indices.end(), b, b + 6);
	}
}

void Surface::add_cross(float x, float y, float z, int tile, V2 lv) {
	const Tables &T = tables();
	float tu = (float)(tile % T.atlas_cols);
	float tv = (float)(tile / T.atlas_cols);
	V3 o{ x, y, z };
	const V3 planes[2][2] = {
		{ { 0.05f, 0, 0.05f }, { 0.95f, 0, 0.95f } },
		{ { 0.05f, 0, 0.95f }, { 0.95f, 0, 0.05f } },
	};
	const V2 uv_c[4] = { { 0.0005f, 0.9995f }, { 0.0005f, 0.0005f }, { 0.9995f, 0.0005f }, { 0.9995f, 0.9995f } };
	for (int p = 0; p < 2; p++) {
		V3 a = planes[p][0];
		V3 b = planes[p][1];
		int base = (int)verts.size();
		const V3 cs[4] = { a, V3{ a.x, a.y + 1, a.z }, V3{ b.x, b.y + 1, b.z }, b };
		for (int i = 0; i < 4; i++) {
			verts.push_back(add3(o, cs[i]));
			normals.push_back(V3{ 0, 1, 0 });
			colors.push_back(Col{ 0.95f, 0.95f, 0.95f, 1.0f });
			uv2s.push_back(lv);
			V2 uvc = uv_c[i];
			uvs.push_back(V2{ (float)(((double)tu + (double)uvc.x) / (double)T.atlas_cols),
					(float)(((double)tv + (double)uvc.y) / (double)T.atlas_rows) });
		}
		const int idx[12] = { base, base + 2, base + 1, base, base + 3, base + 2, base, base + 1, base + 2, base, base + 2, base + 3 };
		indices.insert(indices.end(), idx, idx + 12);
	}
}

void Surface::add_pane(float x, float y, float z, Col col, bool along_z) {
	int base = (int)verts.size();
	V3 o{ x, y, z + 0.5f };
	V3 cs[4] = { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 } };
	if (along_z) {
		o = V3{ x + 0.5f, y, z };
		cs[0] = V3{ 0, 0, 0 };
		cs[1] = V3{ 0, 0, 1 };
		cs[2] = V3{ 0, 1, 1 };
		cs[3] = V3{ 0, 1, 0 };
	}
	for (int i = 0; i < 4; i++) {
		verts.push_back(add3(o, cs[i]));
		normals.push_back(V3{ 0, 1, 0 });
		colors.push_back(col);
		uv2s.push_back(V2{ 0, 0 });
		uvs.push_back(V2{ 0, 0 });
	}
	const int idx[6] = { base, base + 2, base + 1, base, base + 3, base + 2 };
	indices.insert(indices.end(), idx, idx + 6);
}

// ------------------------------------------------------------------ Mesher

void Mesher::prepare(ByteView blocks, int max_y, ByteView px, ByteView nx, ByteView pz, ByteView nz, int w_lo, int w_hi) {
	_b = blocks;
	_px = px;
	_nx = nx;
	_pz = pz;
	_nz = nz;
	_top = std::min(max_y, tables().world_height - 1);
	compute_light(_top, w_lo, w_hi);
}

int Mesher::raw(int x, int y, int z) const {
	if (y < 0 || y >= tables().world_height) {
		return 0;
	}
	bool xo = x < 0 || x > 15;
	bool zo = z < 0 || z > 15;
	if (xo && zo) {
		return 0;
	}
	ByteView arr = _b;
	int64_t idx = ((int64_t)y << 8) | (z << 4) | x;
	if (x > 15) {
		arr = _px;
		idx = ((int64_t)y << 8) | (z << 4);
	} else if (x < 0) {
		arr = _nx;
		idx = ((int64_t)y << 8) | (z << 4) | 15;
	} else if (z > 15) {
		arr = _pz;
		idx = ((int64_t)y << 8) | x;
	} else if (z < 0) {
		arr = _nz;
		idx = ((int64_t)y << 8) | (15 << 4) | x;
	}
	if (arr.n == 0 || idx >= arr.n) {
		return 0;
	}
	return arr.p[idx];
}

int Mesher::solid(int x, int y, int z) const {
	return tables().occludes[raw(x, y, z)] != 0 ? 1 : 0;
}

int Mesher::sol_at(int x, int y, int z) const {
	int xx = x + 1;
	int zz = z + 1;
	if (y < 0) {
		return 0;
	}
	if (y >= _gh || xx < 0 || xx >= LW || zz < 0 || zz >= LW) {
		return solid(x, y, z);
	}
	return _sol[(size_t)y * LW * LW + zz * LW + xx];
}

V2 Mesher::cell_light(int x, int y, int z) const {
	int xx = x + 1;
	int zz = z + 1;
	if (xx < 0 || xx >= LW || zz < 0 || zz >= LW || y < 0) {
		return V2{ 0, 0 };
	}
	if (y >= _gh) {
		return V2{ 1, 0 };
	}
	size_t i = (size_t)y * LW * LW + zz * LW + xx;
	return V2{ (float)((double)_sky[i] / 15.0), (float)((double)_blk[i] / 15.0) };
}

bool Mesher::layer_empty(ByteView arr, int64_t lo) {
	if (arr.n <= lo) {
		return true; // ไม่มีข้อมูลชั้นนี้ = อากาศ
	}
	if (arr.n < lo + 256) {
		return false;
	}
	for (int i = 0; i < 256; i++) {
		if (arr.p[lo + i] != 0) {
			return false;
		}
	}
	return true;
}

void Mesher::layer_flags(int top_y) {
	_lay_all.assign(top_y + 2, 0);
	_lay_self.assign(top_y + 2, 0);
	for (int y = 0; y < top_y + 2; y++) {
		int64_t lo = (int64_t)y << 8;
		if (!layer_empty(_b, lo)) {
			continue;
		}
		_lay_self[y] = 1;
		if (layer_empty(_px, lo) && layer_empty(_nx, lo) && layer_empty(_pz, lo) && layer_empty(_nz, lo)) {
			_lay_all[y] = 1;
		}
	}
}

void Mesher::compute_light(int top_y, int w_lo, int w_hi) {
	const Tables &T = tables();
	_gh = top_y + 2;
	int lo = std::max(w_lo, 0);
	int hi = std::min(w_hi, _gh - 1);
	layer_flags(top_y);
	size_t n = (size_t)LW * LW * _gh;
	_op.assign(n, 0);
	_sky.assign(n, 0);
	_blk.assign(n, 0);
	_dmp.assign(n, 0);
	_sol.assign(n, 0);
	std::vector<int32_t> qs, qb;
	const int layer = LW * LW;
	const int64_t bsz = _b.n;

	for (int y = lo; y <= hi; y++) {
		size_t yl = (size_t)y * layer;
		_op[yl] = 2; // เสามุม (เฉียงของ chunk) ไม่รู้ค่า
		_op[yl + LW - 1] = 2;
		_op[yl + (size_t)(LW - 1) * LW] = 2;
		_op[yl + layer - 1] = 2;
		if (_lay_all[y] == 1) {
			continue; // ชั้นว่างทั้งหมด: มีแค่เสามุม
		}
		if (y > top_y) {
			continue;
		}
		// ขอบ 1 ช่องรอบ chunk
		for (int k = 0; k < 16; k++) {
			for (int e = 0; e < 4; e++) {
				int xx, zz;
				switch (e) {
					case 0: xx = 0; zz = k + 1; break;
					case 1: xx = LW - 1; zz = k + 1; break;
					case 2: xx = k + 1; zz = 0; break;
					default: xx = k + 1; zz = LW - 1; break;
				}
				int id = raw(xx - 1, y, zz - 1);
				if (id == 0) {
					continue;
				}
				size_t i = yl + (size_t)zz * LW + xx;
				_sol[i] = T.t_sol[id];
				_op[i] = T.t_op[id];
				_dmp[i] = T.t_dmp[id];
				int em = T.t_emit[id];
				if (em > 0) {
					_blk[i] = (uint8_t)em;
					qb.push_back((int32_t)i);
				}
			}
		}
		// ภายใน chunk 16x16
		int64_t base = (int64_t)y << 8;
		if (base >= bsz) {
			continue;
		}
		for (int z = 0; z < 16; z++) {
			int64_t bi = base | (z << 4);
			size_t i = yl + (size_t)(z + 1) * LW + 1;
			for (int x = 0; x < 16; x++) {
				int id = (bi < bsz) ? _b.p[bi] : 0;
				if (id != 0) {
					_sol[i] = T.t_sol[id];
					_op[i] = T.t_op[id];
					_dmp[i] = T.t_dmp[id];
					int em = T.t_emit[id];
					if (em > 0) {
						_blk[i] = (uint8_t)em;
						qb.push_back((int32_t)i);
					}
				}
				bi++;
				i++;
			}
		}
	}

	const int gh = _gh;
	const int heaven_cut = T.heaven_min_y - 1;
	for (int zz = 0; zz < LW; zz++) {
		for (int xx = 0; xx < LW; xx++) {
			int lvl = 15;
			if (hi < gh - 1) {
				lvl = sky_start(xx, zz, hi + 1, top_y);
			}
			int64_t i = (int64_t)hi * layer + zz * LW + xx;
			for (int y = hi; y >= lo; y--) {
				if (y == heaven_cut) {
					lvl = 15; // เกาะสวรรค์ไม่บังแสงฟ้าของพื้นโลก
				}
				int o = _op[i];
				if (o != 0) {
					lvl = 0;
					if (o == 2) {
						break;
					}
					i -= layer;
					continue;
				}
				if (_dmp[i] == 1) {
					lvl = std::max(lvl - 1, 0);
				}
				if (lvl > 0) {
					_sky[i] = (uint8_t)lvl;
				}
				i -= layer;
			}
		}
	}
	for (int y = lo; y <= hi; y++) {
		for (int zz = 1; zz < LW - 1; zz++) {
			int64_t i = (int64_t)y * layer + zz * LW + 1;
			for (int xx = 1; xx < LW - 1; xx++) {
				int sv = _sky[i];
				if (sv >= 2) {
					int t = sv - 1;
					if ((_op[i - 1] == 0 && _sky[i - 1] < t) || (_op[i + 1] == 0 && _sky[i + 1] < t) ||
							(_op[i - LW] == 0 && _sky[i - LW] < t) || (_op[i + LW] == 0 && _sky[i + LW] < t) ||
							(y > 0 && _op[i - layer] == 0 && _sky[i - layer] < t)) {
						qs.push_back((int32_t)i);
					}
				}
				i++;
			}
		}
	}
	spread(_sky, qs);
	spread(_blk, qb);
}

int Mesher::sky_start(int xx, int zz, int y_from, int top_y) const {
	const Tables &T = tables();
	int x = xx - 1;
	int z = zz - 1;
	if ((x < 0 || x > 15) && (z < 0 || z > 15)) {
		return 15;
	}
	int lvl = 15;
	int heaven_cut = T.heaven_min_y - 1;
	bool inner = x >= 0 && x <= 15 && z >= 0 && z <= 15;
	int64_t bsz = _b.n;
	for (int y = _gh - 1; y >= y_from; y--) {
		if (y == heaven_cut) {
			lvl = 15;
		}
		int id = 0;
		if (y <= top_y) {
			if (inner) {
				int64_t bi = ((int64_t)y << 8) | (z << 4) | x;
				id = bi < bsz ? _b.p[bi] : 0;
			} else {
				id = raw(x, y, z);
			}
		}
		if (id != 0) {
			if (T.t_op[id] == 1) {
				lvl = 0;
			} else if (T.t_dmp[id] == 1) {
				lvl = std::max(lvl - 1, 0);
			}
		}
		if (lvl == 0 && y < heaven_cut) {
			return 0;
		}
	}
	return lvl;
}

void Mesher::spread(std::vector<uint8_t> &light, std::vector<int32_t> &queue) {
	const int layer = LW * LW;
	size_t head = 0;
	while (head < queue.size()) {
		int32_t i = queue[head++];
		int lv = (int)light[i] - 1;
		if (lv <= 0) {
			continue;
		}
		int xx = i % LW;
		int zz = (i / LW) % LW;
		int y = i / layer;
		for (int k = 0; k < 6; k++) {
			int32_t j = i;
			switch (k) {
				case 0:
					if (xx == 0) continue;
					j = i - 1;
					break;
				case 1:
					if (xx == LW - 1) continue;
					j = i + 1;
					break;
				case 2:
					if (zz == 0) continue;
					j = i - LW;
					break;
				case 3:
					if (zz == LW - 1) continue;
					j = i + LW;
					break;
				case 4:
					if (y == 0) continue;
					j = i - layer;
					break;
				default:
					if (y == _gh - 1) continue;
					j = i + layer;
					break;
			}
			if (_op[j] == 0 && (int)light[j] < lv) {
				light[j] = (uint8_t)lv;
				queue.push_back(j);
			}
		}
	}
}

void Mesher::ao(int face, int x, int y, int z, float out[12]) const {
	const V3 n = FACE_NORMALS[face];
	int fx = x + (int)n.x;
	int fy = y + (int)n.y;
	int fz = z + (int)n.z;
	int a1[3], a2[3];
	face_axes(face, a1, a2);
	const int layer = LW * LW;
	int c_sol[9], c_ok[9], c_sky[9], c_blk[9];
	for (int ia = 0; ia < 3; ia++) {
		for (int ib = 0; ib < 3; ib++) {
			int q = ia * 3 + ib;
			int cx = fx + (ia - 1) * a1[0] + (ib - 1) * a2[0];
			int cy = fy + (ia - 1) * a1[1] + (ib - 1) * a2[1];
			int cz = fz + (ia - 1) * a1[2] + (ib - 1) * a2[2];
			c_sol[q] = sol_at(cx, cy, cz);
			c_ok[q] = 0;
			c_sky[q] = 0;
			c_blk[q] = 0;
			int xx = cx + 1;
			int zz = cz + 1;
			if (xx < 0 || xx >= LW || zz < 0 || zz >= LW || cy < 0) {
				continue;
			}
			if (cy >= _gh) {
				c_ok[q] = 1;
				c_sky[q] = 15;
				c_blk[q] = 0;
				continue;
			}
			size_t li = (size_t)cy * layer + zz * LW + xx;
			if (_op[li] != 0) {
				continue;
			}
			c_ok[q] = 1;
			c_sky[q] = _sky[li];
			c_blk[q] = _blk[li];
		}
	}
	for (int i = 0; i < 12; i++) {
		out[i] = 0.0f;
	}
	for (int i = 0; i < 4; i++) {
		V3 c = FACE_CORNERS[face][i];
		double d1 = (double)a1[0] * c.x + (double)a1[1] * c.y + (double)a1[2] * c.z;
		double d2 = (double)a2[0] * c.x + (double)a2[1] * c.y + (double)a2[2] * c.z;
		int sg1 = d1 > 0.5 ? 1 : -1;
		int sg2 = d2 > 0.5 ? 1 : -1;
		int q0 = 4;
		int q1 = (sg1 + 1) * 3 + 1;
		int q2 = 3 + (sg2 + 1);
		int q3 = (sg1 + 1) * 3 + (sg2 + 1);
		int s1 = c_sol[q1];
		int s2 = c_sol[q2];
		int sc = c_sol[q3];
		out[i * 3] = (float)AO_LEVELS[(s1 == 1 && s2 == 1) ? 0 : 3 - (s1 + s2 + sc)];
		int lc = c_ok[q0] + c_ok[q1] + c_ok[q2] + c_ok[q3];
		if (lc > 0) {
			int sk = c_sky[q0] * c_ok[q0] + c_sky[q1] * c_ok[q1] + c_sky[q2] * c_ok[q2] + c_sky[q3] * c_ok[q3];
			int bk = c_blk[q0] * c_ok[q0] + c_blk[q1] * c_ok[q1] + c_blk[q2] * c_ok[q2] + c_blk[q3] * c_ok[q3];
			out[i * 3 + 1] = (float)(((double)sk / (double)lc) / 15.0);
			out[i * 3 + 2] = (float)(((double)bk / (double)lc) / 15.0);
		}
	}
}

void Mesher::add_water(Surface &b, int x, int y, int z, int n_up, const int sides[4]) const {
	const Tables &T = tables();
	const uint8_t *occ = T.occludes;
	bool full = n_up == T.water;
	double h = full ? 1.0 : WATER_H;
	float fx = (float)x, fy = (float)y, fz = (float)z;
	if (!full && occ[n_up] == 0) {
		b.add_water_face(0, fx, fy, fz, shade(WATER_TINT, FACE_SHADE[0]), 0.0, h, cell_light(x, y + 1, z), true);
	}
	int n_dn = y > 0 ? raw(x, y - 1, z) : 0;
	if (occ[n_dn] == 0 && n_dn != T.water) {
		b.add_water_face(1, fx, fy, fz, shade(WATER_TINT, FACE_SHADE[1]), 0.0, 0.0, cell_light(x, y - 1, z), false);
	}
	for (int i = 0; i < 4; i++) {
		int f = 2 + i;
		V3 nrm = FACE_NORMALS[f];
		int nx = x + (int)nrm.x;
		int nz = z + (int)nrm.z;
		int n_id = sides[i]; // sides = [+X, -X, +Z, -Z] ตรงกับหน้า 2..5
		V2 lv = cell_light(nx, y, nz);
		Col col = shade(WATER_TINT, FACE_SHADE[f]);
		if (occ[n_id] == 0 && n_id != T.water) {
			b.add_water_face(f, fx, fy, fz, col, 0.0, h, lv, false);
		} else if (full && n_id == T.water && raw(nx, y + 1, nz) != T.water) {
			b.add_water_face(f, fx, fy, fz, col, WATER_H, 1.0, lv, false);
		}
	}
}

std::array<Surface, 8> Mesher::faces(int y_lo, int y_hi) {
	const Tables &T = tables();
	std::array<Surface, 8> builders;
	const uint8_t *occ = T.occludes;
	const uint8_t *surf = T.surface_of;
	const int top_y = _top;
	const uint8_t *blocks = _b.p;
	const int64_t bsz = _b.n;
	const bool has_px = _px.n > 0, has_nx = _nx.n > 0, has_pz = _pz.n > 0, has_nz = _nz.n > 0;
	const int last_layer = T.world_height - 1;

	for (int y = std::max(y_lo, 0); y <= std::min(y_hi, top_y); y++) {
		if (_lay_self[y] == 1) {
			continue;
		}
		int64_t yo = (int64_t)y << 8;
		int hv = y >= T.heaven_min_y ? 4 : 0;
		for (int z = 0; z < 16; z++) {
			for (int x = 0; x < 16; x++) {
				int64_t idx = yo | (z << 4) | x;
				int id = idx < bsz ? blocks[idx] : 0;
				if (id == 0) {
					continue;
				}
				if (id >= T.tall_grass && id <= T.dead_bush) {
					builders[hv].add_cross((float)x, (float)y, (float)z, T.tile_side[id], cell_light(x, y, z));
					continue;
				}
				int n_up = (y < last_layer && idx + 256 < bsz) ? blocks[idx + 256] : 0;
				int n_dn = y > 0 ? blocks[idx - 256] : 0;
				int n_px = x < 15 ? blocks[idx + 1] : (has_px && idx - 15 < _px.n ? _px.p[idx - 15] : 0);
				int n_nx = x > 0 ? blocks[idx - 1] : (has_nx && idx + 15 < _nx.n ? _nx.p[idx + 15] : 0);
				int n_pz = z < 15 ? blocks[idx + 16] : (has_pz && idx - 240 < _pz.n ? _pz.p[idx - 240] : 0);
				int n_nz = z > 0 ? blocks[idx - 16] : (has_nz && idx + 240 < _nz.n ? _nz.p[idx + 240] : 0);

				if (id == T.portal || id == T.aether_portal) {
					bool along_z = (n_pz == id || n_nz == id) && !(n_px == id || n_nx == id);
					builders[3 + hv].add_pane((float)x, (float)y, (float)z, id == T.portal ? PORTAL_TINT : AETHER_TINT, along_z);
					continue;
				}
				if (id == T.water) {
					const int sides[4] = { n_px, n_nx, n_pz, n_nz };
					add_water(builders[surf[id] + hv], x, y, z, n_up, sides);
					continue;
				}
				bool shows[6];
				shows[0] = occ[n_up] == 0 && n_up != id;
				shows[1] = occ[n_dn] == 0 && n_dn != id;
				shows[2] = occ[n_px] == 0 && n_px != id;
				shows[3] = occ[n_nx] == 0 && n_nx != id;
				shows[4] = occ[n_pz] == 0 && n_pz != id;
				shows[5] = occ[n_nz] == 0 && n_nz != id;
				if (!(shows[0] || shows[1] || shows[2] || shows[3] || shows[4] || shows[5])) {
					continue;
				}
				Surface &builder = builders[surf[id] + hv];
				Col base = T.tile_side[id] == 0 ? T.colors[id] : Col{ 1, 1, 1, 1 };
				bool use_ao = surf[id] == 0;
				for (int f = 0; f < 6; f++) {
					if (!shows[f]) {
						continue;
					}
					int tile = f == 0 ? T.tile_top[id] : (f == 1 ? T.tile_bottom[id] : T.tile_side[id]);
					Col color = shade(base, FACE_SHADE[f]);
					if (use_ao) {
						float ao_v[12];
						ao(f, x, y, z, ao_v);
						builder.add_face(f, (float)x, (float)y, (float)z, color, tile, ao_v, V2{ 0, 1 });
					} else {
						builder.add_face(f, (float)x, (float)y, (float)z, color, tile, nullptr, V2{ 0, 1 });
					}
				}
			}
		}
	}
	return builders;
}

} // namespace wb
