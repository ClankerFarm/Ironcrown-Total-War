// Direct3D 9 shader assembler; see shader_asm.h.
//
// Token formats follow the D3D9 shader bytecode specification: version
// token 0xFFFE/0xFFFF << 16 | major << 8 | minor; instruction token
// opcode | control << 16 | length << 24 (shader model 2 and later only;
// 1.x leaves it 0) | predicated << 28 | co-issue << 30; parameter tokens
// have bit 31 set, the register number in bits 0-10, the register type
// split over bits 28-30 (low three bits) and 11-12 (high two bits), bit 13
// relative addressing; destinations carry the write mask in bits 16-19, the
// result modifiers in 20-23 and the shift in 24-27, sources the swizzle in
// 16-23 and the source modifier in 24-27.

#include "shader_asm.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <map>
#include <optional>
#include <sstream>

namespace mfmtw {
namespace {

enum RegType : uint32_t {
  kTemp = 0, kInput = 1, kConst = 2, kAddr = 3, kTexture = 3, kRastOut = 4, kAttrOut = 5,
  kTexCrdOut = 6, kOutput = 6, kConstInt = 7, kColorOut = 8, kDepthOut = 9, kSampler = 10,
  kConstBool = 14, kLoop = 15, kMisc = 17, kLabel = 18, kPredicate = 19,
};

enum Op : uint32_t {
  kNop = 0, kMov, kAdd, kSub, kMad, kMul, kRcp, kRsq, kDp3, kDp4, kMin, kMax, kSlt, kSge, kExp,
  kLog, kLit, kDst, kLrp, kFrc, kM4x4, kM4x3, kM3x4, kM3x3, kM3x2, kCall, kCallnz, kLoopOp,
  kRet, kEndloop, kLabelOp, kDcl, kPow, kCrs, kSgn, kAbs, kNrm, kSincos, kRep, kEndrep, kIf,
  kIfc, kElse, kEndif, kBreak, kBreakc, kMova, kDefb, kDefi,
  kTexcoord = 64, kTexkill, kTex, kTexbem, kTexbeml, kTexreg2ar, kTexreg2gb, kTexm3x2pad,
  kTexm3x2tex, kTexm3x3pad, kTexm3x3tex, kTexm3x3spec = 76, kTexm3x3vspec, kExpp, kLogp, kCnd,
  kDef, kTexreg2rgb, kTexdp3tex, kTexm3x2depth, kTexdp3, kTexm3x3, kTexdepth, kCmp, kBem,
  kDp2add, kDsx, kDsy, kTexldd, kSetp, kTexldl, kBreakp, kEnd = 0xFFFF,
};

const std::map<std::string, uint32_t>& Opcodes() {
  static const std::map<std::string, uint32_t> ops = {
      {"nop", kNop}, {"mov", kMov}, {"add", kAdd}, {"sub", kSub}, {"mad", kMad},
      {"mul", kMul}, {"rcp", kRcp}, {"rsq", kRsq}, {"dp3", kDp3}, {"dp4", kDp4},
      {"min", kMin}, {"max", kMax}, {"slt", kSlt}, {"sge", kSge}, {"exp", kExp},
      {"log", kLog}, {"lit", kLit}, {"dst", kDst}, {"lrp", kLrp}, {"frc", kFrc},
      {"m4x4", kM4x4}, {"m4x3", kM4x3}, {"m3x4", kM3x4}, {"m3x3", kM3x3}, {"m3x2", kM3x2},
      {"call", kCall}, {"callnz", kCallnz}, {"loop", kLoopOp}, {"ret", kRet},
      {"endloop", kEndloop}, {"label", kLabelOp}, {"pow", kPow}, {"crs", kCrs},
      {"sgn", kSgn}, {"abs", kAbs}, {"nrm", kNrm}, {"sincos", kSincos}, {"rep", kRep},
      {"endrep", kEndrep}, {"if", kIf}, {"else", kElse}, {"endif", kEndif},
      {"break", kBreak}, {"mova", kMova}, {"texcoord", kTexcoord}, {"texcrd", kTexcoord},
      {"texkill", kTexkill}, {"tex", kTex}, {"texld", kTex}, {"texldp", kTex},
      {"texldb", kTex}, {"texbem", kTexbem}, {"texbeml", kTexbeml},
      {"texreg2ar", kTexreg2ar}, {"texreg2gb", kTexreg2gb}, {"texm3x2pad", kTexm3x2pad},
      {"texm3x2tex", kTexm3x2tex}, {"texm3x3pad", kTexm3x3pad}, {"texm3x3tex", kTexm3x3tex},
      {"texm3x3spec", kTexm3x3spec}, {"texm3x3vspec", kTexm3x3vspec}, {"expp", kExpp},
      {"logp", kLogp}, {"cnd", kCnd}, {"texreg2rgb", kTexreg2rgb}, {"texdp3tex", kTexdp3tex},
      {"texm3x2depth", kTexm3x2depth}, {"texdp3", kTexdp3}, {"texm3x3", kTexm3x3},
      {"texdepth", kTexdepth}, {"cmp", kCmp}, {"bem", kBem}, {"dp2add", kDp2add},
      {"dsx", kDsx}, {"dsy", kDsy}, {"texldd", kTexldd}, {"setp", kSetp},
      {"texldl", kTexldl}, {"breakp", kBreakp},
  };
  return ops;
}

bool HasDst(uint32_t op) {
  switch (op) {
    case kNop: case kCall: case kCallnz: case kLoopOp: case kRet: case kEndloop:
    case kLabelOp: case kRep: case kEndrep: case kIf: case kIfc: case kElse: case kEndif:
    case kBreak: case kBreakc: case kBreakp:
      return false;
    default:
      return true;
  }
}

struct Failure {
  std::string msg;
};
[[noreturn]] void Fail(const std::string& msg) { throw Failure{msg}; }

std::string Lower(std::string s) {
  for (char& ch : s) ch = char(std::tolower(uint8_t(ch)));
  return s;
}

std::string Trim(const std::string& s) {
  size_t b = 0, e = s.size();
  while (b < e && std::isspace(uint8_t(s[b]))) ++b;
  while (e > b && std::isspace(uint8_t(s[e - 1]))) --e;
  return s.substr(b, e - b);
}

bool IsIdentStart(char ch) { return std::isalpha(uint8_t(ch)) || ch == '_'; }
bool IsIdent(char ch) { return std::isalnum(uint8_t(ch)) || ch == '_'; }

// ---- preprocessing --------------------------------------------------------------

std::string StripBlockComments(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '/' && i + 1 < s.size() && s[i + 1] == '*') {
      size_t end = s.find("*/", i + 2);
      if (end == std::string::npos) Fail("unterminated /* comment");
      for (size_t k = i; k < end + 2; ++k)
        if (s[k] == '\n') out.push_back('\n');
      i = end + 1;
      continue;
    }
    out.push_back(s[i]);
  }
  return out;
}

std::string Substitute(const std::string& line, const std::map<std::string, std::string>& macros,
                       int depth = 0) {
  if (macros.empty()) return line;
  if (depth > 16) Fail("macro expansion too deep");
  std::string out;
  bool changed = false;
  for (size_t i = 0; i < line.size();) {
    if (IsIdentStart(line[i]) && (i == 0 || !IsIdent(line[i - 1]))) {
      size_t j = i;
      while (j < line.size() && IsIdent(line[j])) ++j;
      auto it = macros.find(line.substr(i, j - i));
      if (it != macros.end()) {
        out += it->second;
        changed = true;
      } else {
        out.append(line, i, j - i);
      }
      i = j;
      continue;
    }
    out.push_back(line[i++]);
  }
  return changed ? Substitute(out, macros, depth + 1) : out;
}

// ---- operands -------------------------------------------------------------------

struct Version {
  bool pixel = false;
  uint32_t major = 0, minor = 0;
};

uint32_t TypeBits(uint32_t type) { return ((type & 7) << 28) | ((type & 0x18) << 8); }

struct Register {
  uint32_t type = 0, num = 0;
  bool rel = false;
  uint32_t rel_type = kAddr, rel_num = 0, rel_comp = 0;
  std::string comps;  // after '.', lower case
};

uint32_t ComponentIndex(char ch) {
  switch (ch) {
    case 'x': case 'r': return 0;
    case 'y': case 'g': return 1;
    case 'z': case 'b': return 2;
    case 'w': case 'a': return 3;
    default: Fail(std::string("bad component '") + ch + "'");
  }
}

// An integer expression with + - * and at most one register term (a0.x, aL).
int64_t ParseIndexExpr(const std::string& text, Register* r) {
  std::string s;
  for (char ch : text)
    if (!std::isspace(uint8_t(ch))) s.push_back(char(std::tolower(uint8_t(ch))));
  int64_t total = 0;
  size_t i = 0;
  int sign = 1;
  bool expect_term = true;
  while (i < s.size()) {
    if (expect_term) {
      if (s[i] == '+') { ++i; continue; }
      if (s[i] == '-') { sign = -sign; ++i; continue; }
      if (s[i] == 'a') {  // a0.<comp> or al
        if (s.compare(i, 2, "al") == 0 && (i + 2 == s.size() || !std::isalnum(uint8_t(s[i + 2])))) {
          r->rel = true;
          r->rel_type = kLoop;
          r->rel_num = 0;
          r->rel_comp = 0;
          i += 2;
        } else if (s.compare(i, 2, "a0") == 0) {
          r->rel = true;
          r->rel_type = kAddr;
          r->rel_num = 0;
          i += 2;
          r->rel_comp = 0;
          if (i < s.size() && s[i] == '.') {
            r->rel_comp = ComponentIndex(s[i + 1]);
            i += 2;
          }
        } else {
          Fail("bad relative address '" + text + "'");
        }
        if (sign < 0) Fail("negated relative address '" + text + "'");
        sign = 1;
        expect_term = false;
        continue;
      }
      if (!std::isdigit(uint8_t(s[i]))) Fail("bad index expression '" + text + "'");
      int64_t product = 1;
      for (;;) {
        size_t j = i;
        while (j < s.size() && std::isdigit(uint8_t(s[j]))) ++j;
        if (j == i) Fail("bad index expression '" + text + "'");
        product *= std::strtoll(s.substr(i, j - i).c_str(), nullptr, 10);
        i = j;
        if (i < s.size() && s[i] == '*') { ++i; continue; }
        break;
      }
      total += sign * product;
      sign = 1;
      expect_term = false;
    } else {
      if (s[i] != '+' && s[i] != '-') Fail("bad index expression '" + text + "'");
      expect_term = true;
    }
  }
  if (expect_term) Fail("bad index expression '" + text + "'");
  return total;
}

Register ParseRegister(const std::string& text, const Version& v) {
  Register r;
  std::string s = Trim(text);
  std::string lower = Lower(s);
  // Component selector: the last '.' outside brackets.
  size_t dot = std::string::npos;
  int depth = 0;
  for (size_t i = 0; i < lower.size(); ++i) {
    if (lower[i] == '[') ++depth;
    else if (lower[i] == ']') --depth;
    else if (lower[i] == '.' && depth == 0) dot = i;
  }
  if (dot != std::string::npos) {
    r.comps = lower.substr(dot + 1);
    lower = lower.substr(0, dot);
    if (r.comps.empty() || r.comps.size() > 4) Fail("bad component selector in '" + text + "'");
  }
  size_t i = 0;
  while (i < lower.size() && std::isalpha(uint8_t(lower[i]))) ++i;
  std::string name = lower.substr(0, i);
  size_t digits_end = i;
  while (digits_end < lower.size() && std::isdigit(uint8_t(lower[digits_end]))) ++digits_end;
  bool has_number = digits_end > i;
  int64_t number = has_number ? std::strtoll(lower.substr(i, digits_end - i).c_str(), nullptr, 10) : 0;
  std::string rest = lower.substr(digits_end);
  if (!rest.empty()) {
    if (rest.front() != '[' || rest.back() != ']') Fail("bad register '" + text + "'");
    number += ParseIndexExpr(rest.substr(1, rest.size() - 2), &r);
    has_number = true;
  }

  auto plain = [&](uint32_t type) {
    if (!has_number) Fail("register without number '" + text + "'");
    r.type = type;
    r.num = uint32_t(number);
  };
  if (name == "r") plain(kTemp);
  else if (name == "v") plain(kInput);
  else if (name == "c") plain(kConst);
  else if (name == "a") plain(kAddr);
  else if (name == "t") plain(kTexture);
  else if (name == "i") plain(kConstInt);
  else if (name == "b") plain(kConstBool);
  else if (name == "s") plain(kSampler);
  else if (name == "p") plain(kPredicate);
  else if (name == "l") plain(kLabel);
  else if (name == "o") plain(kOutput);
  else if (name == "od") plain(kAttrOut);
  else if (name == "ot") plain(kTexCrdOut);
  else if (name == "oc") plain(kColorOut);
  else if (name == "opos") { r.type = kRastOut; r.num = 0; }
  else if (name == "ofog") { r.type = kRastOut; r.num = 1; }
  else if (name == "opts") { r.type = kRastOut; r.num = 2; }
  else if (name == "odepth") { r.type = kDepthOut; r.num = 0; }
  else if (name == "al") { r.type = kLoop; r.num = 0; }
  else if (name == "vpos") { r.type = kMisc; r.num = 0; }
  else if (name == "vface") { r.type = kMisc; r.num = 1; }
  else Fail("unknown register '" + text + "'");
  if (number < 0 || number > 2047) Fail("register number out of range in '" + text + "'");
  (void)v;
  return r;
}

uint32_t WriteMask(const Register& r) {
  if (r.comps.empty()) return 0xF;
  uint32_t mask = 0;
  int last = -1;
  for (char ch : r.comps) {
    int k = int(ComponentIndex(ch));
    if (k <= last) Fail("write mask components out of order: ." + r.comps);
    last = k;
    mask |= 1u << k;
  }
  return mask;
}

uint32_t Swizzle(const Register& r) {
  if (r.comps.empty()) return 0xE4;
  uint32_t comp[4];
  for (size_t k = 0; k < 4; ++k)
    comp[k] = ComponentIndex(r.comps[std::min(k, r.comps.size() - 1)]);
  return comp[0] | comp[1] << 2 | comp[2] << 4 | comp[3] << 6;
}

void EmitRelative(const Register& r, std::vector<uint32_t>* out) {
  uint32_t c = r.rel_comp;
  out->push_back(0x80000000u | TypeBits(r.rel_type) | r.rel_num |
                 ((c | c << 2 | c << 4 | c << 6) << 16));
}

struct DstMods {
  uint32_t result = 0;  // sat 1, pp 2, centroid 4
  uint32_t shift = 0;   // 4-bit two's complement
};

void EmitDst(const std::string& text, const DstMods& mods, const Version& v,
             std::vector<uint32_t>* out) {
  Register r = ParseRegister(text, v);
  uint32_t tok = 0x80000000u | TypeBits(r.type) | r.num | WriteMask(r) << 16 |
                 mods.result << 20 | mods.shift << 24;
  if (r.rel) {
    if (v.major < 3) Fail("relative destination needs shader model 3: '" + text + "'");
    tok |= 0x2000;
  }
  out->push_back(tok);
  if (r.rel) EmitRelative(r, out);
}

void EmitSrc(const std::string& text, const Version& v, std::vector<uint32_t>* out) {
  std::string s = Trim(text);
  bool neg = false, comp = false, not_ = false;
  if (!s.empty() && s[0] == '-') { neg = true; s = Trim(s.substr(1)); }
  else if (!s.empty() && s[0] == '!') { not_ = true; s = Trim(s.substr(1)); }
  if (s.size() > 1 && s[0] == '1') {  // 1-r0 (complement)
    std::string t = Trim(s.substr(1));
    if (!t.empty() && t[0] == '-') { comp = true; s = Trim(t.substr(1)); }
  }
  // Suffix modifiers (before or after the component selector).
  uint32_t mod = 0;
  struct Suffix { const char* name; uint32_t plain, negated; };
  static const Suffix kSuffixes[] = {
      {"_bias", 2, 3}, {"_bx2", 4, 5}, {"_x2", 7, 8}, {"_dz", 9, 9}, {"_db", 9, 9},
      {"_dw", 10, 10}, {"_da", 10, 10}, {"_abs", 11, 12},
  };
  std::string lower = Lower(s);
  for (const Suffix& suf : kSuffixes) {
    size_t at = lower.find(suf.name);
    if (at == std::string::npos) continue;
    size_t end = at + std::strlen(suf.name);
    if (end < lower.size() && lower[end] != '.') continue;
    mod = neg ? suf.negated : suf.plain;
    s.erase(at, end - at);
    break;
  }
  if (!mod) mod = neg ? 1 : comp ? 6 : not_ ? 13 : 0;
  else if (comp || not_) Fail("conflicting source modifiers in '" + text + "'");
  Register r = ParseRegister(s, v);
  uint32_t tok = 0x80000000u | TypeBits(r.type) | r.num | Swizzle(r) << 16 | mod << 24;
  if (r.rel) tok |= 0x2000;
  out->push_back(tok);
  if (r.rel && v.major >= 2) EmitRelative(r, out);
  if (r.rel && v.major < 2 && (r.rel_type != kAddr || r.rel_comp != 0))
    Fail("shader model 1 relative addressing must use a0.x: '" + text + "'");
}

uint32_t FloatBits(const std::string& text) {
  std::string s = Trim(text);
  char* end = nullptr;
  float f = std::strtof(s.c_str(), &end);
  if (end == s.c_str()) Fail("bad number '" + text + "'");
  while (*end == 'f' || *end == 'F') ++end;
  if (*end) Fail("bad number '" + text + "'");
  uint32_t bits;
  std::memcpy(&bits, &f, 4);
  return bits;
}

uint32_t IntBits(const std::string& text) {
  std::string s = Trim(text);
  char* end = nullptr;
  long value = std::strtol(s.c_str(), &end, 0);
  if (end == s.c_str() || *end) Fail("bad integer '" + text + "'");
  return uint32_t(int32_t(value));
}

std::vector<std::string> SplitOperands(const std::string& s) {
  std::vector<std::string> parts;
  std::string cur;
  int depth = 0;
  for (char ch : s) {
    if (ch == '[') ++depth;
    if (ch == ']') --depth;
    if (ch == ',' && depth == 0) {
      parts.push_back(Trim(cur));
      cur.clear();
      continue;
    }
    cur.push_back(ch);
  }
  if (!Trim(cur).empty() || !parts.empty()) parts.push_back(Trim(cur));
  return parts;
}

std::vector<std::string> SplitUnderscore(const std::string& s) {
  std::vector<std::string> parts;
  std::stringstream in(s);
  std::string part;
  while (std::getline(in, part, '_')) parts.push_back(part);
  return parts;
}

std::optional<Version> ParseVersion(const std::string& word) {
  std::string w = Lower(word);
  for (char& ch : w)
    if (ch == '.') ch = '_';
  if (w.size() < 6 || (w.compare(0, 3, "vs_") != 0 && w.compare(0, 3, "ps_") != 0))
    return std::nullopt;
  Version v;
  v.pixel = w[0] == 'p';
  auto parts = SplitUnderscore(w);
  if (parts.size() != 3 || parts[1].size() != 1 || !std::isdigit(uint8_t(parts[1][0])))
    return std::nullopt;
  v.major = uint32_t(parts[1][0] - '0');
  if (parts[2] == "x") v.minor = 1;
  else if (parts[2] == "sw") v.minor = 0xFF;
  else if (parts[2].size() == 1 && std::isdigit(uint8_t(parts[2][0]))) v.minor = uint32_t(parts[2][0] - '0');
  else return std::nullopt;
  return v;
}

uint32_t UsageCode(const std::string& name) {
  static const std::map<std::string, uint32_t> usages = {
      {"position", 0}, {"blendweight", 1}, {"blendindices", 2}, {"normal", 3},
      {"psize", 4}, {"texcoord", 5}, {"tangent", 6}, {"binormal", 7}, {"tessfactor", 8},
      {"positiont", 9}, {"color", 10}, {"fog", 11}, {"depth", 12}, {"sample", 13},
  };
  auto it = usages.find(name);
  if (it == usages.end()) Fail("unknown dcl usage '" + name + "'");
  return it->second;
}

void AssembleLine(const std::string& mnemonic_in, const std::string& operands, bool coissue,
                  const std::string& predicate, const Version& v, std::vector<uint32_t>* out) {
  const std::string mnemonic = Lower(mnemonic_in);
  std::vector<std::string> args = SplitOperands(operands);
  std::vector<uint32_t> body;
  uint32_t op = 0, ctl = 0;

  if (mnemonic.compare(0, 3, "dcl") == 0) {
    op = kDcl;
    std::vector<std::string> parts = SplitUnderscore(mnemonic);  // "dcl", usage, mods...
    DstMods mods;
    uint32_t usage_tok = 0x80000000u;
    for (size_t k = 1; k < parts.size(); ++k) {
      const std::string& p = parts[k];
      if (p == "pp") mods.result |= 2;
      else if (p == "centroid") mods.result |= 4;
      else if (p == "2d") usage_tok |= 2u << 27;
      else if (p == "cube") usage_tok |= 3u << 27;
      else if (p == "volume") usage_tok |= 4u << 27;
      else if (k == 1) {
        size_t d = p.size();
        while (d > 0 && std::isdigit(uint8_t(p[d - 1]))) --d;
        uint32_t index = d < p.size() ? uint32_t(std::strtoul(p.c_str() + d, nullptr, 10)) : 0;
        usage_tok |= UsageCode(p.substr(0, d)) | index << 16;
      } else {
        Fail("unknown dcl modifier '" + p + "'");
      }
    }
    if (args.size() != 1) Fail("dcl takes one register");
    body.push_back(usage_tok);
    EmitDst(args[0], mods, v, &body);
  } else if (mnemonic == "def" || mnemonic == "defi" || mnemonic == "defb") {
    op = mnemonic == "def" ? kDef : mnemonic == "defi" ? kDefi : kDefb;
    size_t values = op == kDefb ? 1 : 4;
    if (args.size() != values + 1) Fail(mnemonic + " takes a register and " + std::to_string(values) + " values");
    EmitDst(args[0], DstMods{}, v, &body);
    for (size_t k = 1; k <= values; ++k) {
      if (op == kDef) body.push_back(FloatBits(args[k]));
      else if (op == kDefi) body.push_back(IntBits(args[k]));
      else {
        std::string b = Lower(Trim(args[k]));
        if (b == "true") body.push_back(1);
        else if (b == "false") body.push_back(0);
        else body.push_back(IntBits(args[k]) ? 1 : 0);
      }
    }
  } else {
    std::vector<std::string> parts = SplitUnderscore(mnemonic);
    std::string base = parts[0];
    DstMods mods;
    uint32_t compare = 0;
    for (size_t k = 1; k < parts.size(); ++k) {
      const std::string& p = parts[k];
      if (p == "sat") mods.result |= 1;
      else if (p == "pp") mods.result |= 2;
      else if (p == "centroid") mods.result |= 4;
      else if (p == "x2") mods.shift = 1;
      else if (p == "x4") mods.shift = 2;
      else if (p == "x8") mods.shift = 3;
      else if (p == "d2") mods.shift = 15;
      else if (p == "d4") mods.shift = 14;
      else if (p == "d8") mods.shift = 13;
      else if (p == "gt") compare = 1;
      else if (p == "eq") compare = 2;
      else if (p == "ge") compare = 3;
      else if (p == "lt") compare = 4;
      else if (p == "ne") compare = 5;
      else if (p == "le") compare = 6;
      else Fail("unknown instruction modifier '_" + p + "' in '" + mnemonic + "'");
    }
    auto it = Opcodes().find(base);
    if (it == Opcodes().end()) Fail("unknown instruction '" + mnemonic + "'");
    op = it->second;
    if (base == "texldp") ctl = 1;
    if (base == "texldb") ctl = 2;
    if (compare) {
      if (op == kIf) op = kIfc;
      else if (op == kBreak) op = kBreakc;
      else if (op != kSetp) Fail("comparison on '" + base + "'");
      ctl = compare;
    }
    size_t first_src = 0;
    if (HasDst(op)) {
      if (args.empty()) Fail("'" + mnemonic + "' needs a destination");
      EmitDst(args[0], mods, v, &body);
      first_src = 1;
    } else if (mods.result || mods.shift) {
      Fail("result modifier on '" + mnemonic + "'");
    }
    if (!predicate.empty()) {
      std::string p = Trim(predicate);
      EmitSrc(p, v, &body);
    }
    for (size_t k = first_src; k < args.size(); ++k) {
      if (args[k].empty()) Fail("empty operand");
      EmitSrc(args[k], v, &body);
    }
  }

  uint32_t tok = op | ctl << 16;
  if (v.major >= 2) {
    if (body.size() > 15) Fail("instruction too long");
    tok |= uint32_t(body.size()) << 24;
  }
  if (!predicate.empty()) tok |= 0x10000000u;
  if (coissue) tok |= 0x40000000u;
  out->push_back(tok);
  out->insert(out->end(), body.begin(), body.end());
}

}  // namespace

bool AssembleShader(const std::string& source, const ShaderMacros& macro_list,
                    std::vector<uint32_t>* tokens, std::string* error) {
  tokens->clear();
  int line_no = 0;
  try {
    std::map<std::string, std::string> macros(macro_list.begin(), macro_list.end());
    std::string text = StripBlockComments(source);
    std::stringstream lines(text);
    std::string raw;
    std::optional<Version> version;
    std::vector<bool> active{true};  // #ifdef nesting
    while (std::getline(lines, raw)) {
      ++line_no;
      // Line comments: ';' and '//'.
      std::string line = raw;
      size_t cut = std::min(line.find(';'), line.find("//"));
      if (cut != std::string::npos) line = line.substr(0, cut);
      line = Trim(line);
      if (line.empty()) continue;
      if (line[0] == '#') {
        std::stringstream d(line.substr(1));
        std::string directive, name;
        d >> directive >> name;
        if (directive == "line") continue;
        if (directive == "ifdef" || directive == "ifndef") {
          bool defined = macros.count(name) != 0;
          active.push_back(active.back() && (directive == "ifdef" ? defined : !defined));
          continue;
        }
        if (directive == "else") {
          if (active.size() < 2) Fail("#else without #if");
          bool parent = active[active.size() - 2];
          active.back() = parent && !active.back();
          continue;
        }
        if (directive == "endif") {
          if (active.size() < 2) Fail("#endif without #if");
          active.pop_back();
          continue;
        }
        if (!active.back()) continue;
        if (directive == "define") {
          if (name.empty() || name.find('(') != std::string::npos)
            Fail("unsupported #define '" + line + "'");
          std::string value;
          std::getline(d, value);
          macros[name] = Trim(value);
          continue;
        }
        if (directive == "undef") {
          macros.erase(name);
          continue;
        }
        Fail("unsupported directive '" + line + "'");
      }
      if (!active.back()) continue;
      line = Trim(Substitute(line, macros));
      if (line.empty()) continue;

      bool coissue = false;
      std::string predicate;
      if (line[0] == '+') {
        coissue = true;
        line = Trim(line.substr(1));
      }
      if (line[0] == '(') {
        size_t close = line.find(')');
        if (close == std::string::npos) Fail("unterminated predicate");
        predicate = line.substr(1, close - 1);
        line = Trim(line.substr(close + 1));
      }
      size_t space = 0;
      while (space < line.size() && !std::isspace(uint8_t(line[space]))) ++space;
      std::string mnemonic = line.substr(0, space);
      std::string operands = Trim(line.substr(space));

      if (!version) {
        // Also "vs.1.1", which preprocessed sources spell "vs .1 .1".
        std::string compact;
        for (char ch : line)
          if (!std::isspace(uint8_t(ch))) compact.push_back(ch);
        version = ParseVersion(compact);
        if (!version) Fail("expected a shader version (vs_x_y / ps_x_y), got '" + line + "'");
        tokens->push_back((version->pixel ? 0xFFFF0000u : 0xFFFE0000u) | version->major << 8 |
                          version->minor);
        continue;
      }
      AssembleLine(mnemonic, operands, coissue, predicate, *version, tokens);
    }
    if (!version) Fail("no shader version");
    if (active.size() != 1) Fail("missing #endif");
    tokens->push_back(kEnd);
    return true;
  } catch (const Failure& f) {
    if (error) *error = "line " + std::to_string(line_no) + ": " + f.msg;
    tokens->clear();
    return false;
  }
}

}  // namespace mfmtw
