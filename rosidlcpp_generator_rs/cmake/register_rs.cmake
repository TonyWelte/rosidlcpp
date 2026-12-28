# Copyright 2025 Anthony Welte
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

macro(rosidlcpp_generator_rs_extras BIN TEMPLATE_DIR)
  if(NOT USE_ROSIDL_GENERATORS)
    find_package(ament_cmake_core REQUIRED)
    find_package(rosidl_generator_rs QUIET)
    if(rosidl_generator_rs_FOUND)
      list(TRANSFORM AMENT_EXTENSIONS_rosidl_generate_idl_interfaces
        REPLACE "rosidl_generator_rs:rosidl_generator_rs_generate_interfaces.cmake"
        "rosidlcpp_generator_rs:rosidlcpp_generator_rs_generate_interfaces.cmake")
      normalize_path(rosidlcpp_generator_rs_BIN "${BIN}")
      normalize_path(rosidlcpp_generator_rs_TEMPLATE_DIR "${TEMPLATE_DIR}")
    endif()
  endif()
endmacro()
