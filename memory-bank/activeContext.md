§MBEL:5.0

[FOCUS]
@state::RELEASED{v0.1.0, first release: the generic nucleus taken out of SimBi with its tests, docs, MIT license}
@branch::main

[DECISIONS]
@repo::github.com/0ics-srls/zerox.cpp.core PUBLIC©User 2026-12-21
@names::namespaces zerox::core|db|domain|app|facade|testing, targets zerox_<layer> with aliases zerox::<layer>©User 2026-12-21
@consumers::submodule externals/zerox.cpp.core pinned to a tag©User 2026-12-21
@install::¬install/export of a CMake package yet{dependencies from FetchContent; boost_pfr and asio local INTERFACE targets}→with the multiplatform step, when dependencies come from a package manager

[NEXT]
?Multiplatform{Linux, then Windows clang+MSVC STL; Boost.Nowide/DLL/Process, platform_folders; SQLite bundled outside Apple}
?FieldTypes{int, bool, optional, UTC instant: one table of field types}
