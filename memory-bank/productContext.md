§MBEL:5.0

# Why zerox.cpp.core exists

[VISION]
@zerox.cpp.core::reusable C++23 core of 0ics{records described beside their struct, SQLite storage, record service, settings, log, jobs, C door kit}
@origin::SimBi nucleus{built 2026-12 in the SimBi app, its generic part taken out 2026-12-21}←©User 2026-12-21{«mi piacerebbe avere zerox.cpp.core» like zerox.csharp.core; «così tu parti con progetto strutturato e mantieni design pulito»}
@consumers::SimBi{submodule externals/zerox.cpp.core at a tag}+any later C++ app of 0ics

[PROBLEMS SOLVED]
@app::starts from a structured base{layers, contracts, lint gate, test rules} instead of from nothing
@one-copy::every generic mechanism lives here once; an app brings only its records, schemas, rules, composition, C names

[USERS]
@owner::Ladislav Sopko{programmer, 20 years of hand-written multiplatform C++, also C#; conversation Italian, repository English}

[SUCCESS]{©User 2026-12-21: «la libreria deve essere perfetta»}
!PublicAndVersioned{github.com/0ics-srls/zerox.cpp.core, MIT, SemVer tags, CHANGELOG}
!ZeroWarningsZeroLeaks{lint gate+clang-tidy as errors, asan clean, tsan clean on DEV race tests}
!NoAppNames{the code names no app: grep -ri simbi src tests cmake finds nothing}
