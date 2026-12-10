#pragma once
#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>

// ตัวห่อ Godot ของ wb::Mesher — API ตรงกับ ChunkMesher (GDScript) ทุกเมธอด
class NativeChunkMesher : public godot::RefCounted {
	GDCLASS(NativeChunkMesher, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	// เรียกครั้งเดียวบน main thread ก่อนเริ่มงาน thread (ส่งตาราง Blocks เข้ามา)
	void setup_tables(const godot::Dictionary &cfg);

	godot::Array build(const godot::PackedByteArray &blocks, int max_y, const godot::PackedByteArray &nb_px,
			const godot::PackedByteArray &nb_nx, const godot::PackedByteArray &nb_pz, const godot::PackedByteArray &nb_nz);
	godot::Array build_slabs(const godot::PackedByteArray &blocks, int max_y, const godot::PackedByteArray &nb_px,
			const godot::PackedByteArray &nb_nx, const godot::PackedByteArray &nb_pz, const godot::PackedByteArray &nb_nz);
	godot::Array rebuild_slabs(const godot::PackedByteArray &blocks, int max_y, const godot::PackedByteArray &nb_px,
			const godot::PackedByteArray &nb_nx, const godot::PackedByteArray &nb_pz, const godot::PackedByteArray &nb_nz,
			const godot::Array &cache, int y_lo, int y_hi);
	godot::Array merge_slabs(const godot::Array &slabs);
};
