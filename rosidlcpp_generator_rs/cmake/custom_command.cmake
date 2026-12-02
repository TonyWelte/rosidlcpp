add_custom_command(
  OUTPUT ${_generated_common_rs_files}
  COMMAND "${rosidlcpp_generator_rs_BIN}"
    --generator-arguments-file "${generator_arguments_file}"
  DEPENDS ${target_dependencies} "${generator_arguments_file}"
  COMMENT "Generating Rust code for ROS interfaces"
  VERBATIM)

if(NOT TARGET ${rosidl_generate_interfaces_TARGET}${_target_suffix})
  add_custom_target(${rosidl_generate_interfaces_TARGET}${_target_suffix} ALL
    DEPENDS ${_generated_common_rs_files})
endif()
