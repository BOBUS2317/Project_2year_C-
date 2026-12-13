include(GoogleTest)

add_executable(particles_tests
    aligned_memory_test.cpp
    arena_allocator_test.cpp
    initial_state_test.cpp
    engine_test.cpp
    image_test.cpp
    image_processor_test.cpp
    intrusive_list_test.cpp
    particle_test.cpp
    particle_block_test.cpp
    particle_pool_test.cpp
    particle_renderer_test.cpp
    particle_handle_hash_test.cpp
    particle_vector_test.cpp
    pool_allocator_test.cpp
    pool_stl_allocator_test.cpp
    scalar_update_test.cpp
    simd_update_test.cpp
    smart_ptr_test.cpp
    smoke_test.cpp)
target_link_libraries(particles_tests PRIVATE
    particles::particles
    GTest::gtest_main
    Threads::Threads)
particles_set_warnings(particles_tests)

# Регистрирует каждый TEST() как отдельный тест CTest.
# PRE_TEST: список тестов собирается при запуске ctest, а не при сборке —
# сборка не падает, если .exe по какой-то причине не стартует.
gtest_discover_tests(particles_tests DISCOVERY_MODE PRE_TEST PROPERTIES TIMEOUT 60)

# Отдельный процесс с перехватом operator new для проверки отсутствия аллокаций.
add_executable(particles_pool_allocation_probe pool_allocation_probe.cpp)
target_link_libraries(particles_pool_allocation_probe PRIVATE particles::particles)
particles_set_warnings(particles_pool_allocation_probe)
add_test(NAME Memory.NoAllocationsAfterSetup COMMAND particles_pool_allocation_probe)

add_test(NAME Render.ExportSequence COMMAND ${CMAKE_COMMAND}
    -DRENDER_EXECUTABLE=$<TARGET_FILE:particles_render>
    -DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/render_smoke.cmake)
add_test(NAME Render.RejectInvalidArguments COMMAND particles_render --frames invalid)
set_tests_properties(Render.RejectInvalidArguments PROPERTIES WILL_FAIL TRUE)

add_test(NAME CLI.EndToEnd COMMAND ${CMAKE_COMMAND}
    -DCLI=$<TARGET_FILE:particles_cli>
    -DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/cli_smoke.cmake)
set_tests_properties(CLI.EndToEnd PROPERTIES TIMEOUT 120)
