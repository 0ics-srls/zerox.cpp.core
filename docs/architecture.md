# Architecture

## The layers

```
            zerox::app      process_sources, read_settings, Job_runner, json log, System_clock
                 │
           zerox::domain    Record_service<T>, Change_hub, Notices<Args...>
                 │
zerox::db        │          Sqlite_db, Sqlite_repository<T>, Schema<T>, Seeder<T...>
     └──── zerox::core ───┘ Describe<T>, check<T>, Id, Error, contracts, Load_options, settings, …
                 │
           zerox::facade    the kit of a C door (header-only)
```

- **core** depends on nothing of the library. It holds the description of a record, the values, the errors and the
  contracts the other layers implement or use.
- **db** implements the storage contracts on SQLite. **domain** uses the contracts and never includes db.
  They are siblings: only the app's composition — the one place that builds the repositories and the services —
  knows both.
- **app** reads the process (its settings, its clock) and runs jobs.
- **facade** is the kit an app's C door is built with; the door itself — its C header, its handle, its names — is
  the app's.

A dependency never points up: core includes nothing of the other layers, and the library includes nothing of the
app that uses it.

## A record

A record is a plain aggregate struct whose first member is `zerox::core::Id id`. Beside it, in its header, the app
specializes `zerox::core::Describe<T>`:

- `table` — the table's name, and the name a change notice carries;
- `fields` — one `Field` per member, in member order: a description, the unit, the limits of a `double`, the
  source of the value;
- `standard()` — the row a new record starts from.

The concept `Described<T>` requires the three, and a field for every member: a member added without its field does
not compile. The members' names come from Boost.PFR, so no name is written twice. Every generic piece — the
repository, the service, the query, the C conversion — works on any `Described` type.

| Member | SQLite column | In a query (JSON) | In a C row |
|---|---|---|---|
| `zerox::core::Id`, `std::int64_t` | INTEGER | an integer | `int64_t` |
| `bool` | INTEGER 0/1 | `true` / `false` | `bool` |
| `double` | REAL | a number | `double` |
| `std::string` | TEXT | a string | a struct with `char text[N]` |
| an enum | TEXT, its declared name | a declared name | the C enum at the same position |
| `zerox::core::Utc_time` (`sys_time<microseconds>`) | INTEGER, microseconds since 1970 UTC | `"YYYY-MM-DDTHH:MM:SS[.ffffff]Z"` | `int64_t` microseconds |
| `std::chrono::duration<Rep, Period>` | INTEGER (integral Rep) or REAL (floating Rep), its count in its own unit | the count | `int64_t` or `double` count |
| `zerox::core::Bytes` (`std::vector<std::byte>`) | BLOB | hex digits, two per byte (`"00FF"`) | `struct { unsigned char data[N]; size_t size; }` |
| `std::optional<M>`, M any of the above | M's, NULL allowed | M's, or `null` | `struct { bool has_value; <M's C type> value; }` |

One place says it: `zerox::core::Field_type<M>` (`zerox/core/field_type.hpp`). The repository, the query and the
check ask it; a member of any other type does not satisfy `Described<T>`. In a query, `["x", "=", null]` is
`IS NULL` and `["x", "<>", null]` `IS NOT NULL`; a NULL compared with a value is false, and NULLs sort first — the
same in SQLite and in `apply<T>`. SQLite's order of classes holds in both: NULL, numbers, text, blobs; two blobs
compare byte by byte, a blob that starts a longer one first. Every type also has a text form (`from_text<M>`), the one
an environment variable or an argument gives: the JSON form read from the text. A `Field`'s limits apply to `double` and `std::int64_t` members, and to an
optional of them that holds a value.

## Integrity: the database and the domain

- **Referential integrity is the database's.** `zerox::db::Schema<T>`, specialized beside the app's schemas,
  declares foreign keys (ON DELETE RESTRICT, with their index), unique indexes and plain indexes. SQLite enforces
  them; a refusal comes back as an `Error` that names the member and the missing or conflicting row. The names in
  a schema are checked at compile time against the record's members.
- **The business rules are the domain's.** An `IRule<T>` runs inside the record service's transaction, after the
  limits are checked and before the write.

All the `Schema<T>` specializations of an app must be visible wherever the repository is instantiated: the app
includes them from one header, before the repository's.

## One connection, transactions, notices

`Sqlite_db` owns one SQLite connection, in WAL mode with `synchronous=NORMAL` and a busy timeout of 5 s. Every use
of it is serialized by a recursive mutex: through `locked(work)` or inside `run(work)`.

- `run(work)` is one operation and one commit. A run inside a run, on the same thread, is a savepoint: its failure
  undoes its own work only.
- `after_commit(action)` queues an action that runs once, after the outermost run commits, outside the lock; a
  rollback drops it.

`Record_service<T>::save` puts them together: `check<T>` (pure, no transaction for an invalid row) → `run` { rule →
save → `after_commit`(publish the change) }. A listener of `Change_hub` therefore hears only committed changes and
may call the database back.

## Reads in pages

`Load_options` is the query of a read in the shape DevExtreme's load options have: a filter of conditions joined by
and/or and nested, sort keys, skip, take, and the total on request. `parse_load_options<T>` builds it from JSON and
accepts only the record's member names and a closed set of operators; the repository turns it into SQL with every
value bound. A read returns at most `max_page_size` (1000) rows: a list is read in pages.

## The first rows of a database

`Seeder<T...>::seed_new_db(rows)` writes an app's first rows (`Seed_rows<T...>`, fixed ids, parents before
children — checked at compile time against the schemas) once in the database's life: in one run, marked by
`PRAGMA user_version`. A database that holds rows but was never marked is refused.

## Settings

An app's settings are its own aggregate of sections: `db` (`Db_settings`) and `log` (`Log_settings`) and any section
of its own, an aggregate whose members are field types and whose defaults are their initializers (the concept
`Settings_shape`; `zerox::core::Settings` is the shape with `db` and `log` only). `parse_settings<S>` and
`read_settings<S>` read any such shape. The layers, weakest first: the defaults
(from the process's name and data folder), the file `<process>-settings.json` next to the executable, the
environment (`<APP>_<SECTION>__<KEY>`), the arguments the host passes (`--<app>:<section>:<key>=<value>`). The
prefixes derive from the app's name. A value that does not parse is refused with the section, the key and the layer
it came from: the file's values are read by each member's JSON form, the variables' and arguments' by its text form.
`log.console` (false by default) writes the log's lines also on standard error. The library never reads the process's argv: the host passes its arguments.

## Time and jobs

No code reads the standard clocks but `zerox::app::System_clock`: every other piece receives an `IClock`, and tests
drive `zerox::testing::Manual_clock`.

`Job_runner` posts a job on an Asio executor (the app's thread pool). A job receives a `std::stop_token` — the
caller's stop requests its stop — reports its `Progress` in percent, and delivers its `std::expected` result to its
`done` callback; an exception becomes an `Error`. `stop_all()` stops every running job.

## Errors

Every expected failure is a value: `std::expected<…, zerox::core::Error>`, with a code of a closed set (`invalid`,
`not_found`, `conflict`, `storage`, `cancelled`), the field it concerns and a detail. An exception is a misuse (a
null dependency in a constructor) or an unexpected failure caught at the boundary that reports it.

## The kit of a C door

An app exposes its domain to other languages (Swift, Kotlin, C#, GDScript) through a C header of its own. The kit
gives what every such door needs:

- `Area_states` — the state each area of the door keeps for one app handle, made at the area's first use;
- `this_thread_refusal()`, `record_refusal(Error)` — the text of the calling thread's last refusal (the errno
  scheme), so a C function returns a status and the caller reads the text;
- `to_c<Record, C_row>` / `from_c` — the conversion between a record and its C struct, member by member through
  PFR: `Id` ⇄ `int64_t`, `double` ⇄ `double`, `std::string` ⇄ a struct with a `char text[N]` member, an enum ⇄
  the C enum at the same position, and every other field type as the table above says;
- `job_door.hpp` — `Cancel`, the body of the app's C cancellation handle (`struct <app>_cancel :
  zerox::facade::Cancel {};`), with `new_cancel`, `request`, `requested`, `free_cancel` and `token_of`; and
  `progress_of(callback, context)`, the job's `Progress` from a C callback `void (*)(void*, double)`.
