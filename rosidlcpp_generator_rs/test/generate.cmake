file(MAKE_DIRECTORY "${TEST_BINARY_DIR}")
set(args "${TEST_BINARY_DIR}/arguments.json")
set(output "${TEST_BINARY_DIR}/generated")
file(WRITE "${args}" "{
  \"package_name\": \"fixture\",
  \"package_version\": \"1.2.3\",
  \"output_dir\": \"${output}\",
  \"template_dir\": \"${TEMPLATE_DIR}\",
  \"idl_tuples\": [
    \"${TEST_SOURCE_DIR}/idl:msg/Sample.idl\",
    \"${TEST_SOURCE_DIR}/idl:srv/Echo.idl\",
    \"${TEST_SOURCE_DIR}/idl:action/Count.idl\"
  ],
  \"ros_interface_dependencies\": [\"builtin_interfaces:/tmp/dependency.idl\"]
}")
execute_process(COMMAND "${GENERATOR}" --generator-arguments-file "${args}"
  RESULT_VARIABLE status ERROR_VARIABLE error)
if(NOT status EQUAL 0)
  message(FATAL_ERROR "Rust generation failed: ${error}")
endif()

function(require_contains path expected)
  file(READ "${output}/rust/${path}" content)
  string(FIND "${content}" "${expected}" index)
  if(index EQUAL -1)
    message(FATAL_ERROR "${path} does not contain '${expected}'")
  endif()
endfunction()

require_contains("Cargo.toml" "version = \"1.2.3\"")
require_contains("Cargo.toml" "builtin_interfaces = \"*\"")
require_contains("src/lib.rs" "pub mod action")
require_contains("src/msg.rs" "pub type_: u8")
require_contains("src/msg.rs" "pub values: Vec<i32>")
require_contains("src/msg.rs" "serde_big_array::BigArray")
require_contains("src/msg.rs" "pub const WHOLE: f32 = 1.0;")
require_contains("src/msg.rs" "pub const QUOTED: &'static str = \"a\\\"b\";")
require_contains("src/msg/rmw.rs" "pub text: rosidl_runtime_rs::String")
require_contains("src/srv.rs" "impl rosidl_runtime_rs::Service for Echo")
require_contains("src/action.rs" "impl rosidl_runtime_rs::Action for Count")

file(READ "${args}" contents)
string(REPLACE "msg/Sample.idl" "msg/Mixed.idl\", \"${TEST_SOURCE_DIR}/idl:msg/Sample.idl" contents "${contents}")
file(WRITE "${args}" "${contents}")
execute_process(COMMAND "${GENERATOR}" --generator-arguments-file "${args}"
  RESULT_VARIABLE status ERROR_VARIABLE error)
if(status EQUAL 0 OR NOT error MATCHES "Multiple interface kinds in namespace msg")
  message(FATAL_ERROR "Mixed interface kinds were not rejected: ${status} ${error}")
endif()

string(REPLACE "msg/Mixed.idl" "msg/Unsupported.idl" contents "${contents}")
file(WRITE "${args}" "${contents}")
execute_process(COMMAND "${GENERATOR}" --generator-arguments-file "${args}"
  RESULT_VARIABLE status ERROR_VARIABLE error)
if(status EQUAL 0 OR NOT error MATCHES "Unsupported IDL structure layout")
  message(FATAL_ERROR "Unsupported IDL was not rejected: ${status} ${error}")
endif()

string(ASCII 8 backspace)
file(MAKE_DIRECTORY "${TEST_BINARY_DIR}/idl/msg")
file(WRITE "${TEST_BINARY_DIR}/idl/msg/Control.idl"
  "module fixture { module msg { module Control_Constants { const string TEXT = \"a${backspace}b\"; }; struct Control { int32 x; }; }; };")
file(WRITE "${args}" "{
  \"package_name\": \"fixture\",
  \"package_version\": \"1.2.3\",
  \"output_dir\": \"${output}\",
  \"template_dir\": \"${TEMPLATE_DIR}\",
  \"idl_tuples\": [\"${TEST_BINARY_DIR}/idl:msg/Control.idl\"]
}")
execute_process(COMMAND "${GENERATOR}" --generator-arguments-file "${args}"
  RESULT_VARIABLE status ERROR_VARIABLE error)
if(NOT status EQUAL 0)
  message(FATAL_ERROR "Control character generation failed: ${error}")
endif()
require_contains("src/msg.rs" "pub const TEXT: &'static str = \"a\\u{8}b\";")
