// Compiles the HDR shader while the game is built.
// usage: hdr_shader_pack <m3_hdr.hlsl> <output header>
#include <windows.h>
#include <d3dcompiler.h>

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    std::ifstream in(argv[1], std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    std::ofstream out(argv[2]);
    for (const char* stage : {"vs", "ps"}) {
        ID3DBlob *code = nullptr, *errors = nullptr;
        const std::string target = std::string(stage) + "_5_0";
        if (text.empty() || FAILED(D3DCompile(text.data(), text.size(), argv[1], nullptr, nullptr, stage, target.c_str(),
                                              D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors))) {
            std::fprintf(stderr, "%s: %s\n", argv[1], errors ? static_cast<const char*>(errors->GetBufferPointer()) : "cannot compile");
            return 1;
        }
        out << "inline const unsigned char hdr_" << stage << "[] = {";
        for (std::size_t i = 0; i < code->GetBufferSize(); ++i)
            out << (i % 32 ? "" : "\n") << int(static_cast<const unsigned char*>(code->GetBufferPointer())[i]) << ',';
        out << "\n};\n";
    }
    return out.flush() ? 0 : 1;
}
