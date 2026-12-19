// Direct3D 9 shader assembler (the subset of D3DXAssembleShader's language
// that Medieval II: Total War uses, plus the common shader model 1.x-3.0
// syntax around it). Produces the token stream CreateVertexShader /
// CreatePixelShader take, END token included.
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace mfmtw {

// Object-like macros (D3DXMACRO name/definition pairs) applied before
// assembly. #define lines in the source add to them; #line is ignored.
using ShaderMacros = std::vector<std::pair<std::string, std::string>>;

// On failure returns false and a message naming the line in *error.
bool AssembleShader(const std::string& source, const ShaderMacros& macros,
                    std::vector<uint32_t>* tokens, std::string* error);

}  // namespace mfmtw
