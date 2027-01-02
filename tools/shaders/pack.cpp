// Turns the shaders of the HD view into SPIR-V while the game is built.
// usage: hd_shader_pack <glslangValidator> <work folder> <output header>
#define SDL_MAIN_HANDLED
#include "gpu3d.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <regex>
#include <set>

namespace {
struct Slots {
    std::map<std::string, int> at;
    int next = 0;
    int of(const std::string& name, int size) {
        auto [it, fresh] = at.try_emplace(name, next);
        if (fresh) next += size;
        return it->second;
    }
};

// Both halves of a program must agree on where a value lives, so slots go by name.
std::string number(const std::string& source, Slots& uniforms, Slots& passed, bool vertex) {
    const std::string text = std::regex_replace(source, std::regex("//[^\n]*"), "");
    static const std::regex declaration(R"((flat )?\b(uniform|in|out) (\w+) ([^;(){}]+);)");
    std::string result;
    std::size_t from = 0;
    for (std::sregex_iterator m(text.begin(), text.end(), declaration), end; m != end; ++m) {
        result.append(text, from, std::size_t(m->position()) - from);
        from = std::size_t(m->position() + m->length());
        const std::string kind = (*m)[2], type = (*m)[3];
        std::string names = (*m)[4];
        static const std::regex one(R"((\w+)\s*(\[(\d+)\])?)");
        for (std::sregex_iterator n(names.begin(), names.end(), one); n != end; ++n) {
            const std::string name = (*n)[1];
            int slot = 0;  // the only output of a fragment shader
            if (kind == "uniform") slot = uniforms.of(name, (*n)[3].matched ? std::stoi((*n)[3]) : 1);
            else if (vertex || kind == "in") slot = passed.of(name, 1);
            std::string places = "location=" + std::to_string(slot);
            if (type.find("sampler") != std::string::npos) {
                const int unit = gpu3d::unit(name);
                if (unit < 0) std::exit((std::fprintf(stderr, "no texture unit for %s\n", name.c_str()), 1));
                places += ",binding=" + std::to_string(unit);
            }
            result += "layout(" + places + ") " + std::string((*m)[1]) + kind + " " + type + " " + std::string((*n)[0]) + "; ";
        }
    }
    result.append(text, from);
    const std::string old = "#version 330 core";
    return "#version 450 core" + result.substr(result.find(old) + old.size());
}

// The names stay in: NVIDIA matches a value used by both halves by name as well as by slot.
std::vector<std::uint32_t> compile(const std::string& tool, const std::filesystem::path& file, const std::string& text) {
    std::ofstream(file) << text;
    auto binary = file;
    binary += ".spv";
    std::filesystem::remove(binary);
    std::string command = "\"" + tool + "\" -G --quiet -o \"" + binary.string() + "\" \"" + file.string() + "\"";
#ifdef _WIN32
    command = "\"" + command + "\"";
#endif
    if (std::system(command.c_str())) std::exit((std::fprintf(stderr, "cannot compile %s\n", file.string().c_str()), 1));
    std::ifstream in(binary, std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>(in), {}};
    std::vector<std::uint32_t> words(bytes.size() / 4);
    std::copy_n(bytes.data(), words.size() * 4, reinterpret_cast<char*>(words.data()));
    return words;
}

// The slots the compiler kept: OpDecorate <id> Location <n> of the uniforms.
void kept(const std::vector<std::uint32_t>& code, std::set<int>& slots) {
    std::set<std::uint32_t> uniform;
    for (int pass = 0; pass < 2; ++pass)
        for (std::size_t i = 5; i < code.size() && code[i] >> 16; i += code[i] >> 16) {
            const auto op = code[i] & 0xffff;
            if (!pass && op == 59 && code[i + 3] == 0) uniform.insert(code[i + 2]);  // OpVariable, UniformConstant
            if (pass && op == 71 && code[i + 2] == 30 && uniform.count(code[i + 1])) slots.insert(int(code[i + 3]));
        }
}

void write(std::ostream& out, const std::string& name, const std::vector<std::uint32_t>& code) {
    out << "inline constexpr std::uint32_t " << name << "[]={" << std::hex;
    for (std::size_t i = 0; i < code.size(); ++i) out << (i % 16 ? "" : "\n") << "0x" << code[i] << ",";
    out << std::dec << "\n};\n";
}
}

int main(int argc, char** argv) {
    if (argc != 4) return 2;
    const std::filesystem::path work = argv[2];
    std::filesystem::create_directories(work);
    std::ostringstream out;
    out << "// Made by tools/shaders/pack.cpp. Do not edit.\n";
    std::string table;
    for (const auto& source : gpu3d::sources()) {
        Slots uniforms, passed;
        const std::string name = source.name;
        const auto vertex = compile(argv[1], work / (name + ".vert"), number(source.vertex, uniforms, passed, true));
        const auto fragment = compile(argv[1], work / (name + ".frag"), number(source.fragment, uniforms, passed, false));
        std::set<int> slots;
        kept(vertex, slots);
        kept(fragment, slots);
        write(out, name + "Vertex", vertex);
        write(out, name + "Fragment", fragment);
        out << "inline constexpr Place " << name << "Places[]={";
        for (const auto& [uniform, slot] : uniforms.at) if (slots.count(slot)) out << "{\"" << uniform << "\"," << slot << "},";
        out << "};\n";
        table += "{\"" + name + "\"," + name + "Vertex," + name + "Fragment," + name + "Places},\n";
    }
    out << "inline constexpr Pack packs[]={\n" << table << "};\n";
    std::ofstream(argv[3]) << out.str();
}
