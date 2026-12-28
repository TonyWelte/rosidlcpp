// Copyright 2025 Anthony Welte
// Copyright 2016-2017 Esteve Fernandez
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#include <rosidlcpp_parser/rosidlcpp_parser.hpp>

#include <inja/inja.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace {

const std::unordered_set<std::string> keywords = {
    "as", "break", "const", "continue", "crate", "else", "enum", "extern",
    "false", "fn", "for", "if", "impl", "in", "let", "loop", "match", "mod",
    "move", "mut", "pub", "ref", "return", "self", "Self", "static", "struct",
    "super", "trait", "true", "type", "unsafe", "use", "where", "while", "gen",
    "async", "await", "dyn", "abstract", "become", "box", "do", "final", "macro",
    "override", "priv", "typeof", "unsized", "virtual", "yield", "try"};
const std::unordered_map<std::string, std::string> primitives = {
    {"boolean", "bool"}, {"byte", "u8"}, {"octet", "u8"}, {"char", "u8"},
    {"wchar", "u16"}, {"float", "f32"}, {"double", "f64"},
    {"int8", "i8"}, {"uint8", "u8"}, {"int16", "i16"}, {"uint16", "u16"},
    {"int32", "i32"}, {"uint32", "u32"}, {"int64", "i64"}, {"uint64", "u64"}};

std::string rs_name(const std::string& name) {
  return keywords.contains(name) ? name + "_" : name;
}

bool unbounded_string(const json& type) {
  return (type.at("name") == "string" || type.at("name") == "wstring") &&
         !type.contains("maximum_size");
}

bool named(const json& type) {
  return type.contains("namespaces");
}

std::string rs_type(const json& type, const std::string& package, bool current_idiomatic,
                    bool desired_idiomatic) {
  const auto name = type.at("name").get<std::string>();
  if (primitives.contains(name)) return primitives.at(name);
  if (name == "string" || name == "wstring") {
    const auto kind = name == "string" ? "String" : "WString";
    if (type.contains("maximum_size")) {
      return "rosidl_runtime_rs::Bounded" + std::string{kind} + "<" +
             type.at("maximum_size").dump() + ">";
    }
    return current_idiomatic && desired_idiomatic ? "std::string::String" :
           "rosidl_runtime_rs::" + std::string{kind};
  }
  if (name == "array") {
    return "[" + rs_type(type.at("value_type"), package, current_idiomatic, desired_idiomatic) +
           "; " + type.at("size").dump() + "]";
  }
  if (name == "sequence") {
    const bool bounded = type.contains("maximum_size");
    const auto inner = rs_type(type.at("value_type"), package, current_idiomatic,
                               bounded ? false : desired_idiomatic);
    if (bounded) return "rosidl_runtime_rs::BoundedSequence<" + inner + ", " +
                        type.at("maximum_size").dump() + ">";
    return (current_idiomatic && desired_idiomatic ? "Vec<" : "rosidl_runtime_rs::Sequence<") +
           inner + ">";
  }
  if (named(type)) {
    const auto namespaces = type.at("namespaces").get<std::vector<std::string>>();
    if (namespaces.empty()) throw std::runtime_error("Empty type namespace");
    std::string result = namespaces[0] == package ?
        (current_idiomatic ? "super::" : "super::super::") : namespaces[0] + "::";
    for (size_t i = 1; i < namespaces.size(); ++i) result += namespaces[i] + "::";
    if (!desired_idiomatic) result += "rmw::";
    return result + name;
  }
  throw std::runtime_error("Unsupported IDL type: " + type.dump());
}

struct Conversions {
  std::string owned;
  std::string borrowed;
  std::string from;
};

Conversions conversions(const json& type, const std::string& package, const std::string& field) {
  const std::string name = type.at("name");
  const std::string value = "msg." + field;
  if (name == "array" || (name == "sequence" && !type.contains("maximum_size"))) {
    const auto& inner = type.at("value_type");
    const bool array = name == "array";
    if (unbounded_string(inner) || named(inner)) {
      const auto to_owned = unbounded_string(inner) ? "elem.as_str().into()" :
          rs_type(inner, package, true, true) +
              "::into_rmw_message(std::borrow::Cow::Owned(elem)).into_owned()";
      const auto to_borrowed = unbounded_string(inner) ? "elem.as_str().into()" :
          rs_type(inner, package, true, true) +
              "::into_rmw_message(std::borrow::Cow::Borrowed(elem)).into_owned()";
      const auto from = unbounded_string(inner) ? "|elem| elem.to_string()" :
          rs_type(inner, package, true, true) + "::from_rmw_message";
      return {
          value + (array ? ".map(|elem| " + to_owned + ")" :
                              ".into_iter().map(|elem| " + to_owned + ").collect()"),
          value + ".iter().map(|elem| " + to_borrowed +
              (array ? ").collect::<Vec<_>>().try_into().unwrap()" : ").collect()"),
          value + (array ? ".map(" : ".into_iter().map(") + from +
              (array ? ")" : ").collect()")};
    }
    if (array) {
      return {value, value + (primitives.contains(inner.at("name")) ? "" : ".clone()"), value};
    }
    return {value + ".as_slice().into()", value + ".as_slice().into()",
            primitives.contains(inner.at("name")) ? value + ".into()" : value + ".into_iter().collect()"};
  }
  if (unbounded_string(type)) {
    return {value + ".as_str().into()", value + ".as_str().into()", value + ".to_string()"};
  }
  if (named(type)) {
    const auto name_rs = rs_type(type, package, true, true);
    return {name_rs + "::into_rmw_message(std::borrow::Cow::Owned(" + value + ")).into_owned()",
            name_rs + "::into_rmw_message(std::borrow::Cow::Borrowed(&" + value + ")).into_owned()",
            name_rs + "::from_rmw_message(" + value + ")"};
  }
  return {value, value + (primitives.contains(name) ? "" : ".clone()"), value};
}

std::string rust_string_literal(const std::string& value) {
  std::ostringstream result;
  result << '"';
  for (const unsigned char c : value) {
    switch (c) {
      case '\\': result << "\\\\"; break;
      case '"': result << "\\\""; break;
      case '\n': result << "\\n"; break;
      case '\r': result << "\\r"; break;
      case '\t': result << "\\t"; break;
      case '\0': result << "\\0"; break;
      default:
        if (c < 0x20 || c == 0x7f) {
          result << "\\u{" << std::hex << static_cast<unsigned int>(c) << std::dec << "}";
        } else {
          result << static_cast<char>(c);
        }
    }
  }
  result << '"';
  return result.str();
}

json prepare_message(json msg, const std::string& package) {
  msg["rust_name"] = msg.at("type").at("name");
  for (auto& field : msg["members"]) {
    const auto field_name = rs_name(field.at("name").get<std::string>());
    field["rust_name"] = field_name;
    field["idiomatic_type"] = rs_type(field.at("type"), package, true, true);
    field["rmw_type"] = rs_type(field.at("type"), package, false, false);
    field["big_array"] = field.at("type").at("name") == "array" &&
        field.at("type").at("size").get<int>() > 32;
    const auto conv = conversions(field.at("type"), package, field_name);
    field["owned"] = conv.owned;
    field["borrowed"] = conv.borrowed;
    field["from"] = conv.from;
  }
  for (auto& constant : msg["constants"]) {
    const auto& type = constant.at("type");
    const auto name = type.at("name").get<std::string>();
    if (!constant.contains("comments")) constant["comments"] = json::array();
    constant["rust_name"] = rs_name(constant.at("name").get<std::string>());
    constant["rust_type"] = name == "string" || name == "wstring" ? "&'static str" :
        rs_type(type, package, true, true);
    auto value = name == "string" || name == "wstring" ?
        rust_string_literal(constant.at("value").get<std::string>()) : constant.at("value").dump();
    if ((name == "float" || name == "double") && constant.at("value").is_number_integer()) {
      value += ".0";
    }
    constant["rust_value"] = value;
  }
  return msg;
}

struct Namespace {
  std::string kind;
  json messages = json::array();
  json services = json::array();
  json actions = json::array();
};

void add_service(Namespace& group, const json& service, const std::string& package) {
  group.messages.push_back(prepare_message(service.at("request_message"), package));
  group.messages.push_back(prepare_message(service.at("response_message"), package));
  group.services.push_back(service.at("type").at("name"));
}

void write_file(const fs::path& path, const std::string& content) {
  fs::create_directories(path.parent_path());
  std::ifstream input(path, std::ios::binary);
  if (input) {
    std::ostringstream previous;
    previous << input.rdbuf();
    if (input.bad()) throw std::runtime_error("Failed to read " + path.string());
    if (previous.str() == content) {
      fs::last_write_time(path, fs::file_time_type::clock::now());
      return;
    }
  }
  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  output.exceptions(std::ios::failbit | std::ios::badbit);
  output << content;
  output.close();
}

void validate_structures(const json& parsed, const std::string& path) {
  const auto& structures = parsed.at("modules").at(0).at("modules").at(0).at("structures");
  std::set<std::string> names;
  for (const auto& structure : structures) names.insert(structure.at("name").get<std::string>());
  if (structures.size() == 1) return;
  if (structures.size() == 2 || structures.size() == 3) {
    const std::string suffix = structures.size() == 2 ? "_Request" : "_Goal";
    for (const auto& name : names) {
      if (!name.ends_with(suffix)) continue;
      const auto base = name.substr(0, name.size() - suffix.size());
      if (structures.size() == 2 && names.contains(base + "_Response")) return;
      if (structures.size() == 3 && names.contains(base + "_Result") &&
          names.contains(base + "_Feedback")) return;
    }
  }
  throw std::runtime_error("Unsupported IDL structure layout in " + path);
}

void generate(const fs::path& arguments_file) {
  std::ifstream input(arguments_file);
  if (!input) throw std::runtime_error("Cannot open " + arguments_file.string());
  const auto args = json::parse(input);
  const auto package = args.at("package_name").get<std::string>();
  const fs::path root = fs::path(args.at("output_dir").get<std::string>()) / "rust";
  std::map<std::string, Namespace> groups;
  std::set<std::string> dependencies;
  for (const auto& dep : args.value("ros_interface_dependencies", std::vector<std::string>{})) {
    const auto colon = dep.find(':');
    if (colon == std::string::npos) throw std::runtime_error("Invalid dependency: " + dep);
    if (dep.substr(0, colon) != package) dependencies.insert(dep.substr(0, colon));
  }

  for (const auto& item : args.at("idl_tuples")) {
    const auto tuple = item.get<std::string>();
    const auto colon = tuple.rfind(':');
    if (colon == std::string::npos) throw std::runtime_error("Invalid IDL tuple: " + tuple);
    const auto relative = tuple.substr(colon + 1);
    const auto parsed = rosidlcpp_parser::parse_idl_file((fs::path(tuple.substr(0, colon)) / relative).string());
    validate_structures(parsed, tuple);
    const auto model = rosidlcpp_parser::convert_idljson_to_rosjson(parsed, relative);
    const auto namespaces = model.at("type").at("namespaces").get<std::vector<std::string>>();
    if (namespaces.size() != 2 || namespaces[0] != package || keywords.contains(namespaces[1]) ||
        namespaces[1].empty() ||
        !std::all_of(namespaces[1].begin(), namespaces[1].end(),
                     [](unsigned char c) { return std::isalnum(c) || c == '_'; }) ||
        std::isdigit(static_cast<unsigned char>(namespaces[1][0]))) {
      throw std::runtime_error("Invalid Rust namespace in " + tuple);
    }
    auto& group = groups[namespaces[1]];
    const auto kind = !model.at("messages").empty() ? "msg" :
                      !model.at("services").empty() ? "srv" :
                      !model.at("actions").empty() ? "action" : "";
    if (std::string{kind}.empty()) throw std::runtime_error("Unsupported IDL in " + tuple);
    if (!group.kind.empty() && group.kind != kind) {
      throw std::runtime_error("Multiple interface kinds in namespace " + namespaces[1]);
    }
    group.kind = kind;
    for (const auto& message : model.at("messages")) {
      group.messages.push_back(prepare_message(message.at("message"), package));
    }
    for (const auto& service : model.at("services")) add_service(group, service, package);
    for (const auto& action : model.at("actions")) {
      for (const auto* key : {"goal", "result", "feedback", "feedback_message"}) {
        group.messages.push_back(prepare_message(action.at(key), package));
      }
      add_service(group, action.at("send_goal_service"), package);
      add_service(group, action.at("get_result_service"), package);
      group.actions.push_back(action.at("type").at("name"));
    }
  }

  inja::Environment env;
  env.set_trim_blocks(true);
  env.set_lstrip_blocks(true);
  const auto template_dir = fs::path(args.at("template_dir").get<std::string>());
  const auto idiomatic_template = env.parse_template((template_dir / "msg.rs.template").string());
  const auto rmw_template = env.parse_template((template_dir / "rmw.rs.template").string());
  const auto action_template = env.parse_template((template_dir / "action.rs.template").string());
  std::string lib = "#![allow(non_camel_case_types)]\n"
                    "#![allow(clippy::derive_partial_eq_without_eq)]\n"
                    "#![allow(clippy::upper_case_acronyms)]\n\n";
  for (const auto& [name, group] : groups) {
    const json data = {{"package", package}, {"namespace", name}, {"messages", group.messages},
                       {"services", group.services}, {"actions", group.actions}};
    auto idiomatic = env.render(idiomatic_template, data);
    if (!group.actions.empty()) idiomatic += env.render(action_template, data);
    write_file(root / "src" / (name + ".rs"), idiomatic);
    write_file(root / "src" / name / "rmw.rs", env.render(rmw_template, data));
    lib += "#[path = \"" + name + ".rs\"]\nmod " + name + "_idiomatic;\npub mod " + name +
           " {\n    pub use super::" + name + "_idiomatic::*;\n    pub mod rmw;\n}\n\n";
  }
  write_file(root / "src/lib.rs", lib);
  std::string cargo = "[package]\nname = " + json(package).dump() + "\nversion = " +
      args.at("package_version").dump() + "\nedition = \"2021\"\n\n"
      "[dependencies]\nrosidl_runtime_rs = \"0.6\"\n"
      "serde = { version = \"1\", optional = true, features = [\"derive\"] }\n"
      "serde-big-array = { version = \"0.5.1\", optional = true }\n\n# ROS Dependencies\n";
  for (const auto& dependency : dependencies) cargo += dependency + " = \"*\"\n";
  cargo += "\n[features]\nserde = [\"dep:serde\", \"dep:serde-big-array\", \"rosidl_runtime_rs/serde\"";
  for (const auto& dependency : dependencies) cargo += ", \"" + dependency + "/serde\"";
  cargo += "]\n\n[package.metadata.ros-env]\ninclude = true\n";
  write_file(root / "Cargo.toml", cargo);
  write_file(root / "build.rs", "fn main() {}\n");
}

}  // namespace

int main(int argc, char** argv) {
  try {
    if (argc != 3 || std::string{argv[1]} != "--generator-arguments-file") {
      throw std::runtime_error("Usage: rosidlcpp_generator_rs --generator-arguments-file FILE");
    }
    generate(argv[2]);
    return 0;
  } catch (const std::exception& e) {
    std::cerr << "rosidlcpp_generator_rs: " << e.what() << '\n';
    return 1;
  }
}
