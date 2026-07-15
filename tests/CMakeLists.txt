# Plain assert()-based smoke tests for now, deliberately with zero external
# dependencies. A real test framework (Catch2 or GoogleTest, pulled in via
# FetchContent) lands once the simulation layer has enough surface area to
# justify it -- no point vendoring a test framework to check one loop.
add_executable(test_tick_scheduler test_tick_scheduler.cpp)
target_link_libraries(test_tick_scheduler PRIVATE statecradle_core)
add_test(NAME tick_scheduler COMMAND test_tick_scheduler)
