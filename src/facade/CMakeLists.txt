# The C door's kit: the areas' slots, the per-thread refusal text, the PFR C conversion, the job's
# cancellation handle and progress callback. Header-only.
add_library(zerox_facade INTERFACE)
add_library(zerox::facade ALIAS zerox_facade)
target_include_directories(zerox_facade INTERFACE include)
target_link_libraries(zerox_facade INTERFACE zerox::core Boost::pfr magic_enum::magic_enum)
