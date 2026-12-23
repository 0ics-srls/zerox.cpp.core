# Changelog

Every change that a user of the library can see is recorded here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the versions follow
[Semantic Versioning](https://semver.org/spec/v2.0.0.html): while the major version is 0, a minor version may
change the public API.

The version has one source, `project(zerox_cpp_core VERSION …)` in `CMakeLists.txt`; the code reads it from
`zerox/core/version.hpp`, and each release is the git tag `v<version>`.

## [Unreleased]

No release while the library grows with SimBi (owner, 2026-12-21): what SimBi finds missing lands on the
branch `develop`; one release when SimBi is done.

Linux: the library builds and passes its whole suite on Linux as on macOS, and no system header is left in it.

iOS: the library builds for the iOS simulator and passes its whole suite there.

### Added
- `zerox::domain::Notices<Args...>`: the listeners of a service that gives notices of its own; when `unsubscribe`
  returns, no call of that listener is running.
- `Unit`: second, metre per second, metre per second squared, second per metre, radian, degree, pascal.
- `ZEROX_EXTRA_BOOST_LIBRARIES`: the Boost libraries a consumer needs besides the library's own, from the same Boost.
- Linux support: clang 23 with libstdc++ 14. `tools/linux/Dockerfile` and `tools/linux/run.sh` give the toolchain in
  Docker.
- The presets `ios-sim` (configure, build, test) for the iOS simulator on Apple silicon; on iOS,
  `cmake/dependencies.cmake` sets Boost.Context to arm64/aapcs and leaves Boost.Process's `shell.cpp` out (it calls
  `wordexp`, which iOS does not have; the library does not use it).
- ccache, when the machine has it, for every compilation; clang-tidy runs in the debug build only
  (`ZEROX_LINT_TIDY`, OFF in the asan and tsan presets).
- `zerox::testing::run_program(program, arguments, extra_environment)` → `Program_result{exit_code, out, err}`: runs
  a program without a shell (Boost.Process), for a consumer's command-line tests.
- PlatformFolders 4.3.0: the data folder of each system.

- Field types: `std::int64_t`, `bool`, `zerox::core::Utc_time` (UTC, microseconds; ISO 8601 in a query, parsed by
  Howard Hinnant's `date` 3.0.6) and `std::optional<M>` (a NULL column, `null` in a query, `{has_value, value}` in C),
  through one table, `zerox::core::Field_type<M>` (`zerox/core/field_type.hpp`), that the repository, the query
  and the check share; `IS NULL` / `IS NOT NULL` in queries; limits on integers.
- Field types `std::chrono::duration<Rep, Period>` (its count; INTEGER or REAL) and `zerox::core::Bytes`
  (`std::vector<std::byte>`, SQLite's BLOB; hex digits in JSON, read by Boost.Algorithm); every field type's text
  form, `zerox::core::from_text<M>`.
- Settings an app extends: `parse_settings<S>` and `read_settings<S>` read any shape with `db`, `log` and the app's
  own sections (`Settings_shape`), each member a field type.
- `log.console`: the log's lines also on standard error.
- `zerox/facade/job_door.hpp`: the C door's cancellation handle (`Cancel`, `new_cancel`, `request`, `requested`,
  `free_cancel`, `token_of`) and `progress_of` for a C progress callback.

### Changed
- **Breaking:** `zerox::core::Value` is the stored form, `std::variant<std::monostate, std::int64_t, double,
  std::string, zerox::core::Bytes>` (an `Id` condition holds its `int64_t`); `Operator` and `Value` live in
  `zerox/core/field_type.hpp`; `Storage` has `blob`.
- **Breaking:** `zerox::app::open_json_log(const Log_settings&)` replaces `open_json_log(path, level)`.
- One Boost, 1.93.0, fetched once (PFR, Asio, DLL, Process, Nowide, Algorithm), instead of Boost.PFR 1.88 and standalone
  Asio 1.40.
- **Breaking:** `zerox::app::Job_runner` takes a `boost::asio::any_io_executor`; include `<boost/asio.hpp>`. Link
  `Boost::pfr` where `boost_pfr` was linked.
- `process_sources` reads the executable's path with `boost::dll::program_location`, the environment with
  `boost::process::v2::environment::current()`, and puts the data folder at `sago::getDataHome()/<process>`
  (macOS `~/Library/Application Support`, Linux `$XDG_DATA_HOME` or `~/.local/share`).
- SQLite: the system's on Apple, the one SQLiteCpp bundles elsewhere.

## [0.1.0] — 2026-12-21

The first release: the generic C++23 nucleus taken out of the app it was built in, with its tests.

### Added
- `zerox_core`: records described beside their struct (`Describe<T>` + Boost.PFR), `check<T>` of the declared
  limits, `Id`, `Error` with its closed set of codes, `Unit`; the contracts `IRepository<T>`, `ITransactions`,
  `IChanges`, `IRule<T>`, `IClock`; the query of a read (`Load_options`: filter, sort, skip, take, total, in the
  DevExtreme JSON shape) with `parse_load_options<T>`, `validate<T>` and `apply<T>`, pages of at most 1000 rows;
  `Commit_actions`; `Seed_rows<T...>`; the settings and their layers (defaults < file < environment < arguments)
  with the prefixes derived from the app's name; the job's `Progress`; `zerox/core/version.hpp`.
- `zerox_db`: `Sqlite_db` (one connection, serialized, WAL, nested runs as savepoints, actions after the
  outermost commit), `Sqlite_repository<T>` (the table from the record's description, every value bound),
  `Schema<T>` (foreign keys ON DELETE RESTRICT, unique and plain indexes, refusals that name the member),
  `Seeder<T...>` (the first rows of a new database, once in its life).
- `zerox_domain`: `Record_service<T>` (check, rule and write in one transaction, the change notice after the
  commit), `Change_hub`.
- `zerox_app`: `process_sources` and `read_settings`, `Job_runner` on Asio's thread pool with cancellation,
  the JSON-lines log on spdlog, `System_clock`.
- `zerox_facade`: the kit of a C door — `Area_states`, the per-thread refusal text, the PFR conversion between a
  record and its C row.
- `zerox_testing`: fakes, a temporary folder, a manual clock, SQLite helpers, sample records.
- Namespaced targets `zerox::core`, `zerox::db`, `zerox::domain`, `zerox::app`, `zerox::facade`,
  `zerox::testing`; C++23 as a usage requirement; the option `ZEROX_CPP_CORE_TESTS`.

[0.1.0]: https://github.com/0ics-srls/zerox.cpp.core/releases/tag/v0.1.0
