cmake_minimum_required(VERSION 3.20)
project(rosidlcpp_generator_rs)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()
set(CMAKE_CXX_STANDARD 23)

find_package(ament_cmake REQUIRED)
find_package(nlohmann_json REQUIRED)
find_package(fmt REQUIRED)
find_package(rosidlcpp_parser REQUIRED)
find_package(rosidlcpp_generator_core REQUIRED)

add_executable(rosidlcpp_generator_rs src/rosidlcpp_generator_rs.cpp)
target_link_libraries(rosidlcpp_generator_rs PRIVATE
  fmt::fmt nlohmann_json::nlohmann_json
  rosidlcpp_parser::rosidlcpp_parser
  rosidlcpp_generator_core::rosidlcpp_generator_core)

if(BUILD_TESTING)
  add_test(NAME rosidlcpp_generator_rs_integration
    COMMAND ${CMAKE_COMMAND}
      "-DGENERATOR=$<TARGET_FILE:rosidlcpp_generator_rs>"
      "-DTEST_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/test"
      "-DTEST_BINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}/test"
      "-DTEMPLATE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/resource"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/test/generate.cmake")
endif()

ament_index_register_resource("rosidl_generator_packages")
ament_package(CONFIG_EXTRAS
  "cmake/register_rs.cmake"
  "rosidlcpp_generator_rs-extras.cmake.in")
install(TARGETS rosidlcpp_generator_rs DESTINATION lib/${PROJECT_NAME})
install(DIRECTORY cmake resource DESTINATION share/${PROJECT_NAME})
