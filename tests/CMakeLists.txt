include(GoogleTest)

add_executable(particles_tests
    aligned_memory_test.cpp
    initial_state_test.cpp
    particle_test.cpp
    smoke_test.cpp)
target_link_libraries(particles_tests PRIVATE
    particles::particles
    GTest::gtest_main)
particles_set_warnings(particles_tests)

# Регистрирует каждый TEST() как отдельный тест CTest.
# PRE_TEST: список тестов собирается при запуске ctest, а не при сборке —
# сборка не падает, если .exe по какой-то причине не стартует.
gtest_discover_tests(particles_tests DISCOVERY_MODE PRE_TEST)
