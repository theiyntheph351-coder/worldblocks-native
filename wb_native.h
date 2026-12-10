#pragma once
#include <godot_cpp/classes/ref_counted.hpp>

// คลาสทดสอบ: ยืนยันว่า extension โหลดบนเครื่อง/Android ได้ (ลบทิ้งได้เมื่อมี ChunkMesher จริง)
class WBNative : public godot::RefCounted {
	GDCLASS(WBNative, godot::RefCounted)

protected:
	static void _bind_methods();

public:
	godot::String get_version() const;
};
