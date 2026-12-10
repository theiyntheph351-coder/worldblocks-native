#include "wb_native.h"

#include <godot_cpp/core/class_db.hpp>

using namespace godot;

void WBNative::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_version"), &WBNative::get_version);
}

String WBNative::get_version() const {
	return "worldblocks-native 0.1";
}
