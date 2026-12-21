§MBEL:5.0

[FOCUS]
@done::04-settings-log-jobs-field-types✓{9/9 blocchi{from_text+json_is_string; Field_type<duration>; Bytes/blob+Recording; sqlite BLOB column+read; C door duration+blob; settings di qualsiasi forma{Settings_shape, parse_settings<S>}; read_settings<S>; log.console→stderr sink; job_door kit{Cancel, progress_of}}; verified by the lead: clean debug+asan+tsan builds 0 warnings, ast-grep 0, all 273/273, asan 273/273, dev-race 1/1, 0 leaks (field_type, settings, c_convert, job_door, sqlite_repository, json_log, bootstrap, load_options), docs snippets compile; Linux 2026-12-21 (tools/linux/run.sh, clang 23+libstdc++ 14, aarch64): debug all 273/273+asan 273/273, 0 warnings in the library; 4 warnings inside Boost.Process sources (-Wtautological-constant-out-of-range-compare, char unsigned on aarch64), not ours}
@done::03-field-types✓{int64, bool, Utc_time, optional through Field_type; 229/229 debug+asan macOS; Linux covered by the run of 04}
@progress::piano completo✓{b01 la tabella+Value+compare_stored; b02 query via Field_type; b03 repository via Field_type+IS NULL/IS NOT NULL; b04 C door: int64/bool/Utc_time/optional; regression 229✓}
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
?iOS{preset+build; config file in the read-only bundle; Boost.Process environment on iOS to check}
