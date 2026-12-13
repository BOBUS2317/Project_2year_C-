add_executable(particles_bench
    smoke_bench.cpp
    simulation_bench.cpp
    allocator_bench.cpp
    container_bench.cpp)
target_sources(particles_bench PRIVATE image_bench.cpp)
target_link_libraries(particles_bench PRIVATE
    particles::particles
    benchmark::benchmark)
particles_set_warnings(particles_bench)
