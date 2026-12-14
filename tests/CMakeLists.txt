include(GoogleTest)

add_executable(particles_tests
    memory/aligned_memory_test.cpp
    memory/arena_allocator_test.cpp
    core/initial_state_test.cpp
    engine_test.cpp
    image/image_test.cpp
    image/image_processor_test.cpp
    containers/intrusive_list_test.cpp
    core/particle_test.cpp
    simulation/particle_block_test.cpp
    simulation/particle_pool_test.cpp
    image/particle_renderer_test.cpp
    simulation/particle_handle_hash_test.cpp
    containers/particle_vector_test.cpp
    memory/pool_allocator_test.cpp
    memory/pool_stl_allocator_test.cpp
    simulation/scalar_update_test.cpp
    simulation/simd_update_test.cpp
    educational/smart_ptr_test.cpp
    integration/smoke_test.cpp)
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
add_executable(particles_pool_allocation_probe memory/pool_allocation_probe.cpp)
target_link_libraries(particles_pool_allocation_probe PRIVATE particles::particles)
particles_set_warnings(particles_pool_allocation_probe)
add_test(NAME Memory.NoAllocationsAfterSetup COMMAND particles_pool_allocation_probe)

add_test(NAME Render.ExportSequence COMMAND ${CMAKE_COMMAND}
    -DRENDER_EXECUTABLE=$<TARGET_FILE:particles_render>
    -DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/integration/render_smoke.cmake)
add_test(NAME Render.RejectInvalidArguments COMMAND particles_render --frames invalid)
set_tests_properties(Render.RejectInvalidArguments PROPERTIES WILL_FAIL TRUE)

add_test(NAME CLI.EndToEnd COMMAND ${CMAKE_COMMAND}
    -DCLI=$<TARGET_FILE:particles_cli>
    -DTEST_ROOT=${CMAKE_CURRENT_BINARY_DIR}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/integration/cli_smoke.cmake)
set_tests_properties(CLI.EndToEnd PROPERTIES TIMEOUT 120)
