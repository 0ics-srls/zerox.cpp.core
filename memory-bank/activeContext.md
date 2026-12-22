§MBEL:5.0

[FOCUS]
@done::05-ios-simulator✓{2/2 blocchi{b01 preset ios-sim{Ninja, build/ios-sim, iOS, iphonesimulator, arm64, 17.0, emulator xcrun;simctl;spawn;booted}+2 fix iOS-only in dependencies.cmake{BOOST_CONTEXT arm64/aapcs; shell.cpp out of boost_process}; b02 test preset ios-sim+suite 273/273 sul simulatore iPhone 17 Pro+README/docs/testing/CHANGELOG}; build 0 warn, vtool IOSSIMULATOR, gate 0, macOS all 273✓+unit 147✓; dettagli in progress.md}
@state::GROWING{no release, no tag until SimBi is done; the basics every project needs are complete, what SimBi finds missing is added; nothing app-specific}
@branch::develop{©User 2026-12-21: the library's work while SimBi is built, no release; at SimBi's end develop→main, one release; «cambia nome del branch, non c'entra con simbi»}

[DECISIONS]
@repo::github.com/0ics-srls/zerox.cpp.core PUBLIC©User 2026-12-21
@names::namespaces zerox::core|db|domain|app|facade|testing, targets zerox_<layer> with aliases zerox::<layer>©User 2026-12-21
@consumers::submodule externals/zerox.cpp.core following branch develop while SimBi is built©User 2026-12-21
@install::¬install/export of a CMake package yet{dependencies from FetchContent; one Boost 1.93 cmake release>boost_pfr+asio local targets✓b01}→with the multiplatform step, when dependencies come from a package manager

[NEXT]
?ImportFromAnOlderDb{TODO ©User 2026-12-21: a new app version opens a new db and imports the rows of the older one; nothing written yet, decided when an app needs it}
?Windows{clang GNU driver+MSVC STL/SDK on the owner VM; Boost.Nowide for UTF-8 paths (spdlog file sink, SQLite path); no TSan there}
?iOS{config file in the read-only bundle; real device run by hand 268/273, see techContext; Boost.Process environment checked by the suite in the simulator}
