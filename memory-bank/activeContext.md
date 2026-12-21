§MBEL:5.0

[FOCUS]
@plan::tasks/03-field-types/plan.md{©User 2026-12-21 «quello va finito»: int64, bool, Utc_time, optional in one Field_type table; store, query, C door}
@progress::b01✓{la tabella+Value+compare_stored; Session sample}+b02✓{query legge via Field_type; catene per-tipo via}+b03✓{repository: colonne/bind/read/condition via Field_type; IS NULL/IS NOT NULL; catene per-tipo via}→b04 C door; regression 225✓
@state::GROWING_WITH_SIMBI{no release, no tag until SimBi is done; only what SimBi finds missing is added, when SimBi needs it}
@branch::simbi-develop{©User 2026-12-21: while SimBi is built, what the library lacks lands here, no releases; at SimBi's end simbi-develop→main→PR main→production, one release}

[DECISIONS]
@develop::simbi-develop©User 2026-12-21{«tenere aperto feature su libreria tipo simbi-develop… le aggiungiamo senza fare rilasci fino alla fine del simbi»; SimBi's submodule follows this branch}
@repo::github.com/0ics-srls/zerox.cpp.core PUBLIC©User 2026-12-21
@names::namespaces zerox::core|db|domain|app|facade|testing, targets zerox_<layer> with aliases zerox::<layer>©User 2026-12-21
@consumers::submodule externals/zerox.cpp.core pinned to a tag©User 2026-12-21
@install::¬install/export of a CMake package yet{dependencies from FetchContent; one Boost 1.93 cmake release>boost_pfr+asio local targets✓b01}→with the multiplatform step, when dependencies come from a package manager

[NEXT]
?Windows{clang GNU driver+MSVC STL/SDK on the owner VM; Boost.Nowide for UTF-8 paths (spdlog file sink, SQLite path); no TSan there}
?iOS{preset+build; config file in the read-only bundle; Boost.Process environment on iOS to check}
