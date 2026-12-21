§MBEL:5.0

[FOCUS]
@task::04-settings-log-jobs-field-types in esecuzione{blocchi 1-8/9✓{from_text+json_is_string; Field_type<duration>; Bytes/blob+Recording; sqlite BLOB column+read; C door duration+blob; settings di qualsiasi forma; read_settings<S>; log.console→stderr sink}; regression unit 142✓}
@done::03-field-types✓{int64, bool, Utc_time, optional through Field_type; 229/229 debug+asan macOS; Linux not run (Docker disk full)}
@progress::piano completo✓{b01 la tabella+Value+compare_stored; b02 query via Field_type; b03 repository via Field_type+IS NULL/IS NOT NULL; b04 C door: int64/bool/Utc_time/optional; regression 229✓}
@state::GROWING{no release, no tag until SimBi is done; the basics every project needs are complete, what SimBi finds missing is added; nothing app-specific}
@branch::develop{©User 2026-12-21: the library's work while SimBi is built, no release; at SimBi's end develop→main, one release; «cambia nome del branch, non c'entra con simbi»}

[DECISIONS]
@repo::github.com/0ics-srls/zerox.cpp.core PUBLIC©User 2026-12-21
@names::namespaces zerox::core|db|domain|app|facade|testing, targets zerox_<layer> with aliases zerox::<layer>©User 2026-12-21
@consumers::submodule externals/zerox.cpp.core following branch develop while SimBi is built©User 2026-12-21
@install::¬install/export of a CMake package yet{dependencies from FetchContent; one Boost 1.93 cmake release>boost_pfr+asio local targets✓b01}→with the multiplatform step, when dependencies come from a package manager

[NEXT]
⚡04-settings-log-jobs-field-types{tasks/04-settings-log-jobs-field-types/plan.md, 9 blocks: from_text, duration, blob(hex, Boost.Algorithm), sqlite BLOB, C door duration+blob, settings of any shape, read_settings<S>, log.console→stderr sink, job_door kit (Cancel+progress_of)}©User 2026-12-21{«1 ok 2 fallo 3 ok 4 ok 5 un todo»}
?ImportFromAnOlderDb{TODO ©User 2026-12-21: a new app version opens a new db and imports the rows of the older one; nothing written yet, decided when an app needs it}
?Windows{clang GNU driver+MSVC STL/SDK on the owner VM; Boost.Nowide for UTF-8 paths (spdlog file sink, SQLite path); no TSan there}
?iOS{preset+build; config file in the read-only bundle; Boost.Process environment on iOS to check}
