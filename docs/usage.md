# Using zerox.cpp.core

The pieces in the order an app meets them. Every function that can fail returns
`std::expected<…, zerox::core::Error>`; the examples leave the checks out where they would hide the point.

## 1. Describe a record — `zerox::core`

```cpp
// my/core/cue.hpp
#include <zerox/core/describe.hpp>
#include <zerox/core/id.hpp>

namespace my {
enum class Tip { soft, medium, hard };

struct Cue {
    zerox::core::Id id;
    zerox::core::Id player;     // references a Player
    std::string name;
    double mass = 0.54;
    Tip tip = Tip::medium;
};
}  // namespace my

template <>
struct zerox::core::Describe<my::Cue> {
    static constexpr std::string_view table = "Cue";
    static constexpr std::array fields{
        zerox::core::Field{"Identifier"},
        zerox::core::Field{"Owner"},
        zerox::core::Field{"Name"},
        zerox::core::Field{"Mass", zerox::core::Unit::kilogram, 0.45, 0.65, "WPA rules"},
        zerox::core::Field{"Tip"},
    };
    static my::Cue standard();
};
```

The first member is the id (0 means "not saved yet"). Member types: `Id`, `std::int64_t`, `bool`, `double`,
`std::string`, an enum, `zerox::core::Utc_time`, a `std::chrono::duration`, `zerox::core::Bytes`, and `std::optional`
of any of them (docs/architecture.md, "A record").
`zerox::core::check(row)` refuses a `double` that is NaN or outside its field's limits, naming the member.

## 2. Declare its integrity — `zerox::db::Schema<T>`

```cpp
// my/db/schemas.hpp — the one header that holds the app's schemas
#include <zerox/db/schema.hpp>

template <>
struct zerox::db::Schema<my::Cue> {
    static constexpr std::array foreign_keys{zerox::db::Foreign_key{"player", "Player"}};
    static constexpr std::array<std::string_view, 2> by_player_mass{"player", "mass"};
    static constexpr std::array<zerox::db::Unique_index, 0> unique_indexes{};
    static constexpr std::array indexes{zerox::db::Index{by_player_mass}};
};
```

Include this header before `zerox/db/sqlite_repository.hpp` and `zerox/db/seeder.hpp`, from one header of the app
that every file instantiating them uses: a specialization seen by one translation unit and not by another is an
ODR violation.

## 3. Open the database and its repositories — `zerox::db`

```cpp
auto db = zerox::db::Sqlite_db::open(settings.db.path);            // WAL, one serialized connection
auto players = zerox::db::Sqlite_repository<my::Player>::create(*db);
auto cues = zerox::db::Sqlite_repository<my::Cue>::create(*db);   // a parent's table before its child's
```

`create` makes the table when it is missing, and refuses a table whose columns, foreign keys or indexes differ from
the record and its schema.

## 4. Change records through the service — `zerox::domain`

```cpp
class Cue_rule : public zerox::core::IRule<my::Cue> {   // the business rule of the type, if it has one
public:
    std::expected<void, zerox::core::Error> check(const my::Cue& cue) override;
};

auto changes = std::make_shared<zerox::domain::Change_hub>();
zerox::domain::Record_service<my::Cue> cue_service(*cues, *db, changes, std::make_shared<Cue_rule>());

auto subscription = changes->subscribe([](const zerox::core::Change& change) {
    // change.table == "Cue", change.id: after the commit, outside the lock
});
auto id = cue_service.save(my::Cue{{}, player_id, "Break", 0.55, my::Tip::hard});
auto removed = cue_service.remove(*id);
changes->unsubscribe(subscription);
```

A type without a rule gets `std::make_shared<zerox::core::No_rule<T>>()`. Several saves in one commit:
`db->run([&] { … return std::expected<void, Error>{}; })` — the services' runs inside it become savepoints.

## 5. Read — `Load_options`

```cpp
auto query = zerox::core::parse_load_options<my::Cue>(R"({
    "filter": [["player", "=", 1], "and", ["mass", ">=", 0.5]],
    "sort": [{"selector": "mass", "desc": true}],
    "skip": 0, "take": 50, "requireTotalCount": true
})");
auto page = cue_service.load(*query);      // page->rows, page->total
auto one = cue_service.load(zerox::core::Id{7});   // std::optional<Cue>
```

Operators: `=`, `<>`, `<`, `<=`, `>`, `>=`, `contains`, `startswith`, `endswith` (the last three on text only);
`["!", […]]` negates a group. An unknown member or operator is `invalid`. A read returns at most 1000 rows
(`zerox::core::max_page_size`); a `take` above it is refused.

## 6. The first rows of a new database

```cpp
zerox::core::Seed_rows<my::Player, my::Cue> first{{
    std::vector<my::Player>{{zerox::core::Id{1}, "Me", 0.5}},
    std::vector<my::Cue>{{zerox::core::Id{1}, zerox::core::Id{1}, "House", 0.54, my::Tip::medium}},
}};
zerox::db::Seeder<my::Player, my::Cue> seeder(*db, *players, *cues);
auto seeded = seeder.seed_new_db(first);   // once in the database's life
```

## 7. Settings

```cpp
#include <zerox/app/bootstrap.hpp>

constexpr std::string_view app_name = "my_app";
std::vector<std::string> own{"--my_app:log:level=debug"};          // the arguments the host passes
auto settings = zerox::app::read_settings(app_name, own);          // settings->db.path, settings->log
```

Layers, weakest first: defaults (`<data dir>/<process>.db`, `<data dir>/<process>-log.jsonl`, level `info`) < the
file `<process>-settings.json` next to the executable (`{"db": {"path": "…"}, "log": {"level": "warn"}}`) <
environment `MY_APP_DB__PATH` < arguments `--my_app:db:path=…`. Tests build `zerox::core::Settings_sources` by
hand and call `zerox::core::parse_settings`.

An app's own sections: its shape holds `db`, `log` and its sections; every member is a field type.

```cpp
struct Sync_settings { std::string server = "localhost"; std::int64_t port = 8080; std::chrono::milliseconds timeout{250}; };
struct My_settings { zerox::core::Db_settings db; zerox::core::Log_settings log; Sync_settings sync; };
auto mine = zerox::app::read_settings<My_settings>(app_name, own);  // {"sync": {"port": 9000}}, MY_APP_SYNC__PORT=9000, --my_app:sync:port=9000
```

## 8. The log

```cpp
auto log = zerox::app::open_json_log(settings->log);   // log.console = true: the same lines also on standard error
zerox::app::log_event(**log, spdlog::level::info, "app_opened", {{"version", "1.0.0"}});
// {"level":"info","event":"app_opened","version":"1.0.0"}
```

## 9. Jobs

```cpp
#include <boost/asio.hpp>
#include <zerox/app/job_runner.hpp>

boost::asio::thread_pool pool(4);
zerox::app::Job_runner jobs(pool.get_executor());
std::stop_source cancel;
jobs.start<double>(cancel.get_token(),
    [](std::stop_token stop) -> std::expected<double, zerox::core::Error> {
        // check stop between steps; stopped → Error{cancelled, "", "cancelled"}
        return 42.0;
    },
    [](std::expected<double, zerox::core::Error> result) { /* on a pool thread */ });
cancel.request_stop();   // or jobs.stop_all() before the pool is joined
```

## 10. Time

Receive a `std::shared_ptr<zerox::core::IClock>`; the composition passes `std::make_shared<zerox::app::System_clock>()`,
a test `zerox::testing::Manual_clock` and moves it with `advance(…)`.

## 11. A C door

```cpp
// the C header of the app
typedef struct my_name { char text[64]; } my_name;
typedef struct my_cue { int64_t id; int64_t player; my_name name; double mass; my_tip tip; } my_cue;

// its implementation, C++
#include <zerox/facade/c_convert.hpp>
#include <zerox/facade/refusal.hpp>

my_cue row = zerox::facade::to_c<my::Cue, my_cue>(cue);
auto back = zerox::facade::from_c<my::Cue, my_cue>(row);   // a name without its terminator is invalid
if (!back) { zerox::facade::record_refusal(back.error()); return MY_INVALID; }
const char* my_last_error(void) { return zerox::facade::this_thread_refusal().last_error; }
```

The C struct has the record's members in the same order. `zerox::facade::Area_states` gives each area of the door
its state per app handle (`areas.of<Db_area>([&] { return std::make_unique<Db_area>(…); })`).

A job through the door:

```cpp
// the C header: typedef struct my_cancel my_cancel; typedef void (*my_progress)(void* context, double percent);
#include <zerox/facade/job_door.hpp>
struct my_cancel : zerox::facade::Cancel {};
my_cancel* my_cancel_new(void) { return zerox::facade::new_cancel<my_cancel>(); }
void my_cancel_request(my_cancel* cancel) { zerox::facade::request(cancel); }
int my_cancel_requested(const my_cancel* cancel) { return zerox::facade::requested(cancel) ? 1 : 0; }
void my_cancel_free(my_cancel* cancel) { zerox::facade::free_cancel(cancel); }
// a job function: zerox::facade::token_of(cancel) and zerox::facade::progress_of(progress, context) to the service
```

## 12. Tests of an app

Link `zerox::testing`: `Temp_dir` (a folder removed at the end of the test), `Manual_clock`, the in-memory
`Memory_repository<T>` and `Memory_transactions` (same nesting and after-commit behaviour as `Sqlite_db`), and
`open_db` for a SQLite file in a test folder. Register test files with `zerox_unit_test` and
`zerox_integration_test`.
