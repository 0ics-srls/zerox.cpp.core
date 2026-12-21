§MBEL:5.0

[02-linux]{tasks/02-linux/plan.md, 5 blocks step; Linux+Windows,Boost+PlatformFolders,bundled SQLite,run_program,Docker+CI}
@b01::one-boost✓{dependencies.cmake: one FetchContent Boost 1.93.0 cmake tarball{URL+SHA256 pinned,SYSTEM,EXCLUDE_FROM_ALL},BOOST_INCLUDE_LIBRARIES "pfr;asio;dll;process;nowide"+BOOST_PROCESS_USE_STD_FS+BOOST_DLL_USE_STD_FS; boost_pfr+asio local targets rimossi; zerox_core+zerox_facade→Boost::pfr, zerox_app→Boost::asio; job_runner.hpp+job_runner_test.cpp <boost/asio.hpp>+boost::asio::; README righe app/core, usage.md §9 <boost/asio.hpp>+boost::asio::thread_pool; grep boost_pfr|ASIO_STANDALONE|asio-1-40|<asio.hpp> vuoto; gate build 0+ast-grep 0; ctest all 192✓; regression asan 192✓}

[01-extraction]{tasks/01-extraction/notes.md}
@done::library built and tested alone{0 warnings, unit+integration green, asan green, dev-race green}
@done::version.hpp from project(), aliases zerox::<layer>, C++23 usage requirement, ZEROX_CPP_CORE_TESTS
@done::README, docs/{architecture,usage,testing}.md, CHANGELOG.md, LICENSE (MIT), j-settings.md, Memory Bank, CI
