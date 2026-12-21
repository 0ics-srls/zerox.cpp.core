# TDDAB Plan: 04-settings-log-jobs-field-types — durations and byte blobs as field types, every field type read from text, settings an app extends with its own sections, the log also on the console, the C door's kit for jobs
**Date:** 2026-12-21

<mission>
## The project
zerox.cpp.core is the reusable C++23 core of 0ics, public at `github.com/0ics-srls/zerox.cpp.core` (MIT; it builds on
macOS and Linux). It is a library for every project: nothing in it names or serves one app. This plan is executed
from the SimBi repository `/Users/mail0ics.it/dev/simbi-app/`, where the library is the git submodule
**`/Users/mail0ics.it/dev/simbi-app/externals/zerox.cpp.core/`** on its branch `develop` (the library's work while
SimBi is built; no release, no tag from it until SimBi is done). Every path below is relative to that folder; **every
git command — a block's commit included — runs in that repository** (`git -C externals/zerox.cpp.core …`), and the
Memory Bank a block updates is the library's, `externals/zerox.cpp.core/memory-bank/`. Nothing of SimBi's own files
changes.

Layers (CMake targets, aliases `zerox::<layer>`): `zerox_core` (src/core: records' descriptors, field types, errors,
load options, settings, contracts) ← `zerox_db` (src/db: SQLite through SQLiteCpp) and `zerox_domain` (src/domain) ←
`zerox_app` (src/app: bootstrap, JSON log on spdlog, job runner on Boost.Asio) ; `zerox_facade` (src/facade,
header-only: the kit a C door is built with; it depends on zerox_core only) ; `zerox_testing` (tests/support:
fakes, sample records, builders, temp dirs, `run_program`).

A record is a plain aggregate whose first member is `zerox::core::Id id`, described beside it by
`zerox::core::Describe<T>`; Boost.PFR gives the members and their names. Every member type is described ONCE, in
`src/core/include/zerox/core/field_type.hpp`: `template <class M> struct Field_type;` with, per specialization,
`static constexpr Storage storage`, `static constexpr bool nullable`, `stored(const M&) → Value`,
`from_stored(field, const Value&) → std::expected<M, Error>`, `from_json(field, const nlohmann::json&) →
std::expected<Value, Error>`; the concept `Field_member<M>`; `order_stored` and `compare_stored` (SQLite's ordering
and comparison of stored values). Its consumers ask it and keep no list of their own: the query
(`src/core/include/zerox/core/load_options.hpp`), the SQLite repository (`src/db/include/zerox/db/sqlite_repository.hpp`),
the C conversion (`src/facade/include/zerox/facade/c_convert.hpp`). Today it knows `Id`, `std::int64_t`, `bool`,
`double`, `std::string`, an enum, `zerox::core::Utc_time` (`src/core/include/zerox/core/utc_time.hpp`,
`std::chrono::sys_time<std::chrono::microseconds>`) and `std::optional<M>` of each.

## Decisions (owner 2026-12-21, and the lead's within them)
- The owner, asked what the library still lacks: «1. ok [settings an app extends] 2. spdlog fa dove ti pare, è solo
  questione di config, ma fallo [the log also on the console] 3. ok [the C door's kit for jobs] 4. ok [blob and
  duration field types] 5. un todo [the import from an older db: not in this plan]». And earlier: «la libreria è per
  tutti i progetti» — nothing app-specific; «quello va finito» — the basic generic capabilities belong in the library.
- **Two new member types**, in the one table:

  | Member | Storage | Stored | JSON form | Text form (environment, arguments) | C door |
  |---|---|---|---|---|---|
  | `std::chrono::duration<Rep, Period>`, Rep an integer type | `integer` | its `count()` | an integer count | the integer | `int64_t` count |
  | `std::chrono::duration<Rep, Period>`, Rep a floating type | `real` | its `count()` | a number | the number | `double` count |
  | `zerox::core::Bytes` = `std::vector<std::byte>` (new header `src/core/include/zerox/core/bytes.hpp`) | `blob` (new enumerator) | the bytes | a string of hex digits, two per byte, upper or lower case, `""` the empty blob | the hex digits | a C struct `{ unsigned char data[N]; size_t size; }` |

  The count is in the member's own unit, the one its type declares (`std::chrono::milliseconds` counts
  milliseconds). Hex is SQLite's own text form of a blob (`hex()`, `X'…'`); it is read with Boost.Algorithm's
  `boost::algorithm::unhex` (header `<boost/algorithm/hex.hpp>`; it throws `boost::algorithm::hex_decode_error` on an
  odd count or a non-hex digit) — `algorithm` is added to `BOOST_INCLUDE_LIBRARIES` in `cmake/dependencies.cmake`, and
  `zerox_core` links `Boost::algorithm`. `std::optional` of both works through the existing optional specialization.
- **The stored value gains SQLite's fifth class**: `Value = std::variant<std::monostate, std::int64_t, double,
  std::string, Bytes>`; `Storage { integer, real, text, blob }`. SQLite's order: NULL < numbers < text < blob; two
  blobs compare byte by byte as unsigned values, and a blob that is the start of a longer one comes first (memcmp,
  then length). A text operator (`contains`, `startswith`, `endswith`) on a blob member is `invalid`, as on every
  member whose storage is not text.
- **Every field type has a text form**: a setting from an environment variable or an argument is text. One free
  function in field_type.hpp, `from_text<M>(field, std::string_view text) → std::expected<Value, Error>`, reads it
  through the member's own `from_json`: a type whose JSON form is a string (`Field_type<M>::json_is_string` true:
  `std::string`, an enum, `Utc_time`, `Bytes`) reads the text as that string; every other type parses the text as
  JSON (`nlohmann::json::parse(text, nullptr, false)`, no exception) and hands the result to `from_json`, which
  refuses what is not its form. `std::optional<M>` takes M's `json_is_string`: the text `null` empties an optional
  number, and is the four letters "null" for an optional text.
- **Settings an app extends**: an app's settings are its own aggregate of sections, `db` (`Db_settings`) and `log`
  (`Log_settings`) among them; every other section is an aggregate whose members are field types (`Field_member`),
  their defaults the members' initializers. `template <Settings_shape S = Settings> parse_settings(sources)` and
  `template <Settings_shape S = Settings> read_settings(app_name, own_arguments)` read any such shape through the
  same layers as today — defaults < file < environment < arguments — the file's values by `from_json`, the
  variables' and arguments' by `from_text`, then `from_stored` into the member. `zerox::core::Settings` stays the
  shape of an app without sections of its own, and a call without a template argument behaves as today.
- **The log also on the console**: `Log_settings` gains `bool console = false`; `open_json_log(const Log_settings&)`
  writes the same JSON line to standard error as well when it is true (spdlog's `stderr_sink_mt`, the same pattern,
  on the same logger). Standard error, because standard output is a program's own output (a command-line host prints
  its results there). Set like any setting: `"log": {"console": true}`, `<APP>_LOG__CONSOLE=true`,
  `--<app>:log:console=true`.
- **The C door's kit for jobs** (`src/facade/include/zerox/facade/job_door.hpp`, header-only, namespace
  `zerox::facade`): the body of an app's C cancellation handle, `struct Cancel { std::stop_source source; };` — the
  app's C header declares `typedef struct <app>_cancel <app>_cancel;` and its door defines
  `struct <app>_cancel : zerox::facade::Cancel {};`, then writes its four C functions as one-line calls to
  `new_cancel<H>`, `request`, `requested`, `free_cancel<H>`; `token_of` gives a job its `std::stop_token`;
  `progress_of(callback, context)` turns the C progress callback `void (*)(void* context, double percent)` into
  `zerox::core::Progress`. A null handle is a token never requested; a null callback a progress that does nothing.

## The tests before this plan
`(cd externals/zerox.cpp.core && ctest --test-dir build/debug -N)` lists 230 (229 without DEV, 113 unit). Every
test that passes today passes after, with the same name and the same assertions; a test that calls
`open_json_log(file, level)` changes only that call, to `open_json_log(Log_settings{…})`.

## Shared Capabilities
| Capability (what it does) | Owner (path + symbol) | Consumed by |
|---|---|---|
| A member type's storage, nullability, stored, JSON form | `src/core/include/zerox/core/field_type.hpp`: `Field_type<M>`, `Field_member<M>` — EXISTS | 02, 03, 04, 05, 06 |
| A member type's text form | `field_type.hpp`: `from_text<M>`, `Field_type<M>::json_is_string` — NEW, block 01 | 02, 03, 06 |
| The blob type and its storage class | `src/core/include/zerox/core/bytes.hpp`: `Bytes`; `Storage::blob`; `Value`'s `Bytes` alternative — NEW, block 03 | 04, 05 |
| SQLite's order and comparison of stored values | `field_type.hpp`: `order_stored`, `compare_stored` — EXISTS, blob added in 03 | load_options `apply` (03); the SQL side is SQLite itself (04) |
| The sample record with a duration and a blob | `tests/support/include/zerox/testing/sample_records.hpp`: `Recording` + `Describe`; `sample_builders.hpp`: `a_recording()` — NEW, block 03 | 03, 04, 05 |
| The sample settings shape of an app | `tests/support/include/zerox/testing/sample_settings.hpp`: `Sync_settings`, `Sample_settings` — NEW, block 06 | 06, 07 |
| Running a program and reading its output | `tests/support/include/zerox/testing/run_program.hpp`: `run_program` → `Program_result{exit_code, out, err}` — EXISTS | 08 |
| Hex decoding | Boost.Algorithm `boost::algorithm::unhex` — EXISTS (Boost 1.93, added to the build in 03) | 03 |
| A job's cancellation and progress | `zerox::core::Progress` (`src/core/include/zerox/core/job.hpp`), `std::stop_token` — EXISTS | 09 |

## Design principles
- KISS: a new member type is one `Field_type` specialization; a setting's text is read through the type's own JSON reading.
- DRY: the list of member types exists once, in `Field_type`; settings, query, store and C door ask it. The text form does not repeat the JSON rules: `from_text` hands the text to `from_json`.
- SRP: `Field_type` knows a type's forms; the settings reader knows the layers; the repository knows SQL; `c_convert` knows C; `job_door` knows a C job's handle and callback.
- OCP: an app adds settings by declaring a section in its own shape; `parse_settings` is not edited. A new member type is one specialization; its consumers are not edited.
- LSP: every member type behaves the same through the store and the query: what the SQL returns, `apply` returns — blobs included.
- ISP: an app's C door takes from `job_door.hpp` only the handle body and the two adapters; the kit knows no app's C names.
- DIP: the settings reader depends on `Field_type`'s contract, not on concrete member types; the log depends on `Log_settings`, not on how it was read.

## Code rules
- A RED test fails: it does not compile, because what it uses does not exist yet, or it runs and fails. Run it and read the result — do not work it out. A test that passes is not a RED: change its data (a date, an id, an input), never its assertions, run it again, and name it in the answer. Nothing is written to make a RED compile: no stand-in type, no local interface, no cast, no edit of generated code — testing-principles.md 1.1, 2.1
- The plan ends with 0 errors and 0 warnings. Nothing is pre-existing: what is problematic is declared in this mission; any other failure met during the execution — a test, a warning, the environment — is fixed in FIX with Protocol D — principles.md 6.1
- GREEN, EXECUTE and FIX: write the code, build it, run the focused tests, and fix what the compiler, the analyzers and the tests report. Do not simulate them in the reasoning: a red build costs seconds, a long reasoning costs minutes — principles.md 7.1
- A closed set of values is an enum (`Storage { integer, real, text, blob }`), never strings — code-principles.md 3.3
- Errors are values: `std::expected<…, zerox::core::Error>` with `Error_code::invalid` and the field's name; no exception crosses a function of the library for a bad input (Boost's `hex_decode_error` is caught where it is thrown) — principles.md 4.1
- Values from input are always bound, never formatted into SQL — branches/data.md, overlays/cpp/language.md
- Logs go through the structured logger; the console is one of its sinks, never a `std::cout`/`printf` beside it — code-principles.md 4.9
- Use what a library does: spdlog's sinks, Boost.Algorithm's hex, `std::stop_source`/`std::stop_token`, nlohmann's parse — principles.md 1.1 (owner: «non si scrive nulla che esiste già fatto bene dagli altri»)
- Test objects come from the shared sample records, builders and settings shapes (`zerox::testing`), never built inline test by test — testing-principles.md 5.1
- No test asserts on time, sleeps or waits on a timeout — owner 2026-12-20
- No test is weakened to quiet an analyzer — owner 2026-12-21
- C++23; types `Leading_upper_snake_case`; functions, variables, enumerators `snake_case`; private members `m_` — overlays/cpp/language.md §1
- The library names no app: `grep -rni "simbi" externals/zerox.cpp.core/src externals/zerox.cpp.core/tests externals/zerox.cpp.core/cmake` finds nothing — owner 2026-12-21

## Commands
Every command runs from the repository root; one that needs another folder runs in a subshell — `(cd web && npm test)` — so the next one still starts from the root.
- Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**' --globs '!**/*.pb.cc' --globs '!**/*.pb.h')` → exit 0
- Fast regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset unit --stop-on-failure)`
No criterion needs a running service.
</mission>

<block id="01-field-types-read-from-text">
## TDDAB-1: Read Every Field Type From Its Text Form

<intro>
No precondition. `src/core/include/zerox/core/field_type.hpp` holds the `Field_type<M>` specializations for `Id`,
`std::int64_t`, `bool`, `double`, `std::string`, an enum, `Utc_time`, `std::optional<M>`; none has a text form, and
settings read from environment variables and arguments (block 06) need one. This block adds it, through each type's
own `from_json`.
Files: src/core/include/zerox/core/field_type.hpp, tests/unit/core/field_type_test.cpp.
Focused run: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^field_type_test\.')`
</intro>

<red>
- test: field_type_test FromTextReadsEachTypesTextForm — "7" → Id 7, "-5" → int64 -5, "true"/"false" → 1/0, "0.25" → 0.25, "a b" and "42" → the strings "a b" and "42", "dime" → "dime" for Tip_shape, "2026-12-21T10:30:00Z" → int64 1797849000000000 (its microseconds since 1970 UTC) — fails now: from_text does not exist
- test: field_type_test FromTextOfAnOptionalNumberReadsNullAsEmptyAndOfAnOptionalTextAsTheWord — optional<int64_t> "null" → monostate, optional<int64_t> "3" → 3, optional<std::string> "null" → the string "null" — fails now: from_text does not exist
- test: field_type_test FromTextRefusesWithInvalidNamingTheField — int64 "1.5" and "abc", bool "yes", double "" , Tip_shape "huge", Utc_time "yesterday" → Error_code::invalid whose field is the field passed — fails now: from_text does not exist
- test: field_type_test JsonIsStringIsTrueForTheTypesWhoseJsonFormIsAString — true for std::string, Tip_shape, Utc_time, optional<std::string>; false for Id, int64_t, bool, double, optional<double> (static_assert and EXPECT) — fails now: json_is_string does not exist
</red>

### Implementation
```cpp
// src/core/include/zerox/core/field_type.hpp — every Field_type specialization gains:
static constexpr bool json_is_string = /* true: std::string, enum, Utc_time; false: Id, int64_t, bool, double */;
// std::optional<M>: json_is_string = Field_type<M>::json_is_string

// After the concept Field_member:
// A member's value from its text form (an environment variable, an argument): a type whose JSON form is a string
// reads the text as that string; every other type reads the text as JSON (parse without exceptions: a discarded
// parse is a JSON value from_json refuses). The type's from_json decides; its refusal is returned as it is.
template <Field_member M>
[[nodiscard]] std::expected<Value, Error> from_text(std::string_view field, std::string_view text);
// json_is_string ? Field_type<M>::from_json(field, nlohmann::json(std::string(text)))
//                : Field_type<M>::from_json(field, nlohmann::json::parse(text, nullptr, false))
```
Trap: `nlohmann::json::parse("", nullptr, false)` is a discarded value, not an exception: `from_json` refuses it
because it is not a number.

If a test or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] `from_text` has one body, in field_type.hpp; no specialization has its own text parsing
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**' --globs '!**/*.pb.cc' --globs '!**/*.pb.h')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^field_type_test\.')` → all pass
- [ ] Regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset unit --stop-on-failure)` → all pass
</success>
</block>

<block id="02-duration-field-type">
## TDDAB-2: Add Durations as a Field Type

<intro>
Precondition: block 01 (`json_is_string`, `from_text`). field_type.hpp has no specialization for
`std::chrono::duration`, so a record or a settings section with a duration member does not satisfy `Field_member`.
This block adds it: integral Rep → storage integer, floating Rep → storage real; the count is in the member's own
unit. The store, the query and the C door need nothing for the integral case beyond this (they ask the table); the
C door's mapping comes in block 05.
Files: src/core/include/zerox/core/field_type.hpp, tests/unit/core/field_type_test.cpp.
Focused run: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^field_type_test\.')`
</intro>

<red>
- test: field_type_test DurationStorageFollowsItsRep — std::chrono::milliseconds and std::chrono::seconds are integer, std::chrono::duration<double> is real; none is nullable; optional<std::chrono::milliseconds> is nullable; Field_member holds for all three (static_assert) — fails now: no Field_type specialization for duration
- test: field_type_test DurationStoresItsCountInItsOwnUnit — milliseconds{1500} → Value int64 1500, seconds{3} → 3, duration<double>{0.25} → Value 0.25; from_stored of each gives the duration back — fails now: no specialization
- test: field_type_test DurationFromJsonAndFromText — json 1500 → 1500 for milliseconds, json 1.5 for milliseconds → invalid "expected an integer", json 1.5 for duration<double> → 1.5, json "1500" → invalid; from_text "1500" → 1500, from_text "1.5" for milliseconds → invalid — fails now: no specialization
- test: field_type_test DurationFromStoredRefusesTheWrongClass — a Value string for milliseconds → invalid naming the field; a Value int64 for duration<double> → invalid — fails now: no specialization
</red>

### Implementation
```cpp
// src/core/include/zerox/core/field_type.hpp
// A duration is held as its count, in the unit its type declares: an integral count is SQLite's INTEGER, a
// floating one its REAL.
template <class Rep, class Period>
    requires(std::is_arithmetic_v<Rep> && !std::is_same_v<Rep, bool>)
struct Field_type<std::chrono::duration<Rep, Period>> {
    static constexpr Storage storage = std::is_floating_point_v<Rep> ? Storage::real : Storage::integer;
    static constexpr bool nullable = false;
    static constexpr bool json_is_string = false;
    [[nodiscard]] static Value stored(const std::chrono::duration<Rep, Period>& member);   // Value{int64_t or double}{count}
    [[nodiscard]] static std::expected<std::chrono::duration<Rep, Period>, Error> from_stored(std::string_view field, const Value& stored);
    // integral: int64_t alternative only ("not an integer"); a count outside Rep's range → invalid "out of range"
    // floating: double alternative only ("not a number")
    [[nodiscard]] static std::expected<Value, Error> from_json(std::string_view field, const nlohmann::json& json);
    // integral: is_number_integer ("expected an integer"); floating: is_number ("expected a number")
};
```
`<chrono>` is already included.

If a test or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] One specialization covers every `std::chrono::duration<Rep, Period>` with an arithmetic, non-bool Rep
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**' --globs '!**/*.pb.cc' --globs '!**/*.pb.h')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^field_type_test\.')` → all pass
- [ ] Regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset unit --stop-on-failure)` → all pass
</success>
</block>

<block id="03-blob-field-type">
## TDDAB-3: Add Byte Blobs as a Field Type, Stored as SQLite's BLOB Class and Compared as SQLite Does

<intro>
Precondition: blocks 01-02. Today `Storage { integer, real, text }` and `Value = std::variant<std::monostate,
std::int64_t, double, std::string>` (field_type.hpp); `detail::storage_rank` ranks NULL 0, numbers 1, text 2;
`order_stored` compares texts and numbers. load_options.hpp's `detail::value_matches_member<Member>` maps storage
integer → int64_t, real → double, and every other storage → std::string. In
src/db/include/zerox/db/sqlite_repository.hpp, `detail::bind_stored` binds every non-monostate alternative with
`statement.bind(parameter, v)`, which has no overload for a byte vector: adding the alternative breaks the db's
build, so this block also gives `bind_stored` its blob branch (the db's column type and read are block 04's).
This block adds the blob type, its class in `Storage` and `Value`, SQLite's order for it, its hex JSON form, the
query's acceptance of blob values, and the sample record `Recording` (a duration and a blob, each also optional)
the tests of blocks 03-05 share.
Files: cmake/dependencies.cmake (`algorithm` in `BOOST_INCLUDE_LIBRARIES`), src/core/CMakeLists.txt (`Boost::algorithm`
PUBLIC on zerox_core), src/core/include/zerox/core/bytes.hpp (new), src/core/include/zerox/core/field_type.hpp,
src/core/include/zerox/core/load_options.hpp, src/db/include/zerox/db/sqlite_repository.hpp (`bind_stored` only),
tests/support/include/zerox/testing/sample_records.hpp, tests/support/include/zerox/testing/sample_builders.hpp,
tests/unit/core/field_type_test.cpp, tests/unit/core/load_options_test.cpp.
Focused run: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^(field_type_test|load_options_test)\.')`
</intro>

<red>
- test: field_type_test BytesStorageIsBlob — Field_type<Bytes>::storage is Storage::blob, not nullable, json_is_string true; optional<Bytes> nullable; Described<Recording> holds (static_assert) — fails now: Bytes, Storage::blob and Recording do not exist
- test: field_type_test BytesStoreAsThemselvesAndReadBack — Bytes{0x00, 0xFF} → Value holding those bytes; from_stored gives them back; an empty Bytes round-trips as empty, not as monostate — fails now: Bytes does not exist
- test: field_type_test BytesFromStoredRefusesAText — Value string "00FF" for Bytes → invalid naming the field — fails now: Bytes does not exist
- test: field_type_test BytesFromJsonAndFromTextReadHexDigits — "00ff" and "00FF" → {0x00, 0xFF}, "" → empty; "0", "zz", "0x00" and json 42 → invalid "expected hex digits" naming the field; from_text "0A" → {0x0A} — fails now: Bytes does not exist
- test: field_type_test OrderStoredPutsBlobsAfterTextAndComparesThemByteByByte — text "zz" < blob {0x00}; {0x01} < {0x01, 0x00} < {0x02}; {0x80} > {0x7F} (unsigned); equal blobs order 0 — fails now: Value has no blob alternative
- test: field_type_test CompareStoredOnBlobs — {0x01} = {0x01} true, <> {0x02} true, < {0x02} true; a NULL column against a blob false for =, <>; contains on two blobs false — fails now: Value has no blob alternative
- test: load_options_test ABlobConditionReadsHexAndApplyFindsTheRow — parse `[["data","=","00FF"]]` for Recording is valid and `apply` over `recordings_for_queries()` returns exactly the recording whose data is {0x00, 0xFF} — fails now: Recording and recordings_for_queries do not exist
- test: load_options_test ATextOperatorOnABlobMemberIsInvalid — `[["data","contains","00"]]` for Recording → invalid naming "data" — fails now: Recording does not exist
- test: load_options_test SortingByABlobFollowsSqlitesOrder — sort `[{"selector":"data"}]` over recordings_for_queries() gives ids in the byte order of their data (memcmp, then length) — fails now: Recording does not exist
</red>

### Implementation
```cmake
# cmake/dependencies.cmake
set(BOOST_INCLUDE_LIBRARIES "pfr;asio;dll;process;nowide;algorithm" CACHE STRING "")
# src/core/CMakeLists.txt: target_link_libraries(zerox_core PUBLIC … Boost::algorithm)
```
```cpp
// src/core/include/zerox/core/bytes.hpp
namespace zerox::core {
// Raw bytes: an image, a file, any binary data; SQLite's BLOB.
using Bytes = std::vector<std::byte>;
}

// src/core/include/zerox/core/field_type.hpp
enum class Storage { integer, real, text, blob };
using Value = std::variant<std::monostate, std::int64_t, double, std::string, Bytes>;
// detail::storage_rank: monostate 0, numbers 1, text 2, Bytes 3
// order_stored: two Bytes by std::lexicographical_compare_three_way over the bytes (std::byte compares unsigned),
//               shorter first when one is the start of the other
// compare_stored: no change beyond what order_stored gives; text operators stay text-only

template <>
struct Field_type<Bytes> {
    static constexpr Storage storage = Storage::blob;
    static constexpr bool nullable = false;
    static constexpr bool json_is_string = true;
    [[nodiscard]] static Value stored(const Bytes& member);
    [[nodiscard]] static std::expected<Bytes, Error> from_stored(std::string_view field, const Value& stored);   // Bytes alternative only: "not a blob"
    // A string of hex digits, two per byte, either case; boost::algorithm::unhex into a std::string, then its
    // chars as bytes; hex_decode_error → invalid "expected hex digits". Not a string → the same refusal.
    [[nodiscard]] static std::expected<Value, Error> from_json(std::string_view field, const nlohmann::json& json);
};

// src/core/include/zerox/core/load_options.hpp, detail::value_matches_member<Member>:
// storage blob → std::holds_alternative<Bytes>(value); text stays the last branch.

// src/db/include/zerox/db/sqlite_repository.hpp, detail::bind_stored: a Bytes value binds as a blob,
// statement.bind(parameter, pointer, static_cast<int>(size)) (SQLiteCpp copies it). An EMPTY Bytes binds a non-null
// pointer with size 0 — SQLite binds a null pointer as NULL, and an empty blob is not NULL.
```
```cpp
// tests/support/include/zerox/testing/sample_records.hpp — a sample record with a duration and a blob, each also optional
struct Recording {
    zerox::core::Id id;
    std::chrono::milliseconds length{0};
    zerox::core::Bytes data;
    std::optional<std::chrono::milliseconds> pause;
    std::optional<zerox::core::Bytes> thumbnail;
};
// Describe<Recording> at global scope like the others: table "Recording", one Field per member, standard() = id 0,
// length 0, data empty, the optionals empty. No Schema specialization (no keys).
// tests/support/include/zerox/testing/sample_builders.hpp:
//   Recording a_recording();                         // length 1500 ms, data {0x00, 0xFF}, pause 250 ms, thumbnail {0x89, 0x50}
//   std::vector<Recording> recordings_for_queries(); // ids 1..4, data {0x02}, {0x01, 0x00}, {0x00, 0xFF}, {0x01}
```

If a test or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] `Bytes` is declared once, in bytes.hpp; hex is read by `boost::algorithm::unhex`, no hand-written hex decoder
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**' --globs '!**/*.pb.cc' --globs '!**/*.pb.h')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^(field_type_test|load_options_test|sqlite_repository_test|sqlite_load_test)\.')` → all pass
- [ ] Regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset unit --stop-on-failure)` → all pass
</success>
</block>

<block id="04-sqlite-stores-duration-and-blob">
## TDDAB-4: Store, Read and Query Durations and Blobs in SQLite

<intro>
Precondition: block 03 (`Bytes`, `Storage::blob`, `Value`'s Bytes alternative, `bind_stored`'s blob branch, the
sample `Recording` with `a_recording()` and `recordings_for_queries()`). In src/db/include/zerox/db/sqlite_repository.hpp,
`detail::column_type<M>()` gives "INTEGER" for integer storage, "REAL" for real, and "TEXT" for everything else — so
a blob member gets a TEXT column; `detail::read_member` reads every non-integer, non-real column with `getText()` —
so a blob comes back as a `std::string` and `Field_type<Bytes>::from_stored` refuses it. A Recording therefore cannot
round-trip today. Durations already store as INTEGER through the table.
Files: src/db/include/zerox/db/sqlite_repository.hpp, tests/integration/db/sqlite_repository_test.cpp,
tests/integration/db/sqlite_load_test.cpp.
Focused run: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^(sqlite_repository_test|sqlite_load_test)\.')`
</intro>

<red>
- test: sqlite_repository_test CreateMakesTheRecordingTableWithBlobAndIntegerColumns — PRAGMA table_info("Recording"): length INTEGER NOT NULL, data BLOB NOT NULL, pause INTEGER nullable, thumbnail BLOB nullable — fails now: column_type gives TEXT for a blob
- test: sqlite_repository_test RecordingWithEveryMemberSetRoundTrips — save a_recording(), load by id → every member equal — fails now: the blob column is read with getText and from_stored refuses it
- test: sqlite_repository_test RecordingWithEveryOptionalEmptyRoundTrips — Describe<Recording>::standard() with data empty saved and loaded: optionals empty, data empty — fails now: the blob column is read with getText
- test: sqlite_repository_test AnEmptyBlobIsStoredAsAZeroLengthBlobNotNull — after saving a recording with empty data, `SELECT typeof(data), length(data) FROM Recording` gives "blob", 0, and load by id gives data empty — fails now: the load reads the column with getText and from_stored refuses it
- test: sqlite_load_test BlobConditionsAndOrderGiveTheRowsApplyGives — over recordings_for_queries() saved, load with `[["data",">=","0100"]]` sorted by data, and with `[["length",">",1000]]`, give the same ids in the same order as `zerox::core::apply` over the same vector — fails now: the blob column is read with getText
</red>

### Implementation
```cpp
// src/db/include/zerox/db/sqlite_repository.hpp
// detail::column_type<M>(): Storage::blob → "BLOB" (integer, real, text unchanged).
// detail::read_member: Storage::blob → Value{Bytes} from column.getBlob() and column.getBytes() (a zero-length blob
// may give a null pointer: then the empty Bytes); NULL stays monostate.
// ensure_table's check of an existing table compares the declared types it gets from column_type: no change.
```

If a test or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] A blob query value is bound, never formatted into the SQL
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**' --globs '!**/*.pb.cc' --globs '!**/*.pb.h')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^(sqlite_repository_test|sqlite_load_test|sqlite_schema_test|repository_contract_test)\.')` → all pass
- [ ] Regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset unit --stop-on-failure)` → all pass
</success>
</block>

<block id="05-c-door-duration-and-blob">
## TDDAB-5: Convert Durations and Blobs Between a Record and Its C Row

<intro>
Precondition: blocks 02-03 (the duration specialization, `Bytes`, the sample `Recording` and `a_recording()`).
src/facade/include/zerox/facade/c_convert.hpp's `detail::to_c_member` / `from_c_member` handle Id, int64_t, bool,
double, std::string (concept `C_name`: `char text[N]`), Utc_time, an enum and `std::optional<M>` (concept
`C_optional`); any other member type hits `static_assert(sizeof(M) == 0, "unsupported member type")`. This block adds
durations (the count: `int64_t` for an integral Rep, `double` for a floating one) and blobs (a C struct
`{ unsigned char data[N]; size_t size; }`, new concept `C_bytes`). Record → C copies at most N bytes and sets `size`
to the blob's whole size, so a C caller sees `size > N` when its buffer was too small (snprintf's rule); C → record
refuses `size > N` with invalid "size beyond the buffer" naming the member.
Files: src/facade/include/zerox/facade/c_convert.hpp, tests/unit/facade/c_convert_test.cpp.
Focused run: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^c_convert_test\.')`
</intro>

<red>
- test: c_convert_test RecordingRoundTripsThroughTheCRow — a_recording() → to_c<Recording, recording_c> → length 1500, data bytes 00 FF with size 2, pause {true, 250}, thumbnail {true, {0x89,0x50}, 2}; from_c gives a recording equal member by member — fails now: to_c_member has no branch for a duration or Bytes (static_assert)
- test: c_convert_test ABlobLargerThanTheBufferKeepsItsWholeSizeInTheCRow — data of 40 bytes into a 32-byte buffer: the first 32 copied, size 40 — fails now: no Bytes branch
- test: c_convert_test ACSizeBeyondTheBufferIsInvalidNamingTheMember — recording_c with data.size 33 on a 32-byte buffer → from_c gives invalid with field "data" — fails now: no Bytes branch
- test: c_convert_test AFloatingDurationIsADoubleCount — a record member std::chrono::duration<double> 0.25 → C double 0.25 and back — fails now: no duration branch
</red>

### Implementation
```cpp
// src/facade/include/zerox/facade/c_convert.hpp
// A C struct that carries bytes in a fixed buffer: data is the buffer, its size the capacity; size the count.
template <class C>
concept C_bytes = /* data is an array of unsigned char */ && requires(C c) { { c.size } -> std::convertible_to<std::size_t>; };

// to_c_member: a duration → static_cast<C>(value.count()); Bytes → C made{}, memcpy of min(size, capacity), made.size = value.size()
// from_c_member: a duration → M{static_cast<typename M::rep>(value)}; Bytes → size > capacity → invalid "size beyond the buffer", else the first size bytes
// The header comment's list of mappings gains both.
```
The test's C side (in c_convert_test.cpp, beside session_c): `struct bytes_c { unsigned char data[32]; size_t size; };`,
`struct optional_bytes_c { bool has_value; bytes_c value; };`, `struct recording_c { int64_t id; int64_t length;
bytes_c data; optional_int_c pause; optional_bytes_c thumbnail; };`, and, for the last test, a record `{ Id id; std::chrono::duration<double> span; }` with its C struct
`{ int64_t id; double span; }`, declared in the test file (the conversion needs PFR only, no `Describe`).

If a test or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] Every field type of the table has its C mapping; `static_assert(sizeof(M) == 0, …)` is reached by no member type of the samples
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**' --globs '!**/*.pb.cc' --globs '!**/*.pb.h')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^c_convert_test\.')` → all pass
- [ ] Regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset unit --stop-on-failure)` → all pass
</success>
</block>

<block id="06-settings-of-any-shape">
## TDDAB-6: Read an App's Settings of Its Own Shape, Every Section Member a Field Type

<intro>
Precondition: blocks 01-03 (`from_text`, durations, blobs in the table). Today src/core/include/zerox/core/settings.hpp
declares `Log_level`, `Db_settings{path}`, `Log_settings{path, level}`, `struct Settings { Db_settings db; Log_settings log; }`,
`Settings_sources`, `argument_prefix`, `environment_prefix` and the non-template
`std::expected<Settings, Error> parse_settings(const Settings_sources&)`; src/core/src/settings.cpp reads the file
(nlohmann), the variables `<APP>_<SECTION>__<KEY>=value` and the arguments `--<app>:<section>:<key>=value` into
`Settings` by PFR, with its own conversions that know only `std::string` and enums. An app cannot add a section.
This block makes the reader a template over the app's shape and reads each member through `Field_type` — the file's
value by `from_json`, a variable's or argument's text by `from_text`, then `from_stored`. The layers, the prefixes,
the lower-casing of section and key from variables and arguments, the ignoring of variables and arguments that are
not the app's, the refusal of an argument without `=`, of an unknown section or key, and of an empty db or log path
stay as today; a refusal's field is "<section>.<key>" and its detail starts with the source (the file's name, the
variable, the argument).
Files: src/core/include/zerox/core/settings.hpp, src/core/src/settings.cpp, tests/support/include/zerox/testing/sample_settings.hpp
(new), tests/unit/core/settings_test.cpp.
Focused run: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^settings_test\.')`
</intro>

<red>
- test: settings_test AnAppsOwnSectionStartsFromItsMembersDefaults — parse_settings<Sample_settings>(make_sources()) → sync is Sync_settings{} (server "localhost", port 8080, enabled false, ratio 0.5, timeout 250 ms, hand right, label empty), db and log paths the defaults from the sources — fails now: Sample_settings and parse_settings<S> do not exist
- test: settings_test TheFileSetsEveryTypeOfAnAppsSection — file `{"sync":{"server":"s","port":9000,"enabled":true,"ratio":0.75,"timeout":1000,"hand":"left","label":"x"}}` → each member set — fails now: parse_settings<S> does not exist
- test: settings_test VariablesAndArgumentsSetAnAppsSectionFromText — SAMPLE_SYNC__PORT=9001, SAMPLE_SYNC__ENABLED=true, SAMPLE_SYNC__RATIO=0.25, argument --sample:sync:timeout=2000 → port 9001, enabled, ratio 0.25, timeout 2000 ms; the argument wins over a variable of the same key — fails now: parse_settings<S> does not exist
- test: settings_test AVariableWhoseTextIsNotTheMembersFormIsInvalidNamingIt — SAMPLE_SYNC__PORT=abc → invalid, field "sync.port", detail contains "SAMPLE_SYNC__PORT" — fails now: parse_settings<S> does not exist
- test: settings_test AFileValueOfTheWrongTypeInAnAppsSectionIsInvalidNamingTheFile — `{"sync":{"port":"9000"}}` → invalid, field "sync.port", detail contains "sample-settings.json" — fails now: parse_settings<S> does not exist
- test: settings_test AnOptionalMemberTakesAValueOrNullFromTheFileAndItsTextFromAnArgument — file `{"sync":{"label":"x"}}` → "x"; file `{"sync":{"label":null}}` → nullopt; file `{"sync":{"label":"x"}}` with argument --sample:sync:label=null → the string "null" (the text form of an optional text) — fails now: parse_settings<S> does not exist
- test: settings_test AnUnknownKeyOfAnAppsSectionIsInvalid — `{"sync":{"colour":"red"}}` → invalid, field "sync.colour" — fails now: parse_settings<S> does not exist
- test: settings_test AShapeWithoutTheDbAndLogSectionsIsNotASettingsShape — static_assert(Settings_shape<Settings>), static_assert(Settings_shape<Sample_settings>), static_assert(!Settings_shape<Sync_settings>) — fails now: Settings_shape does not exist
</red>

### Implementation
```cpp
// src/core/include/zerox/core/settings.hpp — Log_level, Db_settings, Log_settings, Settings, Settings_sources,
// argument_prefix, environment_prefix unchanged.

// An app's settings: an aggregate with the sections db and log, every other member a section — an aggregate whose
// members are field types (Field_member), its defaults their initializers. A section's and a key's name is the
// member's (PFR), the same in the file, the variable and the argument.
template <class S>
concept Settings_shape = std::is_aggregate_v<S> && std::same_as<decltype(S::db), Db_settings> &&
                         std::same_as<decltype(S::log), Log_settings>;

namespace detail {
// One setting written as text: its section and key lower-cased, its value as written.
struct Setting_text { std::string section; std::string key; std::string value; };
// "<APP>_<SECTION>__<KEY>=value" of this app → its setting; any other variable → nullopt (ignored).
[[nodiscard]] std::optional<Setting_text> environment_setting(std::string_view variable, std::string_view app_name);
// "--<app>:<section>:<key>=value" → its setting; not this app's, or no ':' after the prefix → nullopt (ignored);
// this app's without '=' → invalid, field "<section>.", detail "<argument>: argument without a value".
[[nodiscard]] std::expected<std::optional<Setting_text>, Error> argument_setting(std::string_view argument, std::string_view app_name);
}  // namespace detail

// Defaults (S{}; db.path = data_dir/process_name.db, log.path = data_dir/process_name-log.jsonl) < file <
// environment < arguments; the first refusal stops; an empty db.path or log.path after the layers is invalid.
template <Settings_shape S = Settings>
[[nodiscard]] std::expected<S, Error> parse_settings(const Settings_sources& sources);
// Each value reaches its member by a fold over the section's PFR indexes (the index is known at run time, as in
// today's apply_key): the file's JSON through Field_type<M>::from_json, a text through from_text<M>, then
// Field_type<M>::from_stored into the member; a refusal becomes Error{invalid, "<section>.<key>", "<source>: <detail>"}.
// A static_assert names a section whose members are not all Field_member.

// src/core/src/settings.cpp: what is not a template stays here — detail::environment_setting,
// detail::argument_setting, the lower-casing; the per-type conversions assign_member are removed (Field_type does it).
```
```cpp
// tests/support/include/zerox/testing/sample_settings.hpp — the settings shape of a sample app, shared by the tests
struct Sync_settings {
    std::string server = "localhost";
    std::int64_t port = 8080;
    bool enabled = false;
    double ratio = 0.5;
    std::chrono::milliseconds timeout{250};
    Hand hand = Hand::right;                 // the samples' enum (sample_records.hpp)
    std::optional<std::string> label;
};
struct Sample_settings {
    zerox::core::Db_settings db;
    zerox::core::Log_settings log;
    Sync_settings sync;
};
```
Every test of settings_test.cpp that exists today passes unchanged (`parse_settings(sources)` without a template
argument is `parse_settings<Settings>`).

If a test or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] settings.cpp holds no conversion of a member type: every value passes through `Field_type` (`from_json`, `from_text`, `from_stored`)
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**' --globs '!**/*.pb.cc' --globs '!**/*.pb.h')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^(settings_test|bootstrap_test)\.')` → all pass
- [ ] Regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset unit --stop-on-failure)` → all pass
</success>
</block>

<block id="07-bootstrap-reads-an-apps-own-settings">
## TDDAB-7: Let the Bootstrap Read an App's Settings of Its Own Shape

<intro>
Precondition: block 06 (`Settings_shape`, `parse_settings<S>`, `zerox::testing::Sample_settings`). Today
src/app/include/zerox/app/bootstrap.hpp declares `process_sources(app_name, own_arguments)` and the non-template
`std::expected<Settings, Error> read_settings(app_name, own_arguments)`; src/app/src/bootstrap.cpp's read_settings
calls process_sources, then `parse_settings`, then creates the data dir when the db file's folder is the data dir
(any other folder must exist), refusing with storage "db.path" when it cannot.
This block makes read_settings a template over the shape, defaulting to `Settings`; the data-dir step stays a
non-template function in bootstrap.cpp.
Files: src/app/include/zerox/app/bootstrap.hpp, src/app/src/bootstrap.cpp, tests/integration/app/bootstrap_test.cpp.
Focused run: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^bootstrap_test\.')`
</intro>

<red>
- test: bootstrap_test ReadSettingsOfAnAppsShapeReadsItsOwnSectionFromItsArguments — read_settings<Sample_settings>("bootstrap_test", {"--bootstrap_test:db:path=<temp>/a.db", "--bootstrap_test:log:path=<temp>/a.jsonl", "--bootstrap_test:sync:port=9000"}) → sync.port 9000, sync.server "localhost", db.path the given one — fails now: read_settings is not a template
- test: bootstrap_test ReadSettingsOfAnAppsShapeRefusesItsSectionsBadValue — the same with "--bootstrap_test:sync:port=abc" → invalid, field "sync.port" — fails now: read_settings is not a template
</red>

### Implementation
```cpp
// src/app/include/zerox/app/bootstrap.hpp
namespace detail {
// The data dir is created when the db file is meant to be in it; any other folder must exist.
[[nodiscard]] std::expected<void, zerox::core::Error> prepare_data_dir(const zerox::core::Db_settings& db, const zerox::core::Settings_sources& sources);
}
// process_sources → parse_settings<S> → detail::prepare_data_dir(settings.db, sources) → the settings.
template <zerox::core::Settings_shape S = zerox::core::Settings>
[[nodiscard]] std::expected<S, zerox::core::Error> read_settings(std::string_view app_name, std::span<const std::string> own_arguments);
// src/app/src/bootstrap.cpp: process_sources and detail::prepare_data_dir (the body of today's data-dir step).
```
The temp folder comes from `zerox::testing::Temp_dir`, as in the tests already there.

If a test or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] The tests of bootstrap_test.cpp that exist today pass unchanged
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**' --globs '!**/*.pb.cc' --globs '!**/*.pb.h')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^bootstrap_test\.')` → all pass
- [ ] Regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset unit --stop-on-failure)` → all pass
</success>
</block>

<block id="08-log-also-on-the-console">
## TDDAB-8: Write the Log Also on Standard Error When the Settings Ask for It

<intro>
Precondition: block 06 (settings read every field type: a `bool` member of a section is readable). Today
`Log_settings{std::string path; Log_level level{info};}` (src/core/include/zerox/core/settings.hpp) and
src/app/include/zerox/app/json_log.hpp declares `open_json_log(const std::filesystem::path& file, Log_level level)`:
src/app/src/json_log.cpp makes a `basic_file_sink_mt`, a logger "json_log" not registered globally, the pattern
`{"level":"%l",%v}`, the level, `flush_on(trace)`. tests/integration/app/json_log_test.cpp calls it as
`open_json_log(file, zerox::core::Log_level::info)`. tests/support/include/zerox/testing/run_program.hpp's
`run_program(program, arguments, extra_environment)` runs a program and returns `Program_result{exit_code, out, err}`
(tests/integration/testing/CMakeLists.txt builds its probe `program_echo` and passes its path to the test as a
compile definition `$<TARGET_FILE:program_echo>`).
This block adds `bool console = false` to `Log_settings` and makes `open_json_log` take the log's settings; when
console is true the same logger also has spdlog's `stderr_sink_mt`, with the same pattern. A probe program in the
tests opens the log as told and writes one event, so the test reads its standard error as it is.
Files: src/core/include/zerox/core/settings.hpp, src/app/include/zerox/app/json_log.hpp, src/app/src/json_log.cpp,
tests/unit/core/settings_test.cpp, tests/integration/app/json_log_test.cpp, tests/integration/app/json_log_probe.cpp (new),
tests/integration/app/CMakeLists.txt.
Focused run: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^(json_log_test|settings_test)\.')`
</intro>

<red>
- test: settings_test TheLogIsOnTheConsoleOnlyWhenAsked — defaults: log.console false; SAMPLE_LOG__CONSOLE=true → true; file `{"log":{"console":true}}` → true — fails now: Log_settings has no console
- test: json_log_test WithConsoleTheLineGoesAlsoToStandardError — json_log_probe <temp>/log.jsonl true → exit 0, err equals the file's content ("{\"level\":\"info\",\"event\":\"probe\"}\n"), out empty — fails now: open_json_log takes (path, level) and the probe does not exist
- test: json_log_test WithoutConsoleStandardErrorStaysEmpty — json_log_probe <temp>/log.jsonl false → exit 0, err empty, the file holds the line — fails now: the probe does not exist
- test: json_log_test OpenJsonLogTakesTheLogsSettings — the tests already there call open_json_log(Log_settings{file, Log_level::info}) and keep their assertions; a Log_settings with level warn writes no info line — fails now: open_json_log takes (path, level)
</red>

### Implementation
```cpp
// src/core/include/zerox/core/settings.hpp
struct Log_settings {
    std::string path;
    Log_level level{Log_level::info};
    bool console = false;   // also on standard error: standard output is the program's own
};

// src/app/include/zerox/app/json_log.hpp — replaces open_json_log(path, level)
[[nodiscard]] std::expected<std::shared_ptr<spdlog::logger>, zerox::core::Error> open_json_log(const zerox::core::Log_settings& settings);
// src/app/src/json_log.cpp: the file sink at settings.path; settings.console → also
// std::make_shared<spdlog::sinks::stderr_sink_mt>() (<spdlog/sinks/stdout_sinks.h>, no colour: the line stays JSON);
// one logger over both sinks (spdlog::logger(name, sinks_init_list)), the pattern set on the logger (every sink),
// level, flush_on(trace) as today.
```
```cpp
// tests/integration/app/json_log_probe.cpp — a test probe: argv[1] the log file, argv[2] "true" | "false" the console;
// open_json_log(Log_settings{argv[1], Log_level::info, argv[2] == "true"}), log_event(info, "probe", {}), exit 0;
// exit 1 when the log does not open.
```
```cmake
# tests/integration/app/CMakeLists.txt
add_executable(json_log_probe json_log_probe.cpp)
zerox_target(json_log_probe)
target_link_libraries(json_log_probe PRIVATE zerox::app)
# json_log_test: + compile definition ZEROX_JSON_LOG_PROBE="$<TARGET_FILE:json_log_probe>", add_dependencies, + zerox::testing (run_program)
```
The probe writes nothing itself on standard output or standard error: only the logger does.

If a test or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] The console line is written by spdlog's sink, on the same logger as the file; no `std::cout`, `std::cerr`, `printf` in src/
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**' --globs '!**/*.pb.cc' --globs '!**/*.pb.h')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^(json_log_test|settings_test|bootstrap_test)\.')` → all pass
- [ ] Regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset unit --stop-on-failure)` → all pass
</success>
</block>

<block id="09-c-door-kit-for-jobs">
## TDDAB-9: Give the C Door's Kit the Cancellation Handle and the Progress Callback of a Job

<intro>
No precondition beyond the code as it is. The kit src/facade/include/zerox/facade/ holds area_states.hpp,
refusal.hpp, c_convert.hpp (target zerox_facade, INTERFACE, linking zerox::core, Boost::pfr, magic_enum).
`zerox::core::Progress = std::function<void(double percent)>` (src/core/include/zerox/core/job.hpp); a job method
takes a `std::stop_token` and a `const Progress&`. An app's C door needs a cancellation handle the C caller owns and
a C progress callback; today every app would write them itself. This block adds them to the kit, knowing no app's
C names: the app's header names the handle, the app's door derives it from `zerox::facade::Cancel`.
Files: src/facade/include/zerox/facade/job_door.hpp (new), src/facade/CMakeLists.txt (comment only: the kit's list),
tests/unit/facade/job_door_test.cpp (new), tests/unit/facade/CMakeLists.txt.
Focused run: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^job_door_test\.')`
</intro>

<red>
- test: job_door_test ANewHandleIsNotRequestedUntilRequested — new_cancel<Sample_cancel>() not null, requested false; request → requested true and token_of(handle).stop_requested() true; free_cancel frees it — fails now: job_door.hpp does not exist
- test: job_door_test RequestingRunsTheStopCallbacksOfItsToken — a std::stop_callback on token_of(handle) runs once on request — fails now: job_door.hpp does not exist
- test: job_door_test ANullHandleIsATokenNeverRequested — request(nullptr) and free_cancel<Sample_cancel>(nullptr) do nothing; requested(nullptr) false; token_of(nullptr).stop_possible() false — fails now: job_door.hpp does not exist
- test: job_door_test ProgressOfForwardsThePercentAndTheContext — progress_of(callback, &context) called with 42.5 → the C callback got &context and 42.5 — fails now: progress_of does not exist
- test: job_door_test ProgressOfANullCallbackDoesNothing — progress_of(nullptr, nullptr) is callable and calling it with 10.0 does nothing — fails now: progress_of does not exist
</red>

### Implementation
```cpp
// src/facade/include/zerox/facade/job_door.hpp — header-only, namespace zerox::facade
// The body of an app's C cancellation handle. The app's C header: typedef struct <app>_cancel <app>_cancel;
// its door: struct <app>_cancel : zerox::facade::Cancel {}; and its four C functions call the ones below.
struct Cancel {
    std::stop_source source;
};

template <class Handle>
    requires std::derived_from<Handle, Cancel>
[[nodiscard]] Handle* new_cancel() noexcept;                   // std::make_unique<Handle>().release(), handed to the C caller; std::bad_alloc → null
void request(Cancel* cancel) noexcept;                          // null: nothing
[[nodiscard]] bool requested(const Cancel* cancel) noexcept;    // null: false
template <class Handle>
    requires std::derived_from<Handle, Cancel>
void free_cancel(Handle* cancel) noexcept;                      // taken back: std::unique_ptr<Handle> owned{cancel}; null: nothing (no raw delete)
[[nodiscard]] std::stop_token token_of(const Cancel* cancel) noexcept;   // null: std::stop_token{} (never requested)

// A C progress callback; an app's C typedef with the same signature is the same type.
using C_progress = void (*)(void* context, double percent);
// The job's Progress from the C callback and its context; a null callback gives a Progress that does nothing.
// The callback runs on the job's thread.
[[nodiscard]] zerox::core::Progress progress_of(C_progress callback, void* context);
```
The test declares its handle as an app does: `struct Sample_cancel : zerox::facade::Cancel {};`, and a C callback that
records its context and percent.

If a test or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] job_door.hpp names no app and declares no `extern "C"` function
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**' --globs '!**/*.pb.cc' --globs '!**/*.pb.h')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^job_door_test\.')` → all pass
- [ ] Regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset unit --stop-on-failure)` → all pass
</success>
</block>

## Execution Order
01-field-types-read-from-text          → no dependencies
02-duration-field-type                 → depends on 01
03-blob-field-type                     → depends on 01, 02
04-sqlite-stores-duration-and-blob     → depends on 03
05-c-door-duration-and-blob            → depends on 02, 03
06-settings-of-any-shape               → depends on 01, 02, 03
07-bootstrap-reads-an-apps-own-settings → depends on 06
08-log-also-on-the-console             → depends on 06
09-c-door-kit-for-jobs                 → no dependencies
