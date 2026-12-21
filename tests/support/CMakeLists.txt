# The library's test fixtures: the fakes and the sample records every layer's tests are built on.
add_library(zerox_testing INTERFACE)
add_library(zerox::testing ALIAS zerox_testing)
target_include_directories(zerox_testing INTERFACE include)
target_link_libraries(zerox_testing INTERFACE zerox::core Boost::process)