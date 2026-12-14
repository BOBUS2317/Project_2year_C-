# Общие демонстрационные сценарии используются CLI и отдельными программами.
add_library(particles_examples STATIC demo/demo.cpp render/render_demo.cpp)
target_include_directories(particles_examples PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/common")
target_link_libraries(particles_examples PUBLIC particles::particles)
particles_set_warnings(particles_examples)

add_executable(particles_cli cli/main.cpp)
add_executable(particles_demo demo/main.cpp)
add_executable(particles_render render/main.cpp)

foreach(app IN ITEMS particles_cli particles_demo particles_render)
    target_link_libraries(${app} PRIVATE particles_examples)
    particles_set_warnings(${app})
    # Сохраняет пути запуска build/<preset>/particles_cli и остальных программ.
    set_target_properties(${app} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
endforeach()
