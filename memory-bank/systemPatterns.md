§MBEL:5.0

@source::src/+cmake/+docs/architecture.md

[LAYERS]{CMake targets, aliases zerox::<layer>}
core{zerox_core: Describe<T>, check<T>, Id, Error, Unit, contracts IRepository<T>|ITransactions|IChanges|IRule<T>|IClock, Load_options, Commit_actions, Seed_rows, settings, job Progress, version.hpp; depends on nothing of the library}
db{zerox_db: Sqlite_db, Sqlite_repository<T>, Schema<T>, Seeder<T...>}→core
domain{zerox_domain: Record_service<T>, Change_hub, Notices<Args...>}→core
app{zerox_app: process_sources, read_settings, Job_runner, json log, System_clock}→domain
facade{zerox_facade INTERFACE: Area_states, refusal per thread, c_convert, job_door (Cancel, progress_of)}→core
testing{zerox_testing INTERFACE: fakes, Temp_dir, Manual_clock, sqlite helpers, sample records}→core
db∥domain{siblings over core: only the app's composition joins them}

[MECHANISMS]
DescriptorBesideTheStruct{Describe<T>+Boost.PFR}→one repository, one service, one C conversion for every record type
IntegrityInTheDb{Schema<T>: FK RESTRICT, unique, indexes}+RulesInTheDomain{IRule<T> inside the run}
OneConnection{Sqlite_db: recursive mutex, locked/run, WAL, savepoints, after_commit outside the lock}
FieldTypesInOnePlace{Field_type<M>: storage, nullable, stored⇄member, JSON; Value=SQLite storage (NULL,INTEGER,REAL,TEXT,BLOB); Id,int64,bool,double,string,enum,Utc_time,duration,Bytes,optional; from_text=JSON form read from text}
ReadsInPages{Load_options DevExtreme shape, max_page_size 1000, values always bound}
SeedOnce{Seeder<T...>+PRAGMA user_version}
SettingsLayers{app's own shape: db+log+its sections of field types (Settings_shape, parse_settings<S>, read_settings<S>); defaults<file<environment<arguments; prefixes from app_name; host passes its arguments; log.console→stderr sink}
TimeInjected{IClock; only System_clock reads std clocks}
JobsOnAsio{Job_runner on boost::asio::any_io_executor: stop_token, Progress, expected result}
ProcessThroughLibraries{Boost.DLL+Boost.Process+PlatformFolders; ¬system headers ¬platform #if}

[RULES]
!NoAppName{nothing of an app in the library}←©User 2026-12-21
!DependencyNeverUp{core includes nothing of other layers}
!ErrorsAreValues{std::expected<…, Error>; exception=misuse or caught at the boundary}
