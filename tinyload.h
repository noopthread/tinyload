// A C++20 single-header library for loading numbers from a .ini config file,
// as well as hot-reloading configs/resources on the fly.
//
// version: v0.7 (2026-12-02)

#pragma once
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

namespace tinyload {

namespace __impl {

namespace fs = std::filesystem;
using sv = std::string_view;
using time = fs::file_time_type;
using cstr = const char *;
using std::vector, std::tuple, std::string, std::make_tuple, std::pair, std::make_pair,
    std::optional, std::nullopt, std::stringstream, std::getline, std::unordered_set,
    std::unordered_map, std::monostate;

template <typename T> class Handler {
  public:
    using Type = T;
    using Loader = T (*)(cstr);
    using Unloader = void (*)(T);

    Handler(Loader _load, Unloader _unload)
        : loaded(false), load(_load), unload(_unload), list({}) {
    }

    void add(cstr path, T *addr) {
        list.push_back(make_tuple(path, addr, time::min()));
    }

    // TODO: error handling
    void poll() {
        for (auto &[path, addr, last] : list) {
            time new_time = fs::last_write_time(path);
            if (new_time == last) continue;
            last = new_time;
            if (!loaded) unload(*addr);
            *addr = load(path.c_str());
        }
        loaded = true;
    }

  private:
    bool loaded;
    Loader load;
    Unloader unload;
    vector<tuple<string, T *, time>> list;
};

class ConfigLoader {
  public:
    optional<string> latest_error{};

    void add(cstr group, cstr name, float *addr) {
        string full_key = string(group) + "." + name;
        variables.insert({full_key, addr});
    }

    bool load_from_stream(stringstream ss) {
        latest_error = nullopt;
        if (top_level_call == "") top_level_call = "parse_from_stream";

        auto result = parse_from_stream(std::move(ss), false);
        if (!result.has_value()) {
            top_level_call = "";
            return false;
        }
        for (auto [key, value] : *result) *variables.at(key) = value;
        return true;
    }

    optional<unordered_map<string, float>>
    parse_from_stream(stringstream ss, bool allow_unrecognized) {
        latest_error = nullopt;
        if (top_level_call == "") top_level_call = "parse_from_stream";

        string line;
        string current_group;
        unordered_set<string> seen_groups;
        unordered_set<string> missing_keys;
        unordered_map<string, float> result;

        for (auto [key, _] : variables) missing_keys.insert(key);

#define bail(message)                           \
    do {                                        \
        latest_error = parse_error(i, message); \
        top_level_call = "";                    \
        return nullopt;                         \
    } while (0)

        for (size_t i = 1; getline(ss, line); i++) {
            stringstream ss(line);
            if (is_end_of_line(ss)) continue;

            if (ss.peek() == '[' && ss.get()) {
                auto group = read(ss, ']');
                if (!group.has_value()) bail("Unable to parse group name");
                if (!is_valid_ident(*group)) bail("Invalid identifier");
                if (!is_end_of_line(ss)) bail("Extra characters after group name");
                if (seen_groups.contains(*group)) bail("Group is already defined");
                seen_groups.insert(*group);
                current_group = *group;
                continue;
            }

            auto key = read(ss, '=');
            if (!key.has_value()) bail("Unable to parse key");
            if (!is_valid_ident(*key)) bail("Invalid identifier");

            auto value = read(ss);
            if (!value.has_value()) bail("Unable to parse value");
            if (!is_end_of_line(ss)) bail("Extra characters after key-value pair");

            auto float_value = parse_float(*value);
            if (!float_value.has_value()) bail("Unable to parse value into float");
            if (current_group.empty()) bail("Expected a group before the first key-value");

            string full_key = current_group + "." + *key;
            if (!allow_unrecognized && !variables.contains(full_key)) bail("Unrecognized variable");
            if (!missing_keys.contains(full_key) && variables.contains(full_key))
                bail("Variable is already defined");
            result.insert({full_key, *float_value});
            missing_keys.erase(full_key);
        }

        for (string key : missing_keys) {
            latest_error = prase_error(string("missing variable: ") + key);
            top_level_call = "";
            return nullopt;
        }

#undef bail

        return result;
    }

    bool load_from_file(fs::path path) {
        latest_error = nullopt;
        top_level_call = "load_from_file";
        current_file = path;

        auto content = read_file(path);
        if (!content.has_value()) {
            current_file = "";
            top_level_call = "";
            return false;
        }
        auto result = load_from_stream(std::move(*content));
        current_file = "";
        top_level_call = "";
        return result;
    }

    optional<unordered_map<string, float>> parse_from_file(fs::path path) {
        latest_error = nullopt;
        top_level_call = "parse_from_file";
        current_file = path;

        auto content = read_file(path);
        if (!content.has_value()) {
            current_file = "";
            top_level_call = "";
            return nullopt;
        }
        auto result = parse_from_stream(std::move(*content), true);
        return result;
    }

  private:
    optional<stringstream> read_file(fs::path path) {
        latest_error = nullopt;
        current_file = path;

        std::ifstream ifs(path);
        if (!ifs.is_open()) {
            std::error_code ec(errno, std::generic_category());
            stringstream ss;
            ss << top_level_call << "\n"
               << "Unable to read" << path << "\n"
               << ec.message();
            latest_error = ss.str();
            current_file = "";
            return nullopt;
        }

        stringstream ss;
        ss << ifs.rdbuf();
        return ss;
    }
    bool is_end_of_line(stringstream &ss) {
        ss >> std::ws;
        return ss.eof() || ss.peek() == ';' || ss.peek() == '#';
    }
    bool is_valid_ident(string ident) {
        for (char c : ident) {
            if (c >= 'a' && c <= 'z') continue;
            if (c >= 'A' && c <= 'Z') continue;
            if (c >= '0' && c <= '9') continue;
            if (c == '_') continue;
            return false;
        }
        if (!ident.empty() && ident[0] >= '0' && ident[0] <= '9') return false;
        return true;
    }
    optional<string> read(stringstream &ss, char delim) {
        string buf;
        if (!getline(ss, buf, delim)) return nullopt;
        return strip(buf);
    }
    optional<string> read(stringstream &ss) {
        string buf;
        if (!getline(ss, buf)) return nullopt;
        return strip(buf);
    }
    optional<float> parse_float(string str) {
        size_t pos = 0;
        float value = std::stof(str, &pos);
        if (pos != str.size()) return nullopt;
        return value;
    }
    optional<string> strip(string str) {
        size_t end1 = str.find_first_of(";#");
        if (end1 != sv::npos) str = str.substr(0, end1);

        auto whitespace = " \t\r";
        size_t start = str.find_first_not_of(whitespace);
        if (start == sv::npos) return nullopt;

        size_t end2 = str.find_last_not_of(whitespace);
        str = str.substr(start, end2 - start + 1);

        if (str.empty()) return nullopt;
        return str;
    }
    string parse_error(size_t line, string message) {
        stringstream ss;
        ss << "at line " << line << "\n" << message;
        return prase_error(ss.str());
    }
    string prase_error(string message) {
        stringstream ss;
        ss << top_level_call << "\n";
        if (current_file != "") ss << "Error while parsing " << current_file.string() << "\n";
        ss << message;
        return ss.str();
    }

    fs::path current_file{};
    string top_level_call{};
    unordered_map<string, float *> variables{};
};

inline optional<string> write_file(fs::path path, string content) {
    std::ofstream ofs(path);
    bool open = ofs.is_open();
    if (open) ofs << content;
    if (ofs.good()) ofs.close();
    if (!open || !ofs.good()) {
        std::error_code ec(errno, std::generic_category());
        stringstream ss;
        ss << "Unable to write" << path << "\n" << ec.message();
        return ss.str();
    }
    return nullopt;
}

inline optional<string> generate_config_header(
    fs::path input_ini,
    fs::path output_header,
    string var_name,
    fs::path target_ini
) {
    ConfigLoader cl{};
    auto result = cl.parse_from_file(input_ini);
    if (!result.has_value()) return *cl.latest_error;

    unordered_map<string, unordered_set<string>> scheme;
    for (auto [key, _] : *result) {
        size_t i = key.find_first_of('.');
        string group = key.substr(0, i);
        string name = key.substr(i + 1, sv::npos);
        scheme[group].insert(name);
    }

    stringstream ss;
    ss << "#pragma once\n";
    ss << "#include \"tinyload.h\"\n\n";
    ss << "struct __" << var_name << "_t {\n";
    ss << "    tinyload::ConfigLoader _loader;\n";
    ss << "    tinyload::Handler<std::monostate> _handler;\n";
    ss << "    std::monostate _init;\n";
    for (auto [group, vars] : scheme) {
        ss << "    struct {\n";
        for (auto name : vars) {
            ss << "        float " << name << ";\n";
        }
        ss << "    } " << group << ";\n";
    }
    ss << "};\n";
    ss << "inline __" << var_name << "_t " << var_name << " = {\n";
    ss << "    ._loader = {},\n";
    ss << "    ._handler = {\n";
    ss << "        [](const char *path) -> std::monostate {\n";
    ss << "            [[maybe_unused]] auto result = " << var_name
       << "._loader.load_from_file(path);\n";
    ss << "            return {};\n";
    ss << "        },\n";
    ss << "        [](std::monostate) {},\n";
    ss << "    },\n";
    ss << "    ._init = ([]() {\n";
    ss << "        " << var_name << "._handler.add(" << target_ini << ", &" << var_name
       << "._init);\n";
    for (auto [group, vars] : scheme) {
        for (auto name : vars) {
            ss << "        " << var_name << "._loader.add(\"" << group << "\", \"" << name
               << "\", &" << var_name << "." << group << "." << name << ");\n";
        }
    }
    ss << "        return std::monostate{};\n";
    ss << "    })(),\n";
    for (auto [group, vars] : scheme) {
        ss << "    ." << group << " = {\n";
        for (auto name : vars) {
            ss << "        ." << name << " = {},\n";
        }
        ss << "    },\n";
    }
    ss << "};\n";

    return write_file(output_header, ss.str());
}

inline optional<string> generate_handler_header(
    fs::path input_dir,
    optional<string> filter_extension,
    fs::path output_header,
    string var_name,
    fs::path target_dir,
    string resource_type,
    string loader,
    string unloader,
    optional<string> additional_header_to_include
) {
    stringstream ss;
    vector<fs::path> files{};

    string filter = filter_extension.has_value() ? string(".") + *filter_extension : "";
    try {
        for (auto entry : fs::directory_iterator(input_dir))
            if (filter.empty() || entry.path().extension() == filter)
                files.push_back(entry.path().filename());
    } catch (fs::filesystem_error e) {
        stringstream ess;
        ess << "Unable to readdir " << input_dir << "\n" << e.what();
        return ess.str();
    }
    std::ranges::sort(files);

    ss << "#pragma once\n";
    ss << "#include \"tinyload.h\"\n";
    if (additional_header_to_include.has_value()) {
        ss << "#include " << *additional_header_to_include << "\n";
    }
    ss << "\n";
    ss << "struct __" << var_name << "_t {\n";
    ss << "    tinyload::Handler<" << resource_type << "> _handler;\n";
    ss << "    std::monostate _init;\n";
    for (fs::path file : files) {
        ss << "    " << resource_type << " " << file.stem().string() << ";\n";
    }
    ss << "};\n";
    ss << "inline __" << var_name << "_t " << var_name << " = {\n";
    ss << "    ._handler = {" << loader << ", " << unloader << "},\n";
    ss << "    ._init = ([]() {\n";
    for (fs::path file : files) {
        ss << "        " << var_name << "._handler.add(" << (target_dir / file) << ", &" << var_name
           << "." << file.stem().string() << ");\n";
    }
    ss << "        return std::monostate{};\n";
    ss << "    })(),\n";
    for (fs::path file : files) {
        ss << "    ." << file.stem().string() << " = {},\n";
    }
    ss << "};\n";

    return write_file(output_header, ss.str());
}

} // namespace __impl

using __impl::Handler, __impl::ConfigLoader, __impl::generate_config_header,
    __impl::generate_handler_header;

} // namespace tinyload

#define TL_DEFINE_HANDLE(handler, var_name, file_path)                 \
    decltype(handler)::Type var_name;                                  \
    [[maybe_unused]] bool __##var_name##__TL_DEFINE_HANDLE__ = ([]() { \
        handler.add(file_path, &var_name);                             \
        return false;                                                  \
    })();

#define TL_DEFINE_VAR(config_loader, group, key, var_name)          \
    float var_name;                                                 \
    [[maybe_unused]] auto __##var_name##__TL_DEFINE_VAR__ = ([]() { \
        config_loader.add(group, key, &var_name);                   \
        return false;                                               \
    })();

#define TL_DEFINE_CONFIG_HANDLER(config_loader, var_name, file_path)           \
    tinyload::Handler<std::monostate> var_name{                                \
        [](const char *path) -> std::monostate {                               \
            [[maybe_unused]] auto result = config_loader.load_from_file(path); \
            return {};                                                         \
        },                                                                     \
        [](std::monostate) {},                                                 \
    };                                                                         \
    TL_DEFINE_HANDLE(var_name, __##var_name##__TL_DEFINE_CONFIG_HANDLER__, file_path);
