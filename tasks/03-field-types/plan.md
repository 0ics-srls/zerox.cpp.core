# TDDAB Plan: 03-field-types — one table of field types: 64-bit integers, booleans, UTC instants and optional members, the same in the store, the query and the C door
**Date:** 2026-12-21

<mission>
## The project
zerox.cpp.core is the reusable C++23 core of 0ics, public at `github.com/0ics-srls/zerox.cpp.core` (MIT; v0.2.0 runs
on macOS and Linux). This plan is executed from the SimBi repository `/Users/mail0ics.it/dev/simbi-app/`, where the
library is the git submodule **`/Users/mail0ics.it/dev/simbi-app/externals/zerox.cpp.core/`** on its branch `simbi-develop` (the library's work while SimBi is built; no release from it until SimBi is done).
Every path below is relative to that folder; **every git command — a block's commit included — runs in that
repository** (`git -C externals/zerox.cpp.core …`), and the Memory Bank a block updates is the library's,
`externals/zerox.cpp.core/memory-bank/`. Nothing of SimBi's own files changes.

A record is a plain aggregate whose first member is `zerox::core::Id id`, described beside it by
`zerox::core::Describe<T>` (`table`, one `Field` per member, `standard()`); Boost.PFR gives the members and their
names. Today the library knows four member types — `Id`, `double`, `std::string`, an enum — and each of the places
that handle members repeats that list in its own `if constexpr` chain:
- `src/db/include/zerox/db/sqlite_repository.hpp`: `detail::column_type<M>()`, `detail::bind_member`,
  `detail::read_member`, `bind_values` (the query's values), every column declared `NOT NULL` but the id, and
  `check_columns` expecting `notnull == (index != 0)`;
- `src/core/include/zerox/core/load_options.hpp`: `Value = std::variant<Id, double, std::string>`,
  `detail::parse_value<Member>` (JSON → Value), `detail::value_matches_member`, `detail::matches_member`,
  `detail::compare_members`;
- `src/core/include/zerox/core/check.hpp`: the limits of a `Field` checked on `double` members only;
- `src/facade/include/zerox/facade/c_convert.hpp`: `detail::to_c_member` / `from_c_member` (Id ⇄ int64_t,
  double ⇄ double, string ⇄ a struct with `char text[N]`, enum ⇄ the C enum by position).

## Decisions (owner 2026-12-20/21, and the lead's within them)
- The owner: «?TipiDiCampo{int, bool, optional, istante UTC: tabella unica dei tipi di campo}» (SimBi's Memory Bank,
  2026-12-21), «fai tutto ciò che manca in libreria» (2026-12-21).
- **One table**: `zerox/core/field_type.hpp`, `template <class M> struct Field_type;`, one specialization per member
  type; the store, the query and the check use it and repeat no list. A type without a specialization does not
  satisfy the concept `Field_member<M>`, and `Described<T>` requires every member to satisfy it.
- **The stored value is SQLite's own**: `zerox::core::Value = std::variant<std::monostate, std::int64_t, double,
  std::string>` (NULL, INTEGER, REAL, TEXT). Every member type stores as one of them; the query compares stored
  values the way SQLite does, so the in-memory `apply<T>` and the SQL give the same rows. (Breaking: `Value` held
  `Id`, `double`, `std::string`.)
- The types, their storage and their JSON form in a query:

  | Member | Storage (`Field_type<M>::storage`) | Stored | JSON in a query |
  |---|---|---|---|
  | `zerox::core::Id` | `integer` | its `value` | an integer |
  | `std::int64_t` (new) | `integer` | itself | an integer |
  | `bool` (new) | `integer` | 0 or 1 | `true` / `false` |
  | `double` | `real` | itself | a number |
  | `std::string` | `text` | itself | a string |
  | an enum | `text` | its declared name (magic_enum) | a declared name |
  | `zerox::core::Utc_time` (new) = `std::chrono::sys_time<std::chrono::microseconds>` | `integer` | microseconds since 1970-01-01T00:00:00Z | an ISO 8601 UTC string `YYYY-MM-DDTHH:MM:SS[.ffffff]Z` |
  | `std::optional<M>`, M any of the above (new) | M's | M's, or `std::monostate` when empty | M's, or `null` |

  `Field_type<M>::nullable` is true only for `std::optional<M>`. The first member, the id, is never optional.
- An ISO instant is parsed with Howard Hinnant's `date` library (MIT, header-only, the origin of `std::chrono`'s
  calendar): `date::parse("%FT%TZ", time)`. Apple's libc++ has no `std::chrono::parse`. Fetched as
  `https://github.com/HowardHinnant/date.git`, tag `v3.0.6`, SYSTEM, `BUILD_TZ_LIB OFF`, `ENABLE_DATE_TESTING OFF`,
  target `date::date`.
- Nulls in a query follow SQL: `["x", "=", null]` → `"x" IS NULL`, `["x", "<>", null]` → `"x" IS NOT NULL`; `null`
  with any other operator, or on a member that is not optional, is `invalid`; a NULL column compared with a value is
  false for every operator (so also for `<>`); ascending order puts NULLs first, descending last (SQLite's rule).
- `check<T>`: a `Field`'s limits apply to `double` and `std::int64_t` members, and to an `std::optional` of them when
  it holds a value; NaN stays invalid.
- The C door: `std::int64_t` ⇄ `int64_t`, `bool` ⇄ `bool`, `Utc_time` ⇄ `int64_t` microseconds since 1970 UTC,
  `std::optional<M>` ⇄ a C struct `{ bool has_value; <M's C type> value; }` (concept `C_optional`); reading an empty
  one gives `std::nullopt` and ignores `value`.
- The test fixtures get one sample record that holds every type, `zerox::testing::Session` (in
  `tests/support/include/zerox/testing/sample_records.hpp`, beside Player, Cue, Current_player):
  `Id id; Id player; std::optional<Id> cue; std::int64_t shots; bool finished; Utc_time started;
  std::optional<Utc_time> ended; std::optional<double> score; std::optional<std::string> note;
  std::optional<Tip> tip;` (Tip is the samples' existing enum), table `"Session"`, `shots` limits [0, 10000],
  `score` limits [0, 1]; its schema (`sample_schemas.hpp`): foreign keys `player → Player`, `cue → Cue` (a NULL cue
  has no parent, as SQL says), index `{player, started}`.

## The tests before this plan
`(cd externals/zerox.cpp.core && ctest --test-dir build/debug -N)` lists 197 (196 without DEV). Every test that
passes today passes after, with the same name; a test that builds a `Value` from an `Id` changes only that
construction.

## Shared Capabilities
| Capability (what it does) | Owner (path + symbol) | Consumed by |
|---|---|---|
| A member type's storage, nullability, stored form, JSON form | `src/core/include/zerox/core/field_type.hpp`: `Field_type<M>`, `Field_member<M>` — NEW, block 01 | load_options (02), sqlite_repository (03), check (01) |
| The instant type | `src/core/include/zerox/core/utc_time.hpp`: `Utc_time` — NEW, block 01 | field_type, c_convert (04), samples |
| The stored value | `zerox::core::Value` in `field_type.hpp` — CHANGED, block 01 (moved from load_options.hpp) | load_options, sqlite_repository |
| SQL comparison of stored values | `zerox::core::compare_stored` (field_type.hpp) — NEW, block 01 | apply<T> (02); the SQL side is SQLite itself (03) |
| The sample record with every type | `zerox::testing::Session` + its `Describe` and `Schema` — NEW, block 01 | tests of 01-04 |

## Design principles
- KISS: one traits template; each consumer asks it, none keeps its own list.
- DRY: the list of member types exists once, in `Field_type`; a new type is one specialization.
- SRP: `Field_type` knows a type's storage; the repository knows SQL; the query knows filters; c_convert knows C.
- OCP: a new member type is a new `Field_type` specialization (and its C mapping); the repository and the query are not edited.
- LSP: every member type behaves the same through the store and the query: what the SQL returns, `apply` returns.
- ISP: `Field_type<M>` exposes what its consumers use — storage, nullable, stored, from_stored, from_json — nothing else.
- DIP: the repository and the query depend on the table's contract, not on the concrete member types.

## Code rules
- A RED test fails: it does not compile, because what it uses does not exist yet, or it runs and fails. Run it and read the result — do not work it out. A test that passes is not a RED: change its data (a date, an id, an input), never its assertions, run it again, and name it in the answer. Nothing is written to make a RED compile: no stand-in type, no local interface, no cast, no edit of generated code — testing-principles.md 1.1, 2.1
- The plan ends with 0 errors and 0 warnings. Nothing is pre-existing: what is problematic is declared in this mission; any other failure met during the execution — a test, a warning, the environment — is fixed in FIX with Protocol D — principles.md 6.1
- GREEN, EXECUTE and FIX: write the code, build it, run the focused tests, and fix what the compiler, the analyzers and the tests report. Do not simulate them in the reasoning: a red build costs seconds, a long reasoning costs minutes — principles.md 7.1
- A closed set of values is an enum (`Storage { integer, real, text }`), never strings — code-principles.md 3.3
- Errors are values: `std::expected<…, zerox::core::Error>` with `Error_code::invalid` and the member's name as the field; no exception for a bad input — principles.md 4.1
- Values from input are always bound, never formatted into SQL — branches/data.md, overlays/cpp/language.md
- Test objects come from the shared sample records and builders (`zerox::testing`), never built inline test by test — testing-principles.md 5.1
- No test is weakened to quiet an analyzer; a finding on one system only is a toolchain difference — owner 2026-12-21
- C++23; types `Leading_upper_snake_case`; functions, variables, enumerators `snake_case`; private members `m_` — overlays/cpp/language.md §1
- The library names no app (`grep -rni "simbi" externals/zerox.cpp.core/src externals/zerox.cpp.core/tests externals/zerox.cpp.core/cmake` finds nothing) — owner 2026-12-21

## Commands
Every command runs from the repository root; one that needs another folder runs in a subshell — `(cd web && npm test)` — so the next one still starts from the root.
- Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**')` → exit 0
- Fast regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset unit --stop-on-failure)`
- Whole suite (FINAL REVIEW): `(cd externals/zerox.cpp.core && ctest --preset all --stop-on-failure)` and `(cd externals/zerox.cpp.core && cmake --preset asan && cmake --build --preset asan && ctest --preset asan --stop-on-failure)`
- Linux (last block): `(cd externals/zerox.cpp.core && tools/linux/run.sh sh -c 'cmake --preset debug && cmake --build --preset debug && ctest --preset all --stop-on-failure && cmake --preset asan && cmake --build --preset asan && ctest --preset asan --stop-on-failure')`
No criterion needs a running service.
</mission>

<block id="01-field-type-table">
## TDDAB-1: Give the Core One Table of Field Types, With UTC Instants, Integers, Booleans and Optionals

<intro>
No precondition. Today `Value` is declared in src/core/include/zerox/core/load_options.hpp as
`std::variant<Id, double, std::string>`; check.hpp checks only `double` members; `Described<T>` (describe.hpp)
requires `table`, `standard()` and one field per member, nothing about the member types. The samples
(tests/support/include/zerox/testing/sample_records.hpp, sample_schemas.hpp, sample_builders.hpp) hold Player, Cue,
Current_player and the enums Hand and Tip. This block adds the table and the sample Session; nothing consumes the table
yet but check<T>.
Files: cmake/dependencies.cmake (date), src/core/CMakeLists.txt (date::date PUBLIC),
src/core/include/zerox/core/utc_time.hpp (new), src/core/include/zerox/core/field_type.hpp (new),
src/core/include/zerox/core/load_options.hpp (Value moves out, the include is added), src/core/include/zerox/core/describe.hpp,
src/core/include/zerox/core/check.hpp, tests/support/include/zerox/testing/{sample_records,sample_schemas,sample_builders}.hpp,
tests/unit/core/field_type_test.cpp (new), tests/unit/core/check_test.cpp, tests/unit/core/CMakeLists.txt.
Focused run: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^(field_type_test|check_test)\.')`
</intro>

<red>
- test: field_type_test — the storage of each type: Id, int64_t, bool, Utc_time integer; double real; string and an enum text; optional<M> M's — fails now: field_type.hpp does not exist
- test: field_type_test — nullable is true for optional<int64_t>, optional<Utc_time>, optional<std::string>, false for every non-optional type — fails now: Field_type does not exist
- test: field_type_test — stored and from_stored round-trip each type: Id{7}→7, int64 -5, true→1, false→0, 0.25, "x", Tip::hard→"hard", a Utc_time of 2026-12-21T10:30:00.123456Z→1797849000123456 — fails now: Field_type does not exist
- test: field_type_test — an empty optional stores std::monostate and std::monostate reads back as nullopt — fails now: Field_type does not exist
- test: field_type_test — from_stored refuses with invalid naming the field: a bool stored as 2, an enum stored as "huge", std::monostate for a non-optional member — fails now: Field_type does not exist
- test: field_type_test — from_json: integer for Id/int64 (1.5 → invalid "expected an integer"), true/false for bool ("yes" → invalid), a number for double, a declared name for an enum, null for an optional (→ monostate) and null for a non-optional → invalid — fails now: Field_type does not exist
- test: field_type_test — from_json of Utc_time: "2026-12-21T10:30:00Z" and "2026-12-21T10:30:00.123456Z" give their microseconds; "2026-12-21 10:30:00", "2026-12-21T10:30:00+01:00" and 42 → invalid "expected an ISO 8601 UTC time" — fails now: Field_type does not exist
- test: field_type_test — compare_stored follows SQLite: integers and reals numerically, texts by bytes; a NULL against a value is false for =, <>, <, >; is-null and is-not-null on monostate — fails now: compare_stored does not exist
- test: field_type_test — Described<Session> holds and a record with a member of an unsupported type (a float) does not satisfy Described (static_assert on the concept) — fails now: Session and Field_member do not exist
- test: check_test — an int64 member outside its field's limits is invalid naming the member (Session.shots = 10001); an optional<double> holding 1.5 outside [0, 1] is invalid (score); an empty optional is accepted — fails now: check<T> checks double members only and Session does not exist
</red>

### Implementation
```cpp
// src/core/include/zerox/core/utc_time.hpp
namespace zerox::core {
// An instant, UTC, to the microsecond: what a record stores for "when".
using Utc_time = std::chrono::sys_time<std::chrono::microseconds>;
}

// src/core/include/zerox/core/field_type.hpp
namespace zerox::core {
enum class Storage { integer, real, text };
// The stored form of a member: SQLite's own (NULL, INTEGER, REAL, TEXT).
using Value = std::variant<std::monostate, std::int64_t, double, std::string>;

template <class M> struct Field_type;                     // primary: undefined
template <> struct Field_type<Id>;                         // integer, value.value
template <> struct Field_type<std::int64_t>;
template <> struct Field_type<bool>;                       // 0/1; any other stored integer → invalid
template <> struct Field_type<double>;
template <> struct Field_type<std::string>;
template <class E> requires std::is_enum_v<E> struct Field_type<E>;   // declared name, magic_enum
template <> struct Field_type<Utc_time>;                   // micros since epoch; JSON via date::parse("%FT%TZ")
template <class M> struct Field_type<std::optional<M>>;    // M's storage, nullable, monostate ⇄ nullopt
// Each specialization:
//   static constexpr Storage storage; static constexpr bool nullable;
//   static Value stored(const M&);
//   static std::expected<M, Error> from_stored(std::string_view field, const Value&);
//   static std::expected<Value, Error> from_json(std::string_view field, const nlohmann::json&);
template <class M> concept Field_member = requires { Field_type<M>::storage; Field_type<M>::nullable; };

// The SQL comparison of two stored values for one operator (equal … greater_or_equal); a monostate on either side
// is false, except equal/not_equal against a monostate condition value, which mean IS NULL / IS NOT NULL.
[[nodiscard]] bool compare_stored(const Value& column, Operator op, const Value& condition);
// Ascending order of two stored values: NULL first, then by storage (numbers numerically, text by bytes); -1, 0, 1.
[[nodiscard]] int order_stored(const Value& left, const Value& right);
}
```
- `Operator` moves with `Value` into field_type.hpp (load_options.hpp includes it), so compare_stored can name it.
- describe.hpp: `Described<T>` also requires every member type of T to satisfy `Field_member` (a fold over
  `boost::pfr::tuple_element_t<I, T>`), and the first member to be `Id`.
- check.hpp: `check_one` checks a `double` or `std::int64_t` member, and the value inside an `std::optional` of them,
  against the field's limits (`static_cast<double>` for the integer); the message stays `"<value> outside [min, max]"`.
- An ISO string is parsed with `std::istringstream` + `date::parse("%FT%TZ", time)`; the stream must be consumed whole
  (`stream >> std::ws` then `stream.eof()`), else invalid.
- Session, its Describe (fields with the limits of the mission), its standard() (id 0, player 1, shots 0,
  finished false, started = the epoch, every optional empty) and its Schema live with the other samples;
  `sample_builders.hpp` gets `a_session()`.

If a test or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] `grep -n "using Value" externals/zerox.cpp.core/src/core/include/zerox/core/*.hpp` finds it only in field_type.hpp
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^(field_type_test|check_test)\.')` → all pass
- [ ] Regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure)` → all pass
</success>
</block>

<block id="02-query-on-the-table">
## TDDAB-2: Read the Query's Values and Filter in Memory Through the Field Type Table

<intro>
Precondition: 01 (`Field_type`, `Value` as stored forms, `compare_stored`, `order_stored`, Session). Today
load_options.hpp parses a condition's value with `detail::parse_value<Member>` (Id, double, string, enum only),
validates it with `detail::value_matches_member`, filters with `detail::matches_member` and sorts with
`detail::compare_members`, each its own list of types. `Condition.value` is a `Value`. The fake
`zerox::testing::Memory_repository<T>` (tests/support/include/zerox/testing/fakes.hpp) answers a query with
`core::apply<T>`.
Files: src/core/include/zerox/core/load_options.hpp, tests/unit/core/load_options_test.cpp.
Focused run: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^load_options_test\.')`
</intro>

<red>
- test: load_options_test — parse_load_options<Session> reads `["finished","=",true]`, `["shots",">=",3]`, `["started","<","2026-12-21T00:00:00Z"]` into conditions whose values are the stored forms (1, 3, micros) — fails now: parse_value does not know bool, int64_t, Utc_time
- test: load_options_test — `["ended","=",null]` and `["ended","<>",null]` parse; `["ended","<",null]` and `["shots","=",null]` are invalid naming the member — fails now: null is not a value today
- test: load_options_test — a text operator on `note` (optional<string>) parses; on `shots` it is invalid — fails now: Session does not parse
- test: load_options_test — apply<Session> keeps the rows with ended IS NULL for `["ended","=",null]` and the others for `<>`; a row with an empty score is in neither `["score",">",0.5]` nor `["score","<=",0.5]` nor `["score","<>",0.5]` — fails now: apply cannot read the new members
- test: load_options_test — apply<Session> sorted by `ended` ascending puts the empty ones first, descending last, ties by id — fails now: compare_members does not know optional
- test: load_options_test — sorting and filtering by `finished` and `started` order and select as integers — fails now: apply cannot read bool or Utc_time
</red>

### Implementation
- `detail::parse_value<Member>` → `Field_type<Member>::from_json(field, json)`; a `null` is accepted only when
  `Field_type<Member>::nullable` and the operator is equal or not_equal (else invalid "null only with = or <> on an
  optional member").
- `detail::value_matches_member<Member>`: the value is `std::monostate` (and the member nullable) or holds the
  alternative of `Field_type<Member>::storage` (integer → int64_t, real → double, text → std::string; an enum's text
  must still be a declared name).
- A text operator needs `storage == Storage::text` on a member that is not an enum.
- `detail::matches_member`: `compare_stored(Field_type<M>::stored(member), op, condition.value)` for the six
  comparisons; the text operators compare the stored strings as today and are false on a NULL.
- `detail::compare_members`: `order_stored(stored(left), stored(right))`.
- The old per-type chains (parse_value's, value_matches_member's, matches_member's, compare_members's) go: the
  table answers.

If a test or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] `grep -n "is_same_v<Member, double>\|is_same_v<Member, Id>" externals/zerox.cpp.core/src/core/include/zerox/core/load_options.hpp` finds nothing
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^load_options_test\.')` → all pass
- [ ] Regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure)` → all pass
</success>
</block>

<block id="03-store-on-the-table">
## TDDAB-3: Store, Read and Query Every Field Type in SQLite Through the Table

<intro>
Precondition: 01, 02. Today src/db/include/zerox/db/sqlite_repository.hpp declares each column with
`detail::column_type<M>()`, `NOT NULL` for every member but the id, binds with `detail::bind_member`, reads with
`detail::read_member`, binds a query's values in `bind_values` (Id, double, string), writes a condition as
`"<col>" <op> ?` in `condition_sql`, and `check_columns` expects `notnull == (index != 0)`. Foreign keys come from
`Schema<T>`. The contract tests (tests/integration/db/repository_contract_test.cpp) run the same typed tests on
`Memory_repository` and `Sqlite_repository`.
Files: src/db/include/zerox/db/sqlite_repository.hpp, tests/integration/db/sqlite_repository_test.cpp,
tests/integration/db/sqlite_load_test.cpp, tests/integration/db/sqlite_schema_test.cpp,
tests/integration/db/repository_contract_test.cpp.
Focused run: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^(sqlite_repository_test|sqlite_load_test|sqlite_schema_test|repository_contract_test)\.')`
</intro>

<red>
- test: sqlite_repository_test — a Session with every member set saves and loads back equal (shots, finished, started to the microsecond, ended, score, note, tip); one with every optional empty loads back with them empty — fails now: column_type has no int64_t, bool, Utc_time or optional
- test: sqlite_schema_test — the Session table's columns are INTEGER/REAL/TEXT as the table says, NOT NULL exactly on the non-optional members, and a table whose `ended` column is NOT NULL is refused naming the table — fails now: every column but the id is NOT NULL
- test: sqlite_schema_test — a Session with an empty cue saves (no parent), one with a cue id that does not exist is invalid naming "cue" — fails now: Session cannot be stored
- test: sqlite_load_test — `["ended","=",null]`, `["ended","<>",null]`, `["finished","=",true]`, `["started",">=","2026-12-21T00:00:00Z"]` and `["note","contains","x"]` select the same rows as the fixture expects; sorting by `ended` ascending puts NULLs first — fails now: bind_values and condition_sql know neither NULL nor the new types
- test: repository_contract_test — typed on both repositories: the same Session rows and the same queries (each of the line above, and `["score","<>",0.5]` with an empty score) return the same ids in the same order from Memory_repository and Sqlite_repository — fails now: Session cannot be stored
- test: sqlite_repository_test — a row read back whose bool column holds 2 or whose enum text is unknown is a storage error naming the column (the existing Unreadable_column path) — fails now: read_member does not read bool
</red>

### Implementation
- `detail::column_type<M>()` → from `Field_type<M>::storage` (INTEGER, REAL, TEXT); `column_definition` adds
  `NOT NULL` when `!Field_type<M>::nullable` (the id stays the primary key); `check_columns` expects
  `not_null == (index != 0 && !nullable_at(index))` with `nullable_at` from the table.
- `bind_member`: `bind_stored(statement, parameter, Field_type<M>::stored(value))` — one function binding a `Value`
  (monostate → `bind(parameter)` NULL, int64 → `bind(parameter, int64)`, double, text without copy). `bind_values`
  uses the same `bind_stored`.
- `read_member`: the column → a `Value` by `Field_type<M>::storage` (`column.isNull()` → monostate) →
  `Field_type<M>::from_stored`; a refusal throws `Unreadable_column(name, detail)` as today.
- `condition_sql`: a `std::monostate` value with equal → `"<col>" IS NULL`, with not_equal → `"<col>" IS NOT NULL`,
  no parameter; every other case as today. SQLite itself already gives NULL-first ascending order and false for a
  comparison with NULL — the same rules `compare_stored` / `order_stored` implement for apply.
- The old per-type chains in the repository (column_type's, bind_member's, read_member's, bind_values') go.

If a test or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] `grep -n "is_same_v<M, double>\|is_same_v<M, zerox::core::Id>" externals/zerox.cpp.core/src/db/include/zerox/db/sqlite_repository.hpp` finds nothing
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^(sqlite_repository_test|sqlite_load_test|sqlite_schema_test|repository_contract_test)\.')` → all pass
- [ ] Regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure)` → all pass
</success>
</block>

<block id="04-c-door-for-every-type">
## TDDAB-4: Convert Every Field Type Between a Record and Its C Row

<intro>
Precondition: 01 (Utc_time, Session). Today src/facade/include/zerox/facade/c_convert.hpp converts with
`detail::to_c_member<M, C>` / `from_c_member<M, C>` for Id, double, std::string (concept `C_name`) and enums
(`enum_names_match`); `to_c<Record, C_row>` / `from_c<Record, C_row>` walk the members by PFR after
`shape_matches<Record, C_row>()`. The library has no test of c_convert yet (tests/unit/facade has area_states_test).
Files: src/facade/include/zerox/facade/c_convert.hpp, tests/unit/facade/c_convert_test.cpp (new),
tests/unit/facade/CMakeLists.txt.
Focused run: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^c_convert_test\.')`
</intro>

<red>
- test: c_convert_test — a Session converts to a C row (a struct declared in the test with C members of the mission's table: int64_t, bool, int64_t micros, `{bool has_value; …}` structs, a char-text name struct, a C enum) and back equal, every optional set — fails now: to_c_member knows neither int64_t, bool, Utc_time nor optional
- test: c_convert_test — every optional empty converts to has_value false and back to nullopt, whatever the C value holds — fails now: no C_optional mapping
- test: c_convert_test — a C optional name without its terminator, and a C optional enum holding a value outside the set, are invalid naming the member — fails now: no C_optional mapping
- test: c_convert_test — Utc_time 2026-12-21T10:30:00.123456Z is the C int64 1797849000123456 — fails now: Utc_time has no C mapping
</red>

### Implementation
```cpp
// src/facade/include/zerox/facade/c_convert.hpp
template <class C>
concept C_optional = requires(C c) { { c.has_value } -> std::convertible_to<bool>; c.value; };
// to_c_member / from_c_member gain: std::int64_t ⇄ int64_t, bool ⇄ bool, zerox::core::Utc_time ⇄ int64_t
// (time_since_epoch().count()), std::optional<M> ⇄ C_optional (has_value + to_c_member<M>(value) / nullopt when
// !has_value, else from_c_member<M>(field, c.value)).
```
- The mapping stays in c_convert.hpp (the C side is not the store's): one branch per type, as today, the optional
  one recursive on M.

If a test or a criterion fails, the cause is found with Protocol D — `/Users/mail0ics.it/.claude/plugins/cache/ai-agent/dev/2.32.19/commands/mind-sets/debug-protocol.md`, read in full — before any change.

<success>
- [ ] Linux: `(cd externals/zerox.cpp.core && tools/linux/run.sh sh -c 'cmake --preset debug && cmake --build --preset debug && ctest --preset all --stop-on-failure && cmake --preset asan && cmake --build --preset asan && ctest --preset asan --stop-on-failure')` → exit 0, every test passes twice
- [ ] Gate: `(cd externals/zerox.cpp.core && cmake --preset debug && cmake --build --preset debug)` · `(cd externals/zerox.cpp.core && ast-grep scan --globs '!externals/**')` → exit 0
- [ ] Block tests: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure -R '^c_convert_test\.')` → all pass
- [ ] Regression: `(cd externals/zerox.cpp.core && cmake --build --preset debug && ctest --preset all --stop-on-failure)` → all pass
</success>
</block>

## Execution Order
01-field-type-table        → no dependencies
02-query-on-the-table      → depends on 01
03-store-on-the-table      → depends on 01, 02
04-c-door-for-every-type   → depends on 01
