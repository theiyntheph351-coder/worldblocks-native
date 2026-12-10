#!/usr/bin/env python
env = SConscript("godot-cpp/SConstruct")

env.Append(CPPPATH=["."])
sources = ["register_types.cpp", "wb_native.cpp", "native_chunk_mesher.cpp", "mesher_core.cpp"]

suffix = env["suffix"].replace(".dev", "").replace(".universal", "")
target = "bin/libworldblocks{}{}".format(suffix, env["SHLIBSUFFIX"])
library = env.SharedLibrary(target=target, source=sources)
Default(library)
