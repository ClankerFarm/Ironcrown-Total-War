#include "runtime/hle/hle.h"
#include "runtime/hle/kernel32_state.h"
#include "runtime/hle/win32.h"
#include "runtime/log.h"
#include "runtime/runtime.h"
#include "cursor_files.h"
#include "shader_asm.h"
#include "te_accept_cancel_icons.h"

#include <SDL3/SDL.h>
#include <sys/stat.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace {

uint32_t SteamClientObject() {
  using namespace recomp;
  using namespace recomp::hle;
  static uint32_t object = 0;
  if (!object) {
    const uint32_t vtable = HeapAllocProcess(21 * 4, true);
    object = HeapAllocProcess(4, true);
    Wr32(object, vtable);
    Wr32(vtable + 0x50,
         ThunkFor("steam_api.dll", "ISteamClient::SetWarningMessageHook"));
  }
  return object;
}

uint32_t SteamUserObject() {
  using namespace recomp;
  using namespace recomp::hle;
  static uint32_t object = 0;
  if (!object) {
    const uint32_t vtable = HeapAllocProcess(3 * 4, true);
    object = HeapAllocProcess(4, true);
    Wr32(object, vtable);
    Wr32(vtable + 0x04, ThunkFor("steam_api.dll", "ISteamUser::BLoggedOn"));
    Wr32(vtable + 0x08, ThunkFor("steam_api.dll", "ISteamUser::GetSteamID"));
  }
  return object;
}

uint32_t EmptyGuestString() {
  using namespace recomp::hle;
  static uint32_t empty = 0;
  if (!empty) empty = recomp::HeapAllocProcess(4, true);
  return empty;
}

uint32_t SteamAppsObject() {
  using namespace recomp;
  using namespace recomp::hle;
  static uint32_t object = 0;
  if (!object) {
    const uint32_t vtable = HeapAllocProcess(16 * 4, true);
    const uint32_t noop0 = ThunkFor("steam_api.dll", "ISteamApps::Stub0");
    for (uint32_t i = 0; i < 16; ++i) Wr32(vtable + i * 4, noop0);
    Wr32(vtable + 0x18, ThunkFor("steam_api.dll", "ISteamApps::BIsSubscribedApp"));
    object = HeapAllocProcess(4, true);
    Wr32(object, vtable);
  }
  return object;
}

uint32_t SteamFriendsObject() {
  using namespace recomp;
  using namespace recomp::hle;
  static uint32_t object = 0;
  if (!object) {
    const uint32_t vtable = HeapAllocProcess(32 * 4, true);
    const uint32_t empty_fn = ThunkFor("steam_api.dll", "ISteamFriends::GetEmptyString");
    for (uint32_t i = 0; i < 32; ++i) Wr32(vtable + i * 4, empty_fn);
    Wr32(vtable + 0x1C, ThunkFor("steam_api.dll", "ISteamFriends::GetFriendPersonaName"));
    object = HeapAllocProcess(4, true);
    Wr32(object, vtable);
  }
  return object;
}

uint32_t SteamNetworkingObject() {
  using namespace recomp;
  using namespace recomp::hle;
  static uint32_t object = 0;
  if (!object) {
    const uint32_t vtable = HeapAllocProcess(16 * 4, true);
    Wr32(vtable + 0x00, ThunkFor("steam_api.dll", "ISteamNetworking::SendP2PPacket"));
    Wr32(vtable + 0x04, ThunkFor("steam_api.dll", "ISteamNetworking::IsP2PPacketAvailable"));
    Wr32(vtable + 0x08, ThunkFor("steam_api.dll", "ISteamNetworking::ReadP2PPacket"));
    Wr32(vtable + 0x0C, ThunkFor("steam_api.dll", "ISteamNetworking::CloseP2PSessionWithUser"));
    object = HeapAllocProcess(4, true);
    Wr32(object, vtable);
  }
  return object;
}

uint32_t SteamGameServerObject() {
  using namespace recomp;
  using namespace recomp::hle;
  static uint32_t object = 0;
  if (!object) {
    const uint32_t vtable = HeapAllocProcess(32 * 4, true);
    const uint32_t noop0 = ThunkFor("steam_api.dll", "ISteamGameServer::Stub0");
    for (uint32_t i = 0; i < 32; ++i) Wr32(vtable + i * 4, noop0);
    Wr32(vtable + 0x10, ThunkFor("steam_api.dll", "ISteamGameServer::GetSteamID"));
    Wr32(vtable + 0x44, ThunkFor("steam_api.dll", "ISteamGameServer::SetKeyValue"));
    object = HeapAllocProcess(4, true);
    Wr32(object, vtable);
  }
  return object;
}

uint32_t SteamMatchmakingObject() {
  using namespace recomp;
  using namespace recomp::hle;
  static uint32_t object = 0;
  if (!object) {
    const uint32_t vtable = HeapAllocProcess(32 * 4, true);
    const uint32_t noop0 = ThunkFor("steam_api.dll", "ISteamMatchmaking::Stub0");
    for (uint32_t i = 0; i < 32; ++i) Wr32(vtable + i * 4, noop0);
    Wr32(vtable + 0x10, ThunkFor("steam_api.dll", "ISteamMatchmaking::RequestLobbyList"));
    Wr32(vtable + 0x14, ThunkFor("steam_api.dll", "ISteamMatchmaking::AddRequestLobbyListStringFilter"));
    Wr32(vtable + 0x24, ThunkFor("steam_api.dll", "ISteamMatchmaking::GetLobbyByIndex"));
    Wr32(vtable + 0x28, ThunkFor("steam_api.dll", "ISteamMatchmaking::CreateLobby"));
    Wr32(vtable + 0x2C, ThunkFor("steam_api.dll", "ISteamMatchmaking::JoinLobby"));
    Wr32(vtable + 0x30, ThunkFor("steam_api.dll", "ISteamMatchmaking::LeaveLobby"));
    Wr32(vtable + 0x38, ThunkFor("steam_api.dll", "ISteamMatchmaking::GetNumLobbyMembers"));
    Wr32(vtable + 0x3C, ThunkFor("steam_api.dll", "ISteamMatchmaking::GetLobbyMemberByIndex"));
    Wr32(vtable + 0x40, ThunkFor("steam_api.dll", "ISteamMatchmaking::GetLobbyData"));
    Wr32(vtable + 0x44, ThunkFor("steam_api.dll", "ISteamMatchmaking::SetLobbyData"));
    Wr32(vtable + 0x48, ThunkFor("steam_api.dll", "ISteamMatchmaking::GetLobbyDataCount"));
    Wr32(vtable + 0x4C, ThunkFor("steam_api.dll", "ISteamMatchmaking::GetLobbyDataByIndex"));
    Wr32(vtable + 0x54, ThunkFor("steam_api.dll", "ISteamMatchmaking::GetLobbyMemberData"));
    Wr32(vtable + 0x58, ThunkFor("steam_api.dll", "ISteamMatchmaking::SetLobbyMemberData"));
    Wr32(vtable + 0x5C, ThunkFor("steam_api.dll", "ISteamMatchmaking::SendLobbyChatMsg"));
    Wr32(vtable + 0x60, ThunkFor("steam_api.dll", "ISteamMatchmaking::GetLobbyChatEntry"));
    Wr32(vtable + 0x68, ThunkFor("steam_api.dll", "ISteamMatchmaking::SetLobbyGameServer"));
    Wr32(vtable + 0x6C, ThunkFor("steam_api.dll", "ISteamMatchmaking::GetLobbyGameServer"));
    object = HeapAllocProcess(4, true);
    Wr32(object, vtable);
  }
  return object;
}

}  // namespace

// The user wants the single-player game to work without a Steam client.
// This is an explicit offline identity shim, not a Steam implementation:
// no authentication, callback event delivery, networking, ownership checks,
// or multiplayer.
HLE("steam_api.dll", SteamAPI_RestartAppIfNecessary, recomp::hle::kCdecl) {
  return 0;
}

HLE("steam_api.dll", SteamAPI_Init, 0) { return 1; }
HLE("steam_api.dll", SteamAPI_RunCallbacks, 0) { return 0; }
HLE("steam_api.dll", SteamAPI_Shutdown, 0) { return 0; }
HLE("steam_api.dll", SteamClient, 0) { return SteamClientObject(); }
HLE("steam_api.dll", SteamUser, 0) { return SteamUserObject(); }
HLE("steam_api.dll", SteamApps, 0) { return SteamAppsObject(); }
HLE("steam_api.dll", SteamFriends, 0) { return SteamFriendsObject(); }
HLE("steam_api.dll", SteamNetworking, 0) { return SteamNetworkingObject(); }
HLE("steam_api.dll", SteamGameServerNetworking, 0) { return SteamNetworkingObject(); }
HLE("steam_api.dll", SteamGameServer, 0) { return SteamGameServerObject(); }
HLE("steam_api.dll", SteamMatchmaking, 0) { return SteamMatchmakingObject(); }
HLE("steam_api.dll", SteamGameServer_Init, recomp::hle::kCdecl) { return 0; }
HLE("steam_api.dll", SteamGameServer_RunCallbacks, 0) { return 0; }
HLE("steam_api.dll", SteamGameServer_Shutdown, 0) { return 0; }

// Accept Steam listener registration for offline single-player startup. With
// no Steam event source, RunCallbacks intentionally dispatches no guest events.
HLE("steam_api.dll", SteamAPI_RegisterCallback, recomp::hle::kCdecl) { return 0; }
HLE("steam_api.dll", SteamAPI_UnregisterCallback, recomp::hle::kCdecl) { return 0; }
HLE("steam_api.dll", SteamAPI_RegisterCallResult, recomp::hle::kCdecl) { return 0; }
HLE("steam_api.dll", SteamAPI_UnregisterCallResult, recomp::hle::kCdecl) { return 0; }

// The lifted EXE invokes these ISteam* methods via MSVC __thiscall (this in
// ECX, callee cleans stack arguments). Both SetWarningMessageHook and
// GetSteamID take one stack dword (verified in f_00EB20B0), so nargs = 1.
HLE_NAMED("steam_api.dll", "ISteamClient::SetWarningMessageHook",
          SteamClient_SetWarningMessageHook, 1) {
  return 0;
}

HLE_NAMED("steam_api.dll", "ISteamUser::BLoggedOn", SteamUser_BLoggedOn, 0) {
  return 1;
}

// The x86 caller passes the non-trivial CSteamID return buffer on its stack
// and expects callee cleanup (__thiscall, 1 stack arg).
// Use a stable, synthetic local ID; it carries no online account authority.
HLE_NAMED("steam_api.dll", "ISteamUser::GetSteamID", SteamUser_GetSteamID, 1) {
  const uint32_t out = uint32_t(recomp::hle::Arg(c, 0));
  recomp::Wr32(out, 0x00000001u);
  recomp::Wr32(out + 4, 0x01100001u);
  return out;
}

HLE_NAMED("steam_api.dll", "ISteamApps::Stub0", SteamApps_Stub0, 0) { return 0; }
HLE_NAMED("steam_api.dll", "ISteamApps::BIsSubscribedApp", SteamApps_BIsSubscribedApp, 1) { return 1; }
HLE_NAMED("steam_api.dll", "ISteamFriends::GetEmptyString", SteamFriends_Empty, 0) { return EmptyGuestString(); }
HLE_NAMED("steam_api.dll", "ISteamFriends::GetFriendPersonaName", SteamFriends_GetFriendPersonaName, 2) {
  return EmptyGuestString();
}
HLE_NAMED("steam_api.dll", "ISteamNetworking::SendP2PPacket", SteamNet_SendP2PPacket, 5) { return 0; }
HLE_NAMED("steam_api.dll", "ISteamNetworking::IsP2PPacketAvailable", SteamNet_IsP2PAvail, 1) {
  if (const uint32_t p = uint32_t(recomp::hle::Arg(c, 0))) recomp::Wr32(p, 0);
  return 0;
}
HLE_NAMED("steam_api.dll", "ISteamNetworking::ReadP2PPacket", SteamNet_ReadP2PPacket, 4) {
  if (const uint32_t p = uint32_t(recomp::hle::Arg(c, 2))) recomp::Wr32(p, 0);
  return 0;
}
HLE_NAMED("steam_api.dll", "ISteamNetworking::CloseP2PSessionWithUser", SteamNet_CloseP2P, 2) { return 0; }
HLE_NAMED("steam_api.dll", "ISteamGameServer::Stub0", SteamGS_Stub0, 0) { return 0; }
HLE_NAMED("steam_api.dll", "ISteamGameServer::GetSteamID", SteamGS_GetSteamID, 1) {
  const uint32_t out = uint32_t(recomp::hle::Arg(c, 0));
  if (out) {
    recomp::Wr32(out, 0x00000001u);
    recomp::Wr32(out + 4, 0x01100001u);
  }
  return out;
}
HLE_NAMED("steam_api.dll", "ISteamGameServer::SetKeyValue", SteamGS_SetKeyValue, 2) { return 0; }
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::Stub0", SteamMM_Stub0, 0) { return 0; }
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::RequestLobbyList", SteamMM_RequestLobbyList, 0) {
  c.edx = 0;
  return 0;
}
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::AddRequestLobbyListStringFilter", SteamMM_AddStrFilter, 3) {
  return 0;
}
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::GetLobbyByIndex", SteamMM_GetLobbyByIndex, 2) {
  const uint32_t out = uint32_t(recomp::hle::Arg(c, 0));
  if (out) {
    recomp::Wr32(out, 0);
    recomp::Wr32(out + 4, 0);
  }
  return out;
}
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::CreateLobby", SteamMM_CreateLobby, 2) {
  c.edx = 0;
  return 0;
}
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::JoinLobby", SteamMM_JoinLobby, 2) {
  c.edx = 0;
  return 0;
}
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::LeaveLobby", SteamMM_LeaveLobby, 2) { return 0; }
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::GetNumLobbyMembers", SteamMM_GetNumMembers, 2) { return 0; }
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::GetLobbyMemberByIndex", SteamMM_GetMemberByIdx, 4) {
  const uint32_t out = uint32_t(recomp::hle::Arg(c, 0));
  if (out) {
    recomp::Wr32(out, 0);
    recomp::Wr32(out + 4, 0);
  }
  return out;
}
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::GetLobbyData", SteamMM_GetLobbyData, 3) {
  return EmptyGuestString();
}
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::SetLobbyData", SteamMM_SetLobbyData, 4) { return 0; }
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::GetLobbyDataCount", SteamMM_GetLobbyDataCount, 2) { return 0; }
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::GetLobbyDataByIndex", SteamMM_GetLobbyDataByIndex, 7) { return 0; }
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::GetLobbyMemberData", SteamMM_GetLobbyMemberData, 5) {
  return EmptyGuestString();
}
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::SetLobbyMemberData", SteamMM_SetLobbyMemberData, 4) { return 0; }
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::SendLobbyChatMsg", SteamMM_SendLobbyChatMsg, 4) { return 0; }
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::GetLobbyChatEntry", SteamMM_GetLobbyChatEntry, 7) { return 0; }
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::SetLobbyGameServer", SteamMM_SetLobbyGameServer, 6) { return 0; }
HLE_NAMED("steam_api.dll", "ISteamMatchmaking::GetLobbyGameServer", SteamMM_GetLobbyGameServer, 5) { return 0; }

namespace {

using Matrix = std::array<float, 16>;
using Plane = std::array<float, 4>;

Matrix ReadMatrix(uint32_t address) {
  Matrix value;
  std::memcpy(value.data(), recomp::GPtr(address), sizeof(value));
  return value;
}

void WriteMatrix(uint32_t address, const Matrix& value) {
  std::memcpy(recomp::GPtr(address), value.data(), sizeof(value));
}

Plane ReadPlane(uint32_t address) {
  Plane value;
  std::memcpy(value.data(), recomp::GPtr(address), sizeof(value));
  return value;
}

void WritePlane(uint32_t address, const Plane& value) {
  std::memcpy(recomp::GPtr(address), value.data(), sizeof(value));
}

float FloatArg(const recomp::Ctx& c, int index) {
  const uint32_t bits = uint32_t(recomp::hle::Arg(c, index));
  float value;
  std::memcpy(&value, &bits, sizeof(value));
  return value;
}

bool Invert(const Matrix& input, Matrix* output, double* determinant) {
  double a[4][8]{};
  for (int row = 0; row < 4; ++row) {
    for (int col = 0; col < 4; ++col) a[row][col] = input[row * 4 + col];
    a[row][row + 4] = 1.0;
  }
  double det = 1.0;
  for (int col = 0; col < 4; ++col) {
    int pivot = col;
    for (int row = col + 1; row < 4; ++row)
      if (std::abs(a[row][col]) > std::abs(a[pivot][col])) pivot = row;
    if (a[pivot][col] == 0.0) {
      if (determinant) *determinant = 0.0;
      return false;
    }
    if (pivot != col) {
      for (int j = 0; j < 8; ++j) std::swap(a[pivot][j], a[col][j]);
      det = -det;
    }
    const double scale = a[col][col];
    det *= scale;
    for (int j = 0; j < 8; ++j) a[col][j] /= scale;
    for (int row = 0; row < 4; ++row) {
      if (row == col) continue;
      const double factor = a[row][col];
      for (int j = 0; j < 8; ++j) a[row][j] -= factor * a[col][j];
    }
  }
  if (determinant) *determinant = det;
  for (int row = 0; row < 4; ++row)
    for (int col = 0; col < 4; ++col)
      (*output)[row * 4 + col] = float(a[row][col + 4]);
  return true;
}

}  // namespace

// D3DX row-major matrices use row vectors; preserve the input before writing
// so in-place transposes and reflections are valid.
HLE("d3dx9_30.dll", D3DXMatrixTranspose, 2) {
  const Matrix input = ReadMatrix(uint32_t(recomp::hle::Arg(c, 1)));
  Matrix output;
  for (int row = 0; row < 4; ++row)
    for (int col = 0; col < 4; ++col) output[row * 4 + col] = input[col * 4 + row];
  const uint32_t out = uint32_t(recomp::hle::Arg(c, 0));
  WriteMatrix(out, output);
  return out;
}

HLE("d3dx9_30.dll", D3DXMatrixInverse, 3) {
  const uint32_t out = uint32_t(recomp::hle::Arg(c, 0));
  const Matrix input = ReadMatrix(uint32_t(recomp::hle::Arg(c, 2)));
  Matrix output;
  double determinant = 0.0;
  const bool invertible = Invert(input, &output, &determinant);
  if (const uint32_t det = uint32_t(recomp::hle::Arg(c, 1))) {
    const float det32 = float(determinant);
    std::memcpy(recomp::GPtr(det), &det32, sizeof(det32));
  }
  if (!invertible) return 0;
  WriteMatrix(out, output);
  return out;
}

HLE("d3dx9_30.dll", D3DXMatrixOrthoOffCenterLH, 7) {
  const uint32_t out = uint32_t(recomp::hle::Arg(c, 0));
  const float left = FloatArg(c, 1), right = FloatArg(c, 2);
  const float bottom = FloatArg(c, 3), top = FloatArg(c, 4);
  const float zn = FloatArg(c, 5), zf = FloatArg(c, 6);
  Matrix m{};
  m[0] = 2.0f / (right - left);
  m[5] = 2.0f / (top - bottom);
  m[10] = 1.0f / (zf - zn);
  m[12] = (left + right) / (left - right);
  m[13] = (top + bottom) / (bottom - top);
  m[14] = zn / (zn - zf);
  m[15] = 1.0f;
  WriteMatrix(out, m);
  return out;
}

HLE("d3dx9_30.dll", D3DXMatrixPerspectiveFovLH, 5) {
  const uint32_t out = uint32_t(recomp::hle::Arg(c, 0));
  const float fov = FloatArg(c, 1), aspect = FloatArg(c, 2);
  const float zn = FloatArg(c, 3), zf = FloatArg(c, 4);
  const float y = 1.0f / std::tan(fov * 0.5f);
  Matrix m{};
  m[0] = y / aspect;
  m[5] = y;
  m[10] = zf / (zf - zn);
  m[11] = 1.0f;
  m[14] = zn * zf / (zn - zf);
  WriteMatrix(out, m);
  return out;
}

HLE("d3dx9_30.dll", D3DXMatrixPerspectiveOffCenterLH, 7) {
  const uint32_t out = uint32_t(recomp::hle::Arg(c, 0));
  const float left = FloatArg(c, 1), right = FloatArg(c, 2);
  const float bottom = FloatArg(c, 3), top = FloatArg(c, 4);
  const float zn = FloatArg(c, 5), zf = FloatArg(c, 6);
  Matrix m{};
  m[0] = 2.0f * zn / (right - left);
  m[5] = 2.0f * zn / (top - bottom);
  m[8] = (left + right) / (left - right);
  m[9] = (top + bottom) / (bottom - top);
  m[10] = zf / (zf - zn);
  m[11] = 1.0f;
  m[14] = zn * zf / (zn - zf);
  WriteMatrix(out, m);
  return out;
}

HLE("d3dx9_30.dll", D3DXMatrixReflect, 2) {
  Plane p = ReadPlane(uint32_t(recomp::hle::Arg(c, 1)));
  // Per D3DX9 spec, D3DXMatrixReflect normalizes the input plane before
  // constructing the reflection matrix.
  const float length = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
  if (length != 0.0f) {
    for (float& component : p) component /= length;
  }
  Matrix m{};
  for (int row = 0; row < 3; ++row)
    for (int col = 0; col < 3; ++col)
      m[row * 4 + col] = (row == col ? 1.0f : 0.0f) - 2.0f * p[row] * p[col];
  m[12] = -2.0f * p[0] * p[3];
  m[13] = -2.0f * p[1] * p[3];
  m[14] = -2.0f * p[2] * p[3];
  m[15] = 1.0f;
  const uint32_t out = uint32_t(recomp::hle::Arg(c, 0));
  WriteMatrix(out, m);
  return out;
}

HLE("d3dx9_30.dll", D3DXPlaneNormalize, 2) {
  Plane p = ReadPlane(uint32_t(recomp::hle::Arg(c, 1)));
  const float length = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
  if (length != 0.0f)
    for (float& component : p) component /= length;
  const uint32_t out = uint32_t(recomp::hle::Arg(c, 0));
  WritePlane(out, p);
  return out;
}

// Per D3DX9 spec (and verified at the lifted caller in gen_059.cpp, which
// passes Transpose(Inverse(Transpose(M)))), D3DXPlaneTransform multiplies the
// plane row-vector directly by the supplied inverse-transpose matrix pM.
HLE("d3dx9_30.dll", D3DXPlaneTransform, 3) {
  const Plane p = ReadPlane(uint32_t(recomp::hle::Arg(c, 1)));
  const Matrix m = ReadMatrix(uint32_t(recomp::hle::Arg(c, 2)));
  Plane transformed{};
  for (int col = 0; col < 4; ++col) {
    for (int row = 0; row < 4; ++row) {
      transformed[col] += p[row] * m[row * 4 + col];
    }
  }
  const uint32_t out = uint32_t(recomp::hle::Arg(c, 0));
  WritePlane(out, transformed);
  return out;
}

// Medieval II imports D3DX 9.30, while the pinned runtime registers its
// compatible implementations under D3DX 9.35. Forward only the two matrix
// routines that are both implemented upstream and referenced by the game's
// reachable static call graph. Unsupported exports remain loud runtime gaps.
HLE("d3dx9_30.dll", D3DXMatrixLookAtLH, 4) {
  return recomp::CallGuest(c,
                           recomp::hle::ThunkFor("d3dx9_35.dll", "D3DXMatrixLookAtLH"),
                           {recomp::hle::Arg(c, 0), recomp::hle::Arg(c, 1),
                            recomp::hle::Arg(c, 2), recomp::hle::Arg(c, 3)});
}

HLE("d3dx9_30.dll", D3DXMatrixOrthoLH, 5) {
  return recomp::CallGuest(c,
                           recomp::hle::ThunkFor("d3dx9_35.dll", "D3DXMatrixOrthoLH"),
                           {recomp::hle::Arg(c, 0), recomp::hle::Arg(c, 1),
                            recomp::hle::Arg(c, 2), recomp::hle::Arg(c, 3),
                            recomp::hle::Arg(c, 4)});
}

namespace {

uint32_t WriteWidePathOut(uint32_t buf, uint32_t cap, const std::u16string& w) {
  if (!buf || cap < w.size() + 1) return uint32_t(w.size() + 1);
  for (size_t i = 0; i < w.size(); ++i) recomp::Wr16(buf + 2u * uint32_t(i), w[i]);
  recomp::Wr16(buf + 2u * uint32_t(w.size()), 0);
  return uint32_t(w.size());
}

std::vector<std::string> SplitPathParts(std::string s) {
  std::replace(s.begin(), s.end(), '/', '\\');
  std::vector<std::string> parts;
  size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && s[i] == '\\') ++i;
    size_t j = i;
    while (j < s.size() && s[j] != '\\') ++j;
    if (j > i) parts.push_back(s.substr(i, j - i));
    i = j;
  }
  return parts;
}

bool EqIgnoreCase(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) !=
        std::tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

}  // namespace

// ---- Win32 startup / window / wide-CRT shims -------------------------------

HLE("user32.dll", RegisterClassExW, 1) {
  const uint32_t wc = uint32_t(recomp::hle::Arg(c, 0));
  if (!wc || recomp::Rd32(wc) != 48u) {  // sizeof(WNDCLASSEXW)
    recomp::hle::SetLastError(recomp::win32::kErrorInvalidParameter);
    return 0;
  }
  // WNDCLASSEXW matches WNDCLASSW layout starting 4 bytes past cbSize.
  return recomp::CallGuest(c, recomp::hle::ThunkFor("user32.dll", "RegisterClassW"),
                           {wc + 4u});
}

HLE("user32.dll", SetWindowLongW, 3) {
  return recomp::CallGuest(c, recomp::hle::ThunkFor("user32.dll", "SetWindowLongA"),
                           {recomp::hle::Arg(c, 0), recomp::hle::Arg(c, 1),
                            recomp::hle::Arg(c, 2)});
}

HLE("user32.dll", CallWindowProcW, 5) {
  return recomp::CallGuest(c, recomp::hle::ThunkFor("user32.dll", "CallWindowProcA"),
                           {recomp::hle::Arg(c, 0), recomp::hle::Arg(c, 1),
                            recomp::hle::Arg(c, 2), recomp::hle::Arg(c, 3),
                            recomp::hle::Arg(c, 4)});
}

HLE("user32.dll", GetWindowPlacement, 2) {
  const uint32_t hwnd = uint32_t(recomp::hle::Arg(c, 0));
  const uint32_t out = uint32_t(recomp::hle::Arg(c, 1));
  if (!out || recomp::Rd32(out) < 44u) {
    recomp::hle::SetLastError(recomp::win32::kErrorInvalidParameter);
    return 0;
  }
  const uint32_t ok = uint32_t(recomp::CallGuest(
      c, recomp::hle::ThunkFor("user32.dll", "GetWindowRect"), {hwnd, out + 28u}));
  if (!ok) return 0;
  recomp::Wr32(out + 4u, 0u);           // flags
  recomp::Wr32(out + 8u, 1u);           // showCmd = SW_SHOWNORMAL
  recomp::Wr32(out + 12u, 0xFFFFFFFFu); // ptMinPosition.x
  recomp::Wr32(out + 16u, 0xFFFFFFFFu); // ptMinPosition.y
  recomp::Wr32(out + 20u, 0xFFFFFFFFu); // ptMaxPosition.x
  recomp::Wr32(out + 24u, 0xFFFFFFFFu); // ptMaxPosition.y
  return 1;
}

HLE("user32.dll", GetClipCursor, 1) {
  const uint32_t out = uint32_t(recomp::hle::Arg(c, 0));
  if (!out) {
    recomp::hle::SetLastError(recomp::win32::kErrorInvalidParameter);
    return 0;
  }
  const uint32_t w = uint32_t(recomp::CallGuest(
      c, recomp::hle::ThunkFor("user32.dll", "GetSystemMetrics"), {0u}));
  const uint32_t h = uint32_t(recomp::CallGuest(
      c, recomp::hle::ThunkFor("user32.dll", "GetSystemMetrics"), {1u}));
  recomp::Wr32(out + 0u, 0u);
  recomp::Wr32(out + 4u, 0u);
  recomp::Wr32(out + 8u, w);
  recomp::Wr32(out + 12u, h);
  return 1;
}

HLE("user32.dll", CharLowerA, 1) {
  const uint32_t p = uint32_t(recomp::hle::Arg(c, 0));
  if ((p & 0xFFFF0000u) == 0u) {
    return uint32_t(std::tolower(static_cast<unsigned char>(p & 0xFFu)));
  }
  for (uint32_t cur = p;; ++cur) {
    const uint8_t ch = recomp::Rd8(cur);
    if (!ch) break;
    recomp::Wr8(cur, uint8_t(std::tolower(ch)));
  }
  return p;
}

HLE("user32.dll", CharUpperA, 1) {
  const uint32_t p = uint32_t(recomp::hle::Arg(c, 0));
  if ((p & 0xFFFF0000u) == 0u) {
    return uint32_t(std::toupper(static_cast<unsigned char>(p & 0xFFu)));
  }
  for (uint32_t cur = p;; ++cur) {
    const uint8_t ch = recomp::Rd8(cur);
    if (!ch) break;
    recomp::Wr8(cur, uint8_t(std::toupper(ch)));
  }
  return p;
}

HLE("gdi32.dll", PatBlt, 6) { return 1; }

HLE("kernel32.dll", GetCurrentDirectoryW, 2) {
  const uint32_t cap = uint32_t(recomp::hle::Arg(c, 0));
  const uint32_t buf = uint32_t(recomp::hle::Arg(c, 1));
  const std::u16string w = recomp::win32::Widen(recomp::GuestCurrentDir());
  return WriteWidePathOut(buf, cap, w);
}

HLE("kernel32.dll", GetFullPathNameW, 4) {
  const uint32_t name_va = uint32_t(recomp::hle::Arg(c, 0));
  const uint32_t cap = uint32_t(recomp::hle::Arg(c, 1));
  const uint32_t buf = uint32_t(recomp::hle::Arg(c, 2));
  const uint32_t file_part = uint32_t(recomp::hle::Arg(c, 3));
  if (!name_va) {
    recomp::hle::SetLastError(recomp::win32::kErrorInvalidParameter);
    return 0;
  }
  const std::string narrow_in = recomp::win32::Narrow(recomp::GWStr(name_va));
  const uint32_t in_buf = uint32_t(recomp::HeapAllocProcess(narrow_in.size() + 1, true));
  recomp::PutStr(in_buf, narrow_in);
  const auto thunk = recomp::hle::ThunkFor("kernel32.dll", "GetFullPathNameA");
  const uint32_t need = uint32_t(recomp::CallGuest(c, thunk, {in_buf, 0u, 0u, 0u}));
  std::string resolved;
  if (need > 0u) {
    const uint32_t out_buf = uint32_t(recomp::HeapAllocProcess(need + 1, true));
    const uint32_t written =
        uint32_t(recomp::CallGuest(c, thunk, {in_buf, need + 1, out_buf, 0u}));
    if (written > 0u) resolved = recomp::GStr(out_buf);
    recomp::HeapFreeProcess(out_buf);
  }
  recomp::HeapFreeProcess(in_buf);
  if (resolved.empty()) return 0;

  const std::u16string w = recomp::win32::Widen(resolved);
  const uint32_t r = WriteWidePathOut(buf, cap, w);
  if (r == w.size() && file_part) {
    const size_t slash = w.find_last_of(u'\\');
    recomp::Wr32(file_part,
                 (slash == std::u16string::npos || slash + 1 == w.size())
                     ? 0u
                     : buf + 2u * uint32_t(slash + 1));
  }
  return r;
}

HLE("kernel32.dll", GetDriveTypeW, 1) { return 3; }  // DRIVE_FIXED

HLE("shlwapi.dll", PathRelativePathToA, 5) {
  const uint32_t out = uint32_t(recomp::hle::Arg(c, 0));
  const uint32_t from_va = uint32_t(recomp::hle::Arg(c, 1));
  const uint32_t from_attr = uint32_t(recomp::hle::Arg(c, 2));
  const uint32_t to_va = uint32_t(recomp::hle::Arg(c, 3));
  if (!out || !from_va || !to_va) return 0;

  constexpr uint32_t kFileAttributeDirectory = 0x10u;
  auto from_parts = SplitPathParts(recomp::GStr(from_va));
  auto to_parts = SplitPathParts(recomp::GStr(to_va));
  if (from_parts.empty() || to_parts.empty()) return 0;
  if (!EqIgnoreCase(from_parts[0], to_parts[0])) return 0;  // different roots
  if ((from_attr & kFileAttributeDirectory) == 0u && from_parts.size() > 1) {
    from_parts.pop_back();
  }

  size_t common = 1;
  while (common < from_parts.size() && common < to_parts.size() &&
         EqIgnoreCase(from_parts[common], to_parts[common])) {
    ++common;
  }

  std::string rel;
  const size_t up = from_parts.size() - common;
  if (up == 0) {
    rel = ".";
  } else {
    for (size_t i = 0; i < up; ++i) {
      if (!rel.empty()) rel += '\\';
      rel += "..";
    }
  }
  for (size_t i = common; i < to_parts.size(); ++i) {
    rel += '\\';
    rel += to_parts[i];
  }
  if (rel.size() >= 260u) return 0;
  recomp::PutStr(out, rel);
  return 1;
}

// ---- IDirect3DDevice9 methods the pinned upstream lists but does not
// implement (mirrors upstream's D3D8 gamma handling). Observed: medieval2.exe
// calls GetGammaRamp during renderer setup (return address 00FF3C84).
// The ramp is stored and read back; it is not applied to the display, so the
// in-game brightness/gamma setting currently has no visual effect.
namespace {
std::array<uint16_t, 768> g_d3d9_gamma = [] {
  std::array<uint16_t, 768> ramp{};
  for (int i = 0; i < 256; ++i)
    ramp[size_t(i)] = ramp[size_t(256 + i)] = ramp[size_t(512 + i)] = uint16_t(i * 257);
  return ramp;
}();
}  // namespace

// (this, iSwapChain, Flags, const D3DGAMMARAMP*) -> void
HLE_NAMED("d3d9.dll", "IDirect3DDevice9::SetGammaRamp", D3DDev9_SetGammaRamp_Compat, 4) {
  if (const uint32_t ramp = uint32_t(recomp::hle::Arg(c, 3)))
    for (size_t i = 0; i < g_d3d9_gamma.size(); ++i)
      g_d3d9_gamma[i] = uint16_t(recomp::Rd16(ramp + uint32_t(i * 2)));
  return 0;
}

// (this, iSwapChain, D3DGAMMARAMP*) -> void
HLE_NAMED("d3d9.dll", "IDirect3DDevice9::GetGammaRamp", D3DDev9_GetGammaRamp_Compat, 3) {
  if (const uint32_t ramp = uint32_t(recomp::hle::Arg(c, 2)))
    for (size_t i = 0; i < g_d3d9_gamma.size(); ++i)
      recomp::Wr16(ramp + uint32_t(i * 2), g_d3d9_gamma[i]);
  return 0;
}

// ---- SetEnvironmentVariable: allow Windows' leading-'=' names.
// The pinned upstream rejects any name containing '='. Windows accepts a
// leading '=' (the per-drive "=C:" current-directory variables) and only
// rejects '=' after the first character. MSVCR71's _chdir/_wchdir call
// SetEnvironmentVariable("=C:", cwd) after a successful SetCurrentDirectory
// and return -1 when it fails. medieval2.exe's chdir wrapper f_00EFD770 then
// retried with _chdir and reported failure, so the guest's working directory
// drifted into "logs\logs\..." on every run, the packs were not found
// relative to it, and text loading crashed. Otherwise identical to upstream.
namespace recomp {
void SetEnvironmentBlock(const std::vector<std::string>& vars);
}  // namespace recomp

namespace {
uint32_t SetEnvVarCompat(const std::string& name, const std::string* value) {
  using namespace recomp;
  using namespace recomp::hle;
  using recomp::win32::kErrorInvalidParameter;
  if (name.empty() || name.find('=', 1) != std::string::npos) {
    SetLastError(kErrorInvalidParameter);
    return 0;
  }
  auto lower = [](std::string s) {
    for (char& ch : s) ch = char(std::tolower(uint8_t(ch)));
    return s;
  };
  std::vector<std::string> vars = EnvironmentVars();
  const std::string key = lower(name) + "=";
  std::erase_if(vars, [&](const std::string& kv) {
    return lower(kv.substr(0, key.size())) == key;
  });
  if (value) vars.push_back(name + "=" + *value);
  SetEnvironmentBlock(vars);
  return 1;
}
}  // namespace

HLE_NAMED("kernel32.dll", "SetEnvironmentVariableA", SetEnvironmentVariableA_Compat, 2) {
  using namespace recomp;
  using namespace recomp::hle;
  const std::string value = Arg(c, 1) ? GStr(Arg(c, 1)) : "";
  return SetEnvVarCompat(GStr(Arg(c, 0)), Arg(c, 1) ? &value : nullptr);
}

HLE_NAMED("kernel32.dll", "SetEnvironmentVariableW", SetEnvironmentVariableW_Compat, 2) {
  using namespace recomp;
  using namespace recomp::hle;
  const std::string value = Arg(c, 1) ? win32::Narrow(GWStr(Arg(c, 1))) : "";
  return SetEnvVarCompat(win32::Narrow(GWStr(Arg(c, 0))), Arg(c, 1) ? &value : nullptr);
}

// ---- D3DX 9.30 shader assembly and texture loading -------------------------
// medieval2.exe imports d3dx9_30.dll. Its only shader path is
// D3DXAssembleShader (vs_1_1 text from data/shaders/*.vsh); the pinned
// upstream implements no assembler, so src/shader_asm.cpp assembles the
// text to D3D9 tokens, which upstream's CreateVertexShader translates.
// The returned ID3DXBuffer is upstream's (d3dx9_35 D3DXCreateBuffer).
// MFMTW_SHADER_DUMP=<dir> writes every source and its result there.

namespace {
uint32_t CallD3dx35(recomp::Ctx& c, const char* name, std::initializer_list<uint64_t> args) {
  return uint32_t(recomp::CallGuest(c, recomp::hle::ThunkFor("d3dx9_35.dll", name), args));
}

// A new upstream ID3DXBuffer holding `size` bytes of `data`.
uint32_t NewD3dxBuffer(recomp::Ctx& c, const void* data, uint32_t size) {
  const uint32_t slot = recomp::HeapAllocProcess(4, true);
  if (CallD3dx35(c, "D3DXCreateBuffer", {size, slot}) != 0) return 0;
  const uint32_t buffer = recomp::Rd32(slot);
  recomp::HeapFreeProcess(slot);
  const uint32_t memory = CallD3dx35(c, "ID3DXBuffer::GetBufferPointer", {buffer});
  std::memcpy(recomp::GPtr(memory), data, size);
  return buffer;
}

void DumpShaderAssembly(const std::string& source, const std::string& result) {
  const char* dir = std::getenv("MFMTW_SHADER_DUMP");
  if (!dir || !*dir) return;
  uint64_t hash = 1469598103934665603ull;
  for (unsigned char ch : source) hash = (hash ^ ch) * 1099511628211ull;
  char path[1024];
  std::snprintf(path, sizeof path, "%s/%016llx.vsh", dir, (unsigned long long)hash);
  if (FILE* f = std::fopen(path, "wb")) {
    std::fprintf(f, "; %s\n", result.c_str());
    std::fwrite(source.data(), 1, source.size(), f);
    std::fclose(f);
  }
}
}  // namespace

// (pSrcData, SrcDataLen, pDefines, pInclude, Flags, ppShader, ppErrorMsgs)
HLE("d3dx9_30.dll", D3DXAssembleShader, 7) {
  using namespace recomp;
  using namespace recomp::hle;
  constexpr uint32_t kEFail = 0x80004005u, kInvalidCall = 0x8876086Cu;
  const uint32_t src = uint32_t(Arg(c, 0)), len = uint32_t(Arg(c, 1));
  const uint32_t defines = uint32_t(Arg(c, 2));
  const uint32_t out_shader = uint32_t(Arg(c, 5)), out_errors = uint32_t(Arg(c, 6));
  if (out_shader) Wr32(out_shader, 0);
  if (out_errors) Wr32(out_errors, 0);
  if (!src || !out_shader) return kInvalidCall;
  std::string source = len ? std::string(reinterpret_cast<const char*>(GPtr(src)), len) : GStr(src);
  if (const size_t nul = source.find('\0'); nul != std::string::npos) source.resize(nul);
  mfmtw::ShaderMacros macros;
  for (uint32_t m = defines; m && Rd32(m); m += 8)
    macros.emplace_back(GStr(Rd32(m)), Rd32(m + 4) ? GStr(Rd32(m + 4)) : "");
  std::vector<uint32_t> tokens;
  std::string error;
  if (!mfmtw::AssembleShader(source, macros, &tokens, &error)) {
    DumpShaderAssembly(source, "FAILED: " + error);
    std::fprintf(stderr, "ironcrown-tw: D3DXAssembleShader failed: %s\n", error.c_str());
    if (const char* diag = std::getenv("MFMTW_DIAGNOSTIC_LOG"); diag && std::strcmp(diag, "1") == 0) {
      const std::string preview = source.substr(0, 240);
      std::fprintf(stderr, "[diag][shader] failing shader snippet (len=%zu): %s\n",
                   source.size(), preview.c_str());
    }
    if (out_errors) {
      std::string message = "D3DXAssembleShader: " + error;
      Wr32(out_errors, NewD3dxBuffer(c, message.c_str(), uint32_t(message.size() + 1)));
    }
    return kEFail;
  }
  DumpShaderAssembly(source, "ok, " + std::to_string(tokens.size()) + " tokens");
  const uint32_t buffer = NewD3dxBuffer(c, tokens.data(), uint32_t(tokens.size() * 4));
  if (!buffer) return kEFail;
  Wr32(out_shader, buffer);
  return 0;
}

extern bool g_is_tamriel_enhanced;

// Tamriel Enhanced accept / cancel buttons. Each culture's
// ui/<culture>/interface/sharedpage_01.tga holds them at (121,441) and
// (121,477). When the game opens one, a copy with the user's icons painted in
// is written under Ironcrown's own data folder (C:\ironcrown_ui\...) and the
// game reads that instead; the mod folder is never touched.
namespace mfmtw::te_ui {
namespace {
thread_local bool g_in_redirect = false;
std::map<std::string, std::string> g_done;  // lowercased guest path -> redirect ("" = leave alone)

// Accept/decline sprites per TE sheet (rects from TE's shared.sd.xml and
// strategy.sd.xml: left, top, right, bottom). kind 0 = accept, 1 = decline;
// disabled variants get a greyed copy.
struct IconSlot { uint16_t l, t, r, b; uint8_t kind; bool disabled; };
struct SheetIcons { const char* file; std::vector<IconSlot> slots; };
const std::vector<SheetIcons>& TeSheets() {
  static const std::vector<SheetIcons> k = {
      {"sharedpage_01.tga", {{121, 441, 151, 472, 0, false}, {121, 477, 152, 508, 1, false}}},
      {"sharedpage_00.tga", {{259, 237, 290, 268, 0, true}, {291, 237, 322, 268, 1, true}}},
      // DIPLOMACY_BUTTON_ACCEPT / TICK, DIPLOMACY_BUTTON_DECLINE
      {"stratpage_01.tga", {{317, 72, 348, 103, 0, false}, {284, 39, 315, 70, 1, false}}},
      // WHITE_BG_TICK, WHITE_BG_X, WHITE_BG_TICK_DISABLED (event prompts)
      {"stratpage_02.tga", {{282, 423, 313, 454, 0, false}, {315, 423, 346, 454, 1, false},
                            {248, 423, 279, 454, 0, true}}},
  };
  return k;
}

// RLE (type 10) 32-bit TGA -> uncompressed (type 2), same orientation.
bool DecodeRleTga(std::vector<uint8_t>& f) {
  if (f.size() < 18u || f[2] != 10u || f[16] != 32u) return false;
  const size_t w = size_t(f[12] | (f[13] << 8)), h = size_t(f[14] | (f[15] << 8));
  size_t pos = 18u + f[0] + size_t(f[1] ? (f[5] | (f[6] << 8)) * ((f[7] + 7u) / 8u) : 0u);
  std::vector<uint8_t> out(18u + w * h * 4u);
  std::memcpy(out.data(), f.data(), 18u);
  out[0] = 0; out[1] = 0; out[2] = 2;
  std::memset(&out[3], 0, 5);
  size_t px = 0;
  while (px < w * h) {
    if (pos >= f.size()) return false;
    const uint8_t hdr = f[pos++];
    const size_t n = (hdr & 0x7Fu) + 1u;
    if (px + n > w * h) return false;
    if (hdr & 0x80u) {
      if (pos + 4u > f.size()) return false;
      for (size_t i = 0; i < n; ++i) std::memcpy(&out[18u + (px + i) * 4u], &f[pos], 4u);
      pos += 4u;
    } else {
      if (pos + n * 4u > f.size()) return false;
      std::memcpy(&out[18u + px * 4u], &f[pos], n * 4u);
      pos += n * 4u;
    }
    px += n;
  }
  f.swap(out);
  return true;
}

bool PaintButtons(std::vector<uint8_t>& f, const SheetIcons& sheet) {
  if (f.size() >= 18u && f[2] == 10u) DecodeRleTga(f);
  if (f.size() < 18u) return false;
  const uint8_t idlen = f[0];
  const uint16_t w = uint16_t(f[12] | (f[13] << 8));
  const uint16_t h = uint16_t(f[14] | (f[15] << 8));
  if (f[2] != 2u || f[16] != 32u || w != 512u || h != 512u) return false;
  const size_t pix = 18u + idlen;
  if (f.size() < pix + 512u * 512u * 4u) return false;
  const bool top = (f[17] & 0x20u) != 0u;
  auto at = [&](uint32_t x, uint32_t y) -> uint8_t* {
    const uint32_t sy = top ? y : 511u - y;
    return &f[pix + (size_t(sy) * 512u + x) * 4u];
  };
  bool any = false;
  for (const IconSlot& s : sheet.slots) {
    if (s.r > 512u || s.b > 512u || s.r <= s.l || s.b <= s.t) continue;
    const uint32_t rw = s.r - s.l, rh = s.b - s.t;
    // Only where the sheet actually has a button drawn.
    uint32_t opaque = 0;
    for (uint32_t y = 0; y < rh; ++y)
      for (uint32_t x = 0; x < rw; ++x) opaque += at(s.l + x, s.t + y)[3] >= 128u;
    if (opaque < rw * rh / 8u) continue;
    const uint8_t* src = s.kind == 0 ? mfmtw::te_icons::kAcceptBgra : mfmtw::te_icons::kCancelBgra;
    const uint32_t sw = s.kind == 0 ? mfmtw::te_icons::kAcceptW : mfmtw::te_icons::kCancelW;
    const uint32_t sh = s.kind == 0 ? mfmtw::te_icons::kAcceptH : mfmtw::te_icons::kCancelH;
    for (uint32_t y = 0; y < rh; ++y)
      for (uint32_t x = 0; x < rw; ++x) {
        const uint8_t* p = src + ((y * sh / rh) * sw + (x * sw / rw)) * 4u;
        uint8_t* d = at(s.l + x, s.t + y);
        std::memcpy(d, p, 4u);
        if (s.disabled) {
          const uint8_t g = uint8_t((uint32_t(p[0]) * 29u + uint32_t(p[1]) * 150u + uint32_t(p[2]) * 77u) >> 9);
          d[0] = d[1] = d[2] = uint8_t(g + 40u);
        }
      }
    any = true;
  }
  return any;
}
}  // namespace

std::string RedirectSharedPage(const std::string& guest_path) {
  if (!g_is_tamriel_enhanced || g_in_redirect) return {};
  std::string lower = guest_path;
  for (char& ch : lower) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (ch == '/') ch = '\\';
  }
  const SheetIcons* sheet = nullptr;
  std::string tail;
  for (const SheetIcons& sh : TeSheets()) {
    const std::string t = std::string("\\interface\\") + sh.file;
    if (lower.size() >= t.size() && lower.compare(lower.size() - t.size(), t.size(), t) == 0) {
      sheet = &sh;
      tail = t;
      break;
    }
  }
  if (!sheet) return {};
  if (auto it = g_done.find(lower); it != g_done.end()) return it->second;
  g_done[lower] = std::string();
  g_in_redirect = true;
  const std::string src = recomp::HostPath(guest_path, recomp::PathAccess::kRead);
  g_in_redirect = false;
  std::ifstream in(src, std::ios::binary);
  std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (!PaintButtons(data, *sheet)) {
    std::fprintf(stderr, "[te-ui] icons NOT applied to %s (format %u, %zu bytes)\n", guest_path.c_str(),
                 data.size() > 2 ? unsigned(data[2]) : 0u, data.size());
    return {};
  }
  // A file name from the culture folder: ...\ui\<culture>\interface\<sheet>
  std::string key = lower.substr(0, lower.size() - tail.size());
  key = key.substr(key.find_last_of('\\') + 1);
  for (char& ch : key)
    if (!std::isalnum(static_cast<unsigned char>(ch)) && ch != '_') ch = '_';
  // Keep the sheet's own file name (the game matches UI pages by name); one
  // folder per culture keeps cultures apart.
  const std::string name = sheet->file;
  const std::string dir = recomp::DataDir() + "/drive_c/ironcrown_ui/" + key + "/interface";
  ::mkdir((recomp::DataDir() + "/drive_c").c_str(), 0755);
  ::mkdir((recomp::DataDir() + "/drive_c/ironcrown_ui").c_str(), 0755);
  ::mkdir((recomp::DataDir() + "/drive_c/ironcrown_ui/" + key).c_str(), 0755);
  ::mkdir(dir.c_str(), 0755);
  std::ofstream out(dir + "/" + name, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
  if (!out) return {};
  const std::string redirect = "C:\\ironcrown_ui\\" + key + "\\interface\\" + name;
  g_done[lower] = redirect;
  std::fprintf(stderr, "[te-ui] accept/cancel icons applied to %s\n", guest_path.c_str());
  return redirect;
}
}  // namespace mfmtw::te_ui

// The 9.30 texture loaders take the same arguments as upstream's 9.35 ones.
HLE("d3dx9_30.dll", D3DXCreateTextureFromFileInMemory, 4) {
  using recomp::hle::Arg;
  return CallD3dx35(c, "D3DXCreateTextureFromFileInMemory",
                    {Arg(c, 0), Arg(c, 1), Arg(c, 2), Arg(c, 3)});
}

HLE("d3dx9_30.dll", D3DXCreateTextureFromFileInMemoryEx, 15) {
  using recomp::hle::Arg;
  return CallD3dx35(c, "D3DXCreateTextureFromFileInMemoryEx",
                    {Arg(c, 0), Arg(c, 1), Arg(c, 2), Arg(c, 3), Arg(c, 4), Arg(c, 5),
                     Arg(c, 6), Arg(c, 7), Arg(c, 8), Arg(c, 9), Arg(c, 10), Arg(c, 11),
                     Arg(c, 12), Arg(c, 13), Arg(c, 14)});
}

HLE("d3dx9_30.dll", D3DXCreateCubeTextureFromFileInMemory, 4) {
  using recomp::hle::Arg;
  return CallD3dx35(c, "D3DXCreateCubeTextureFromFileInMemory",
                    {Arg(c, 0), Arg(c, 1), Arg(c, 2), Arg(c, 3)});
}

// (pDevice, pSrcData, SrcDataSize, Size, MipLevels, Usage, Format, Pool,
//  Filter, MipFilter, ColorKey, pSrcInfo, pPalette, ppCubeTexture)
HLE("d3dx9_30.dll", D3DXCreateCubeTextureFromFileInMemoryEx, 14) {
  using recomp::hle::Arg;
  if (Arg(c, 11)) recomp::WarnF("D3DXCreateCubeTextureFromFileInMemoryEx: pSrcInfo ignored\n");
  return CallD3dx35(c, "D3DXCreateCubeTextureFromFileInMemory",
                    {Arg(c, 0), Arg(c, 1), Arg(c, 2), Arg(c, 13)});
}

// ---- GetIconInfo / GetObjectA for cursor and icon handles ------------------
// Upstream's LoadCursorA/LoadIconA/LoadImageA return opaque handles
// (0x0001xxxx cursor, 0x0002xxxx icon, the resource id in the low word) and
// implement neither GetIconInfo nor GetObjectA. medieval2.exe's f_00C684B0
// calls GetIconInfo on its cursor (resource 107) and GetObjectA(hbmMask) to
// record the cursor size: width, and height (halved for a monochrome
// cursor, whose mask holds AND and XOR halves). Sizes and hotspots come from
// the main image's RT_GROUP_CURSOR/RT_CURSOR (or RT_GROUP_ICON) resources;
// system cursors/icons and unknown ids get Windows' standard 32x32
// monochrome shape. Bitmap handles returned here only answer GetObjectA.
namespace {
struct PseudoBitmap {
  uint32_t width, height, bits_per_pixel;
};
std::vector<PseudoBitmap> g_pseudo_bitmaps;
constexpr uint32_t kPseudoBitmapBase = 0x00B10000u;
// Cursors/icons CreateIconIndirect made (handles 0x0004xxxx).
struct CreatedIcon {
  bool icon;
  uint32_t hot_x, hot_y, width, height, bpp;
};
std::vector<CreatedIcon> g_created_icons;

uint32_t NewPseudoBitmap(uint32_t width, uint32_t height, uint32_t bpp) {
  g_pseudo_bitmaps.push_back({width, height, bpp});
  return kPseudoBitmapBase + uint32_t(g_pseudo_bitmaps.size() - 1) * 4;
}

// The data of resource type/id (first language) in the main image, or 0.
uint32_t FindImageResource(uint32_t type, uint32_t id, uint32_t* size) {
  using recomp::Rd16;
  using recomp::Rd32;
  const uint32_t base = uint32_t(recomp::g_proc->img.image_base);
  const uint32_t pe = base + Rd32(base + 0x3C);
  const uint32_t rsrc_rva = Rd32(pe + 24 + 96 + 2 * 8);  // DataDirectory[RESOURCE]
  if (!rsrc_rva) return 0;
  const uint32_t root = base + rsrc_rva;
  auto find = [&](uint32_t dir, uint32_t want, bool any) -> uint32_t {
    const uint32_t count = uint32_t(Rd16(dir + 12)) + Rd16(dir + 14);
    for (uint32_t k = 0; k < count; ++k) {
      const uint32_t name = Rd32(dir + 16 + 8 * k), offset = Rd32(dir + 20 + 8 * k);
      if (any || (!(name & 0x80000000u) && name == want)) return offset;
    }
    return 0xFFFFFFFFu;
  };
  uint32_t entry = find(root, type, false);
  if (entry == 0xFFFFFFFFu || !(entry & 0x80000000u)) return 0;
  entry = find(root + (entry & 0x7FFFFFFFu), id, false);
  if (entry == 0xFFFFFFFFu || !(entry & 0x80000000u)) return 0;
  entry = find(root + (entry & 0x7FFFFFFFu), 0, true);
  if (entry == 0xFFFFFFFFu || (entry & 0x80000000u)) return 0;
  if (size) *size = Rd32(root + entry + 4);
  return base + Rd32(root + entry);
}
}  // namespace

// A cursor file LoadImageA decoded (defined with the cursor code below).
const mfmtw::CursorImage* FileCursorImage(uint32_t handle);

// (hIcon, piconinfo)
HLE("user32.dll", GetIconInfo, 2) {
  using namespace recomp;
  using namespace recomp::hle;
  const uint32_t handle = uint32_t(Arg(c, 0)), info = uint32_t(Arg(c, 1));
  if (!info) return 0;
  bool cursor = (handle >> 16) == 1, icon = (handle >> 16) == 2;
  const uint32_t id = handle & 0xFFFF;
  uint32_t width = 32, height = 32, bpp = 1, hot_x = 0, hot_y = 0;
  if (const mfmtw::CursorImage* file = FileCursorImage(handle)) {
    icon = false;
    width = file->frames[0].width;
    height = file->frames[0].height;
    bpp = 32;
    hot_x = file->hot_x;
    hot_y = file->hot_y;
  } else if ((handle >> 16) == 4 && id < g_created_icons.size()) {
    const CreatedIcon& made = g_created_icons[id];
    icon = made.icon;
    width = made.width;
    height = made.height;
    bpp = made.bpp;
    hot_x = made.hot_x;
    hot_y = made.hot_y;
  } else if ((cursor || icon) && id < 0x7F00) {
    uint32_t group_size = 0;
    const uint32_t group = FindImageResource(cursor ? 12 : 14, id, &group_size);
    if (group && group_size >= 6 + 14 && Rd16(group + 4) > 0) {
      // First directory entry. Cursor: w, h (doubled), planes, bpp, bytes,
      // id. Icon: w (byte), h (byte), colors, reserved, planes, bpp, bytes, id.
      const uint32_t entry = group + 6;
      const uint32_t image_id = Rd16(entry + 12);
      if (cursor) {
        width = Rd16(entry);
        height = Rd16(entry + 2) / 2;
        bpp = Rd16(entry + 6);
        uint32_t data_size = 0;
        if (const uint32_t data = FindImageResource(1, image_id, &data_size); data && data_size >= 4) {
          hot_x = Rd16(data);
          hot_y = Rd16(data + 2);
        }
      } else {
        width = Rd8(entry) ? Rd8(entry) : 256;
        height = Rd8(entry + 1) ? Rd8(entry + 1) : 256;
        bpp = Rd16(entry + 6);
        hot_x = width / 2;
        hot_y = height / 2;
      }
    } else {
      WarnF("GetIconInfo(%08X): resource not found; using a 32x32 monochrome shape\n", handle);
    }
  }
  const bool color = bpp > 1;
  Wr32(info + 0, icon ? 1 : 0);
  Wr32(info + 4, hot_x);
  Wr32(info + 8, hot_y);
  Wr32(info + 12, NewPseudoBitmap(width, color ? height : height * 2, 1));
  Wr32(info + 16, color ? NewPseudoBitmap(width, height, bpp) : 0);
  return 1;
}

// (hgdiobj, cbBuffer, lpvObject): BITMAP for the bitmaps GetIconInfo made.
HLE("gdi32.dll", GetObjectA, 3) {
  using namespace recomp;
  using namespace recomp::hle;
  const uint32_t handle = uint32_t(Arg(c, 0)), size = uint32_t(Arg(c, 1)), out = uint32_t(Arg(c, 2));
  const uint32_t index = (handle - kPseudoBitmapBase) / 4;
  if (handle < kPseudoBitmapBase || (handle - kPseudoBitmapBase) % 4 || index >= g_pseudo_bitmaps.size()) {
    WarnF("GetObjectA(%08X): not a known GDI object\n", handle);
    return 0;
  }
  constexpr uint32_t kBitmapSize = 24;  // BITMAP
  if (!out) return kBitmapSize;
  if (size < kBitmapSize) return 0;
  const PseudoBitmap& b = g_pseudo_bitmaps[index];
  Wr32(out + 0, 0);                                         // bmType
  Wr32(out + 4, b.width);                                   // bmWidth
  Wr32(out + 8, b.height);                                  // bmHeight
  Wr32(out + 12, ((b.width * b.bits_per_pixel + 15) / 16) * 2);  // bmWidthBytes
  Wr16(out + 16, 1);                                        // bmPlanes
  Wr16(out + 18, uint16_t(b.bits_per_pixel));               // bmBitsPixel
  Wr32(out + 20, 0);                                        // bmBits
  return kBitmapSize;
}

// ---- Cursor handle bookkeeping (no GDI drawing; the visible cursor is
// SDL's). medieval2.exe's f_00C67050 builds cursors with CreateBitmap +
// SetDIBits + CreateIconIndirect; f_00C684B0 and others destroy them and
// query the current one (GetCursor). Bitmaps are pseudo handles that only
// answer GetObjectA; created cursors are 0x0004xxxx handles GetIconInfo
// answers from what CreateIconIndirect was given. The cursor images are not
// displayed (SDL keeps the system arrow): a known visual gap.
namespace {
uint32_t g_current_cursor = 0;

const PseudoBitmap* PseudoBitmapOf(uint32_t handle) {
  if (handle < kPseudoBitmapBase || (handle - kPseudoBitmapBase) % 4) return nullptr;
  const uint32_t index = (handle - kPseudoBitmapBase) / 4;
  return index < g_pseudo_bitmaps.size() ? &g_pseudo_bitmaps[index] : nullptr;
}
}  // namespace

// (nWidth, nHeight, nPlanes, nBitCount, lpBits)
HLE("gdi32.dll", CreateBitmap, 5) {
  using recomp::hle::Arg;
  const uint32_t width = uint32_t(Arg(c, 0)), height = uint32_t(Arg(c, 1));
  const uint32_t bpp = uint32_t(Arg(c, 2)) * uint32_t(Arg(c, 3));
  if (!width || !height) return 0;
  return NewPseudoBitmap(width, height, bpp ? bpp : 1);
}

// (hdc, hbm, start, cLines, lpBits, lpbmi, ColorUse): pixels are not kept.
HLE("gdi32.dll", SetDIBits, 7) {
  using recomp::hle::Arg;
  return PseudoBitmapOf(uint32_t(Arg(c, 1))) ? uint32_t(Arg(c, 3)) : 0u;
}

// (piconinfo)
HLE("user32.dll", CreateIconIndirect, 1) {
  using namespace recomp;
  using namespace recomp::hle;
  const uint32_t info = uint32_t(Arg(c, 0));
  if (!info) return 0;
  const PseudoBitmap* mask = PseudoBitmapOf(Rd32(info + 12));
  const PseudoBitmap* color = PseudoBitmapOf(Rd32(info + 16));
  if (!mask && !color) {
    WarnF("CreateIconIndirect: unknown bitmaps %08X/%08X\n", Rd32(info + 12), Rd32(info + 16));
    return 0;
  }
  CreatedIcon icon{};
  icon.icon = Rd32(info) != 0;
  icon.hot_x = Rd32(info + 4);
  icon.hot_y = Rd32(info + 8);
  icon.width = color ? color->width : mask->width;
  icon.height = color ? color->height : mask->height / 2;
  icon.bpp = color ? color->bits_per_pixel : 1;
  if (icon.icon) icon.hot_x = icon.width / 2, icon.hot_y = icon.height / 2;
  g_created_icons.push_back(icon);
  return 0x00040000u | uint32_t(g_created_icons.size() - 1);
}

HLE("user32.dll", DestroyCursor, 1) { return 1; }

// ---- The game's own cursor files as the host cursor ------------------------
// medieval2.exe loads data/cursors/*.cur|.ani with LoadImageA
// (LR_LOADFROMFILE; TESTW overrides arrow, pressed, enabled, sandwatch...)
// and switches them with SetCursor, relying on Windows to draw them. Here
// they are decoded (src/cursor_files.cpp) and shown as the SDL/macOS cursor,
// animated ones as SDL animated cursors, scaled by how much larger the game's
// screen is shown than its resolution (so the cursor keeps the proportion it
// has on Windows). SetCursor(NULL) hides the cursor, as on Windows; handles
// that are not cursor files show the system arrow.
namespace {
struct FileCursor {
  mfmtw::CursorImage image;
  SDL_Cursor* sdl = nullptr;
  int scale_percent = 0;  // the scale `sdl` was made at
};
std::map<uint32_t, FileCursor> g_file_cursors;
uint32_t g_next_image_handle = 0x00030000u;  // upstream LoadImageA's numbering

// The game screen's on-screen scale: window height / the game's screen
// height (GetSystemMetrics(SM_CYSCREEN) as the game sees it).
int CursorScalePercent(recomp::Ctx& c) {
  SDL_Window* window = SDL_GetMouseFocus();
  if (!window) window = SDL_GetKeyboardFocus();
  int ww = 0, wh = 0;
  if (!window || !SDL_GetWindowSize(window, &ww, &wh) || wh <= 0) return 100;
  const uint32_t screen_h =
      uint32_t(recomp::CallGuest(c, recomp::hle::ThunkFor("user32.dll", "GetSystemMetrics"), {1}));
  if (!screen_h) return 100;
  return std::clamp(int(std::lround(100.0 * wh / screen_h)), 100, 400);
}

SDL_Surface* FrameSurface(const mfmtw::CursorFrame& f, int scale_percent) {
  SDL_Surface* src = SDL_CreateSurface(int(f.width), int(f.height), SDL_PIXELFORMAT_RGBA32);
  if (!src) return nullptr;
  for (uint32_t y = 0; y < f.height; ++y)
    std::memcpy(static_cast<uint8_t*>(src->pixels) + size_t(y) * size_t(src->pitch),
                f.rgba.data() + size_t(y) * f.width * 4, size_t(f.width) * 4);
  if (scale_percent == 100) return src;
  SDL_Surface* scaled = SDL_ScaleSurface(src, int(f.width) * scale_percent / 100,
                                         int(f.height) * scale_percent / 100, SDL_SCALEMODE_LINEAR);
  SDL_DestroySurface(src);
  return scaled;
}

SDL_Cursor* MakeSdlCursor(const mfmtw::CursorImage& image, int scale_percent) {
  const int hx = int(image.hot_x) * scale_percent / 100, hy = int(image.hot_y) * scale_percent / 100;
  std::vector<SDL_CursorFrameInfo> frames;
  for (const mfmtw::CursorFrame& f : image.frames) {
    SDL_Surface* surface = FrameSurface(f, scale_percent);
    if (!surface) break;
    frames.push_back({surface, f.duration_ms});
  }
  SDL_Cursor* cursor = nullptr;
  if (frames.size() == image.frames.size() && !frames.empty())
    cursor = frames.size() == 1 ? SDL_CreateColorCursor(frames[0].surface, hx, hy)
                                : SDL_CreateAnimatedCursor(frames.data(), int(frames.size()), hx, hy);
  for (SDL_CursorFrameInfo& f : frames) SDL_DestroySurface(f.surface);
  if (!cursor) recomp::WarnF("cursor: SDL cursor not created: %s\n", SDL_GetError());
  return cursor;
}

void ShowGameCursor(recomp::Ctx& c, uint32_t handle) {
  if (!(SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO)) return;
  if (!handle) {
    SDL_HideCursor();
    return;
  }
  SDL_Cursor* cursor = SDL_GetDefaultCursor();
  auto it = g_file_cursors.find(handle);
  if (it != g_file_cursors.end()) {
    const int scale = CursorScalePercent(c);
    if (!it->second.sdl || it->second.scale_percent != scale) {
      if (it->second.sdl) SDL_DestroyCursor(it->second.sdl);
      it->second.sdl = MakeSdlCursor(it->second.image, scale);
      it->second.scale_percent = scale;
    }
    if (it->second.sdl) cursor = it->second.sdl;
  }
  if (cursor && SDL_GetCursor() != cursor) SDL_SetCursor(cursor);
  SDL_ShowCursor();
}
}  // namespace

const mfmtw::CursorImage* FileCursorImage(uint32_t handle) {
  auto it = g_file_cursors.find(handle);
  return it == g_file_cursors.end() || it->second.image.frames.empty() ? nullptr : &it->second.image;
}

// (hCursor): the previous cursor, as Windows returns it.
HLE("user32.dll", SetCursor, 1) {
  const uint32_t old = g_current_cursor;
  g_current_cursor = uint32_t(recomp::hle::Arg(c, 0));
  ShowGameCursor(c, g_current_cursor);
  return old;
}
HLE("user32.dll", GetCursor, 0) { return g_current_cursor; }

// (hInst, name, type, cx, cy, fuLoad): upstream's LoadImageA (opaque
// handles; a file must exist), plus decoding cursor and icon files.
HLE("user32.dll", LoadImageA, 6) {
  using namespace recomp;
  using namespace recomp::hle;
  const uint32_t name = uint32_t(Arg(c, 1)), type = uint32_t(Arg(c, 2)), flags = uint32_t(Arg(c, 5));
  if (flags & 0x10) {  // LR_LOADFROMFILE
    const std::string guest_path = GStr(name);
    const std::string path = HostPath(guest_path);
    struct stat st;
    if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
      SetLastError(2);  // ERROR_FILE_NOT_FOUND
      return 0;
    }
    const uint32_t handle = g_next_image_handle += 0x10;
    if (type == 1 || type == 2) {  // IMAGE_ICON, IMAGE_CURSOR
      std::ifstream in(path, std::ios::binary);
      const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
      FileCursor cursor;
      std::string error;
      if (mfmtw::DecodeCursorFile(bytes, &cursor.image, &error))
        g_file_cursors[handle] = std::move(cursor);
      else
        WarnF("LoadImageA(%s): cursor not decoded (%s); the system arrow stands in\n",
              guest_path.c_str(), error.c_str());
    }
    return handle;
  }
  if (type == 1) return 0x00020000u | (name & 0xFFFF);
  if (type == 2) return 0x00010000u | (name & 0xFFFF);
  WarnF("LoadImageA: bitmap resource %X not read; returning a handle\n", name);
  return g_next_image_handle += 0x10;
}

// (hInstance, uID, lpBuffer, cchBufferMax) from the main image's RT_STRING
// tables: block uID / 16 + 1 holds 16 counted UTF-16 strings.
HLE("user32.dll", LoadStringA, 4) {
  using namespace recomp;
  using namespace recomp::hle;
  const uint32_t id = uint32_t(Arg(c, 1)), buffer = uint32_t(Arg(c, 2)), max = uint32_t(Arg(c, 3));
  if (!buffer || !max) return 0;
  Wr8(buffer, 0);
  uint32_t size = 0;
  uint32_t p = FindImageResource(6, id / 16 + 1, &size);
  if (!p) return 0;
  const uint32_t end = p + size;
  for (uint32_t k = 0; k < id % 16 && p + 2 <= end; ++k) p += 2 + 2 * Rd16(p);
  if (p + 2 > end) return 0;
  std::u16string text;
  for (uint32_t k = 0, n = Rd16(p); k < n; ++k) text.push_back(char16_t(Rd16(p + 2 + 2 * k)));
  std::string narrow = win32::Narrow(text);
  if (narrow.size() > max - 1) narrow.resize(max - 1);
  for (size_t k = 0; k < narrow.size(); ++k) Wr8(buffer + uint32_t(k), uint8_t(narrow[k]));
  Wr8(buffer + uint32_t(narrow.size()), 0);
  return uint32_t(narrow.size());
}

// (pOut, pM): D3DX's rotation-matrix-to-quaternion (as Wine implements it).
HLE("d3dx9_30.dll", D3DXQuaternionRotationMatrix, 2) {
  using recomp::hle::Arg;
  const uint32_t out = uint32_t(Arg(c, 0));
  const Matrix m = ReadMatrix(uint32_t(Arg(c, 1)));
  auto at = [&](int row, int col) { return m[size_t(row * 4 + col)]; };
  float q[4];  // x, y, z, w
  const float trace = at(0, 0) + at(1, 1) + at(2, 2) + 1.0f;
  if (trace > 1.0f) {
    const float s = 2.0f * std::sqrt(trace);
    q[0] = (at(1, 2) - at(2, 1)) / s;
    q[1] = (at(2, 0) - at(0, 2)) / s;
    q[2] = (at(0, 1) - at(1, 0)) / s;
    q[3] = 0.25f * s;
  } else {
    int maxi = 0;
    for (int i = 1; i < 3; ++i)
      if (at(i, i) > at(maxi, maxi)) maxi = i;
    float s;
    switch (maxi) {
      case 0:
        s = 2.0f * std::sqrt(1.0f + at(0, 0) - at(1, 1) - at(2, 2));
        q[0] = 0.25f * s;
        q[1] = (at(0, 1) + at(1, 0)) / s;
        q[2] = (at(0, 2) + at(2, 0)) / s;
        q[3] = (at(1, 2) - at(2, 1)) / s;
        break;
      case 1:
        s = 2.0f * std::sqrt(1.0f + at(1, 1) - at(0, 0) - at(2, 2));
        q[0] = (at(0, 1) + at(1, 0)) / s;
        q[1] = 0.25f * s;
        q[2] = (at(1, 2) + at(2, 1)) / s;
        q[3] = (at(2, 0) - at(0, 2)) / s;
        break;
      default:
        s = 2.0f * std::sqrt(1.0f + at(2, 2) - at(0, 0) - at(1, 1));
        q[0] = (at(0, 2) + at(2, 0)) / s;
        q[1] = (at(1, 2) + at(2, 1)) / s;
        q[2] = 0.25f * s;
        q[3] = (at(0, 1) - at(1, 0)) / s;
        break;
    }
  }
  std::memcpy(recomp::GPtr(out), q, sizeof q);
  return out;
}

// ---- D3DXLoadSurfaceFromSurface (d3dx9_30) ---------------------------------
// medieval2.exe's f_00F0FD50 copies a sub-rectangle between surfaces with
// D3DX_FILTER_NONE and no palettes. Implemented over the surfaces' own COM
// methods (GetDesc, LockRect, UnlockRect): equal-size rectangles of one
// format copy as bytes (block-compressed formats by 4x4 blocks); other
// uncompressed formats in the table below convert through A8R8G8B8, with
// the colour key applied. Different sizes: an exact 2:1 reduction averages
// 2x2 blocks (BOX/LINEAR/TRIANGLE filters), anything else samples the
// nearest pixel (warned once). Unknown formats fail with D3DERR_INVALIDCALL
// and a warning naming them.
namespace {
constexpr uint32_t kD3dOk = 0, kD3dErrInvalidCall = 0x8876086Cu;

uint32_t CallSurface(recomp::Ctx& c, const char* method, std::initializer_list<uint64_t> args) {
  return uint32_t(recomp::CallGuest(c, recomp::hle::ThunkFor("d3d9.dll", method), args));
}

uint32_t BytesPerPixel(uint32_t format) {
  switch (format) {
    case 21: case 22: case 32: case 33: return 4;             // A8R8G8B8, X8R8G8B8, A8B8G8R8, X8B8G8R8
    case 20: return 3;                                      // R8G8B8
    case 23: case 24: case 25: case 26: case 30: return 2;  // R5G6B5, X1R5G5B5, A1R5G5B5, A4R4G4B4, X4R4G4B4
    case 51: return 2;                                      // A8L8
    case 28: case 50: return 1;                             // A8, L8
    default: return 0;
  }
}

// Bytes per 4x4 block of a block-compressed format, else 0.
uint32_t BlockBytes(uint32_t format) {
  switch (format) {
    case 0x31545844u: return 8;                      // DXT1
    case 0x32545844u: case 0x33545844u:              // DXT2, DXT3
    case 0x34545844u: case 0x35545844u: return 16;   // DXT4, DXT5
    default: return 0;
  }
}

uint32_t Expand(uint32_t v, uint32_t bits) { return (v << (8 - bits)) | (v >> (2 * bits - 8)); }

uint32_t ToArgb(const uint8_t* p, uint32_t format) {
  uint32_t v;
  switch (format) {
    case 21: return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24;
    case 20: return p[0] | p[1] << 8 | p[2] << 16 | 0xFF000000u;
    case 22: return p[0] | p[1] << 8 | p[2] << 16 | 0xFF000000u;
    case 23:
      v = p[0] | p[1] << 8;
      return 0xFF000000u | Expand(v >> 11, 5) << 16 | Expand((v >> 5) & 63, 6) << 8 | Expand(v & 31, 5);
    case 24: case 25:
      v = p[0] | p[1] << 8;
      return ((format == 24 || (v & 0x8000)) ? 0xFF000000u : 0) | Expand((v >> 10) & 31, 5) << 16 |
             Expand((v >> 5) & 31, 5) << 8 | Expand(v & 31, 5);
    case 26:
      v = p[0] | p[1] << 8;
      return (((v >> 12) & 15) * 17) << 24 | (((v >> 8) & 15) * 17) << 16 | (((v >> 4) & 15) * 17) << 8 |
             (v & 15) * 17;
    case 30:
      v = p[0] | p[1] << 8;
      return 0xFF000000u | (((v >> 8) & 15) * 17) << 16 | (((v >> 4) & 15) * 17) << 8 | (v & 15) * 17;
    case 32: return p[2] | p[1] << 8 | p[0] << 16 | uint32_t(p[3]) << 24;
    case 33: return p[2] | p[1] << 8 | p[0] << 16 | 0xFF000000u;
    case 28: return uint32_t(p[0]) << 24;
    case 50: return 0xFF000000u | p[0] << 16 | p[0] << 8 | p[0];
    case 51: return uint32_t(p[1]) << 24 | p[0] << 16 | p[0] << 8 | p[0];
    default: return 0;
  }
}

void FromArgb(uint32_t argb, uint8_t* p, uint32_t format) {
  const uint32_t a = argb >> 24, r = (argb >> 16) & 255, g = (argb >> 8) & 255, b = argb & 255;
  uint32_t v;
  switch (format) {
    case 21: case 22: p[0] = uint8_t(b); p[1] = uint8_t(g); p[2] = uint8_t(r); p[3] = uint8_t(format == 21 ? a : 255); return;
    case 20: p[0] = uint8_t(b); p[1] = uint8_t(g); p[2] = uint8_t(r); return;
    case 23: v = (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3); break;
    case 24: v = 0x8000 | (r >> 3) << 10 | (g >> 3) << 5 | (b >> 3); break;
    case 25: v = (a >= 128 ? 0x8000 : 0) | (r >> 3) << 10 | (g >> 3) << 5 | (b >> 3); break;
    case 26: v = (a >> 4) << 12 | (r >> 4) << 8 | (g >> 4) << 4 | (b >> 4); break;
    case 30: v = 0xF000 | (r >> 4) << 8 | (g >> 4) << 4 | (b >> 4); break;
    case 32: case 33: p[0] = uint8_t(r); p[1] = uint8_t(g); p[2] = uint8_t(b); p[3] = uint8_t(format == 32 ? a : 255); return;
    case 28: p[0] = uint8_t(a); return;
    case 50: p[0] = uint8_t((r * 77 + g * 150 + b * 29) >> 8); return;
    case 51: p[0] = uint8_t((r * 77 + g * 150 + b * 29) >> 8); p[1] = uint8_t(a); return;
    default: return;
  }
  p[0] = uint8_t(v);
  p[1] = uint8_t(v >> 8);
}

void DecodeDxtColorBlock(const uint8_t* b, uint32_t out[16], bool dxt1) {
  const uint32_t c0 = b[0] | b[1] << 8, c1 = b[2] | b[3] << 8;
  uint32_t pal[4][4];  // r, g, b, a
  for (int i = 0; i < 2; ++i) {
    const uint32_t c = i ? c1 : c0;
    pal[i][0] = ((c >> 11) & 31) * 255 / 31;
    pal[i][1] = ((c >> 5) & 63) * 255 / 63;
    pal[i][2] = (c & 31) * 255 / 31;
    pal[i][3] = 255;
  }
  if (!dxt1 || c0 > c1) {
    for (int k = 0; k < 3; ++k) {
      pal[2][k] = (2 * pal[0][k] + pal[1][k]) / 3;
      pal[3][k] = (pal[0][k] + 2 * pal[1][k]) / 3;
    }
    pal[2][3] = pal[3][3] = 255;
  } else {
    for (int k = 0; k < 3; ++k) {
      pal[2][k] = (pal[0][k] + pal[1][k]) / 2;
      pal[3][k] = 0;
    }
    pal[2][3] = 255;
    pal[3][3] = 0;
  }
  const uint32_t idx = b[4] | b[5] << 8 | b[6] << 16 | uint32_t(b[7]) << 24;
  for (int i = 0; i < 16; ++i) {
    const uint32_t* p = pal[(idx >> (2 * i)) & 3];
    out[i] = p[3] << 24 | p[0] << 16 | p[1] << 8 | p[2];
  }
}

void DecodeDxtSurface(const uint8_t* src, uint32_t pitch, uint32_t format, uint32_t w, uint32_t h, uint32_t* out) {
  const bool dxt1 = format == 0x31545844u;
  const bool explicit_alpha = format == 0x32545844u || format == 0x33545844u;
  const uint32_t bw = (w + 3) / 4, bh = (h + 3) / 4, bsize = dxt1 ? 8 : 16;
  for (uint32_t by = 0; by < bh; ++by) {
    for (uint32_t bx = 0; bx < bw; ++bx) {
      const uint8_t* b = src + size_t(by) * pitch + size_t(bx) * bsize;
      uint32_t px[16];
      if (dxt1) {
        DecodeDxtColorBlock(b, px, true);
      } else {
        DecodeDxtColorBlock(b + 8, px, false);
        uint32_t a[16];
        if (explicit_alpha) {
          for (int i = 0; i < 16; ++i) a[i] = ((b[i / 2] >> (4 * (i & 1))) & 15) * 17;
        } else {
          uint32_t pal[8] = {b[0], b[1]};
          if (pal[0] > pal[1]) {
            for (int k = 1; k < 7; ++k) pal[k + 1] = ((7 - k) * pal[0] + k * pal[1]) / 7;
          } else {
            for (int k = 1; k < 5; ++k) pal[k + 1] = ((5 - k) * pal[0] + k * pal[1]) / 5;
            pal[6] = 0;
            pal[7] = 255;
          }
          uint64_t bits = 0;
          for (int k = 0; k < 6; ++k) bits |= uint64_t(b[2 + k]) << (8 * k);
          for (int i = 0; i < 16; ++i) a[i] = pal[(bits >> (3 * i)) & 7];
        }
        for (int i = 0; i < 16; ++i) px[i] = (px[i] & 0x00FFFFFFu) | a[i] << 24;
      }
      for (uint32_t y = 0; y < 4 && by * 4 + y < h; ++y)
        for (uint32_t x = 0; x < 4 && bx * 4 + x < w; ++x)
          out[size_t(by * 4 + y) * w + bx * 4 + x] = px[y * 4 + x];
    }
  }
}

void EncodeDxtColorBlock(const uint32_t px[16], uint8_t* b, bool dxt1) {
  bool has_trans = false, has_opaque = false;
  uint32_t r_min = 255, g_min = 255, b_min = 255;
  uint32_t r_max = 0, g_max = 0, b_max = 0;
  for (int i = 0; i < 16; ++i) {
    const uint32_t a = px[i] >> 24;
    if (dxt1 && a < 128) {
      has_trans = true;
      continue;
    }
    has_opaque = true;
    const uint32_t r = (px[i] >> 16) & 255, g = (px[i] >> 8) & 255, bl = px[i] & 255;
    r_min = std::min(r_min, r); g_min = std::min(g_min, g); b_min = std::min(b_min, bl);
    r_max = std::max(r_max, r); g_max = std::max(g_max, g); b_max = std::max(b_max, bl);
  }
  if (!has_opaque) {
    std::memset(b, 0, 4);
    b[4] = b[5] = b[6] = b[7] = 0xFF;
    return;
  }
  const uint16_t c_min = uint16_t(((r_min >> 3) << 11) | ((g_min >> 2) << 5) | (b_min >> 3));
  const uint16_t c_max = uint16_t(((r_max >> 3) << 11) | ((g_max >> 2) << 5) | (b_max >> 3));
  const uint16_t c0 = has_trans ? c_min : c_max;
  const uint16_t c1 = has_trans ? c_max : c_min;
  b[0] = uint8_t(c0);
  b[1] = uint8_t(c0 >> 8);
  b[2] = uint8_t(c1);
  b[3] = uint8_t(c1 >> 8);

  int pal[4][3];
  for (int i = 0; i < 2; ++i) {
    const uint32_t c = i ? c1 : c0;
    pal[i][0] = int(((c >> 11) & 31) * 255 / 31);
    pal[i][1] = int(((c >> 5) & 63) * 255 / 63);
    pal[i][2] = int((c & 31) * 255 / 31);
  }
  const int n_opaque = (dxt1 && c0 <= c1) ? 3 : 4;
  if (!dxt1 || c0 > c1) {
    for (int k = 0; k < 3; ++k) {
      pal[2][k] = (2 * pal[0][k] + pal[1][k]) / 3;
      pal[3][k] = (pal[0][k] + 2 * pal[1][k]) / 3;
    }
  } else {
    for (int k = 0; k < 3; ++k) pal[2][k] = (pal[0][k] + pal[1][k]) / 2;
  }
  uint32_t idx = 0;
  for (int i = 0; i < 16; ++i) {
    if (dxt1 && (px[i] >> 24) < 128) {
      idx |= 3u << (2 * i);
      continue;
    }
    const int r = int((px[i] >> 16) & 255), g = int((px[i] >> 8) & 255), bl = int(px[i] & 255);
    int best = 0;
    uint32_t best_err = ~0u;
    for (int k = 0; k < n_opaque; ++k) {
      const int dr = r - pal[k][0], dg = g - pal[k][1], db = bl - pal[k][2];
      const uint32_t err = uint32_t(dr * dr + dg * dg + db * db);
      if (err < best_err) {
        best_err = err;
        best = k;
      }
    }
    idx |= uint32_t(best) << (2 * i);
  }
  b[4] = uint8_t(idx);
  b[5] = uint8_t(idx >> 8);
  b[6] = uint8_t(idx >> 16);
  b[7] = uint8_t(idx >> 24);
}

void EncodeDxtAlphaBlock3(const uint32_t px[16], uint8_t* b) {
  std::memset(b, 0, 8);
  for (int i = 0; i < 16; ++i) {
    const uint32_t q = (((px[i] >> 24) & 255) * 15 + 127) / 255;
    b[i / 2] |= uint8_t(q << (4 * (i & 1)));
  }
}

void EncodeDxtAlphaBlock5(const uint32_t px[16], uint8_t* b) {
  uint32_t a_min = 255, a_max = 0;
  for (int i = 0; i < 16; ++i) {
    const uint32_t a = px[i] >> 24;
    a_min = std::min(a_min, a);
    a_max = std::max(a_max, a);
  }
  b[0] = uint8_t(a_max);
  b[1] = uint8_t(a_min);
  uint64_t bits = 0;
  if (a_max > a_min) {
    int pal[8] = {int(a_max), int(a_min)};
    for (int k = 1; k < 7; ++k) pal[k + 1] = ((7 - k) * int(a_max) + k * int(a_min)) / 7;
    for (int i = 0; i < 16; ++i) {
      const int a = int(px[i] >> 24);
      int best = 0, best_err = 256;
      for (int k = 0; k < 8; ++k) {
        const int err = std::abs(a - pal[k]);
        if (err < best_err) {
          best_err = err;
          best = k;
        }
      }
      bits |= uint64_t(best) << (3 * i);
    }
  }
  for (int k = 0; k < 6; ++k) b[2 + k] = uint8_t(bits >> (8 * k));
}

void EncodeDxtSurface(const uint32_t* argb, uint32_t w, uint32_t h, uint8_t* dst, uint32_t pitch, uint32_t format) {
  const bool dxt1 = format == 0x31545844u;
  const bool explicit_alpha = format == 0x32545844u || format == 0x33545844u;
  const uint32_t bw = (w + 3) / 4, bh = (h + 3) / 4, bsize = dxt1 ? 8 : 16;
  for (uint32_t by = 0; by < bh; ++by) {
    for (uint32_t bx = 0; bx < bw; ++bx) {
      uint32_t px[16];
      for (uint32_t y = 0; y < 4; ++y) {
        const uint32_t sy = std::min(by * 4 + y, h - 1);
        for (uint32_t x = 0; x < 4; ++x) {
          const uint32_t sx = std::min(bx * 4 + x, w - 1);
          px[y * 4 + x] = argb[size_t(sy) * w + sx];
        }
      }
      uint8_t* b = dst + size_t(by) * pitch + size_t(bx) * bsize;
      if (dxt1) {
        EncodeDxtColorBlock(px, b, true);
      } else {
        if (explicit_alpha) EncodeDxtAlphaBlock3(px, b);
        else EncodeDxtAlphaBlock5(px, b);
        EncodeDxtColorBlock(px, b + 8, false);
      }
    }
  }
}

struct SurfaceInfo {
  uint32_t format = 0, width = 0, height = 0;
  int32_t left = 0, top = 0, right = 0, bottom = 0;
};

bool ReadSurfaceInfo(recomp::Ctx& c, uint32_t surface, uint32_t rect, uint32_t scratch, SurfaceInfo* out) {
  using recomp::Rd32;
  if (CallSurface(c, "IDirect3DSurface9::GetDesc", {surface, scratch}) != kD3dOk) return false;
  out->format = Rd32(scratch);
  out->width = Rd32(scratch + 24);
  out->height = Rd32(scratch + 28);
  if (rect) {
    out->left = int32_t(Rd32(rect));
    out->top = int32_t(Rd32(rect + 4));
    out->right = int32_t(Rd32(rect + 8));
    out->bottom = int32_t(Rd32(rect + 12));
  } else {
    out->right = int32_t(out->width);
    out->bottom = int32_t(out->height);
  }
  return out->left >= 0 && out->top >= 0 && out->left < out->right && out->top < out->bottom &&
         uint32_t(out->right) <= out->width && uint32_t(out->bottom) <= out->height;
}

bool CopySurfaceBits(uint8_t* dbits, uint32_t dpitch, uint32_t dformat, uint32_t dw, uint32_t dh,
                     const uint8_t* sbits, uint32_t spitch, uint32_t sformat, uint32_t sw, uint32_t sh,
                     uint32_t filter, uint32_t color_key) {
  const uint32_t sblock = BlockBytes(sformat), dblock = BlockBytes(dformat);
  const uint32_t sbpp = BytesPerPixel(sformat), dbpp = BytesPerPixel(dformat);
  const bool same = dformat == sformat && dw == sw && dh == sh;
  const bool convertible = (dbpp || dblock) && (sbpp || sblock);
  if (!(same && (sblock || sbpp)) && !convertible) {
    recomp::WarnF("D3DXLoadSurface: format %08X -> %08X (%ux%u -> %ux%u) not supported\n", sformat, dformat, sw,
                  sh, dw, dh);
    return false;
  }
  if (same && sblock && !color_key) {
    const uint32_t rows = (sh + 3) / 4, row_bytes = (sw + 3) / 4 * sblock;
    for (uint32_t y = 0; y < rows; ++y) std::memcpy(dbits + y * dpitch, sbits + y * spitch, row_bytes);
    return true;
  }
  if (same && !color_key) {
    const uint32_t row_bytes = sw * sbpp;
    for (uint32_t y = 0; y < sh; ++y) std::memcpy(dbits + y * dpitch, sbits + y * spitch, row_bytes);
    return true;
  }
  const bool halve = dw * 2 == sw && dh * 2 == sh && filter >= 3;  // BOX 5, LINEAR 3, TRIANGLE 4
  if (!(dw == sw && dh == sh) && !halve) {
    static bool warned = false;
    if (!warned) recomp::WarnF("D3DXLoadSurface: %ux%u -> %ux%u resampled with nearest pixels\n", sw, sh, dw, dh);
    warned = true;
  }
  std::vector<uint32_t> src_argb;
  if (sblock) {
    src_argb.resize(size_t(sw) * sh);
    DecodeDxtSurface(sbits, spitch, sformat, sw, sh, src_argb.data());
  }
  std::vector<uint32_t> dst_argb;
  if (dblock) dst_argb.resize(size_t(dw) * dh);
  auto read = [&](uint32_t x, uint32_t y) {
    uint32_t v = sblock ? src_argb[size_t(y) * sw + x] : ToArgb(sbits + y * spitch + x * sbpp, sformat);
    if (color_key && v == color_key) v = 0;
    return v;
  };
  for (uint32_t y = 0; y < dh; ++y)
    for (uint32_t x = 0; x < dw; ++x) {
      uint32_t v;
      if (halve) {
        uint32_t px[4] = {read(2 * x, 2 * y), read(2 * x + 1, 2 * y), read(2 * x, 2 * y + 1),
                          read(2 * x + 1, 2 * y + 1)};
        v = 0;
        for (int ch = 0; ch < 32; ch += 8) {
          uint32_t sum = 0;
          for (uint32_t p : px) sum += (p >> ch) & 255;
          v |= ((sum + 2) / 4) << ch;
        }
      } else {
        v = read(x * sw / dw, y * sh / dh);
      }
      if (dblock) dst_argb[size_t(y) * dw + x] = v;
      else FromArgb(v, dbits + y * dpitch + x * dbpp, dformat);
    }
  if (dblock) EncodeDxtSurface(dst_argb.data(), dw, dh, dbits, dpitch, dformat);
  return true;
}
}  // namespace

// (pDestSurface, pDestPalette, pDestRect, pSrcSurface, pSrcPalette,
//  pSrcRect, Filter, ColorKey)
HLE("d3dx9_30.dll", D3DXLoadSurfaceFromSurface, 8) {
  using namespace recomp;
  using namespace recomp::hle;
  const uint32_t dst = uint32_t(Arg(c, 0)), dst_rect = uint32_t(Arg(c, 2));
  const uint32_t src = uint32_t(Arg(c, 3)), src_rect = uint32_t(Arg(c, 5));
  const uint32_t filter = uint32_t(Arg(c, 6)) & 0xFF, color_key = uint32_t(Arg(c, 7));
  if (!dst || !src) return kD3dErrInvalidCall;
  if (Arg(c, 1) || Arg(c, 4)) WarnF("D3DXLoadSurfaceFromSurface: palettes are ignored\n");
  const uint32_t scratch = HeapAllocProcess(64, true);
  SurfaceInfo d, s;
  uint32_t result = kD3dErrInvalidCall;
  if (ReadSurfaceInfo(c, dst, dst_rect, scratch, &d) && ReadSurfaceInfo(c, src, src_rect, scratch + 32, &s)) {
    const uint32_t dw = uint32_t(d.right - d.left), dh = uint32_t(d.bottom - d.top);
    const uint32_t sw = uint32_t(s.right - s.left), sh = uint32_t(s.bottom - s.top);
    // Lock both: D3DLOCKED_RECT {Pitch, pBits} at scratch+48 / scratch+56,
    // the source read-only (D3DLOCK_READONLY 0x10).
    const uint32_t dl = scratch + 48, sl = scratch + 56;
    if (CallSurface(c, "IDirect3DSurface9::LockRect", {src, sl, src_rect, 0x10}) == kD3dOk) {
      if (CallSurface(c, "IDirect3DSurface9::LockRect", {dst, dl, dst_rect, 0}) == kD3dOk) {
        const uint32_t dpitch = Rd32(dl), spitch = Rd32(sl);
        uint8_t* dbits = static_cast<uint8_t*>(GPtr(Rd32(dl + 4)));
        const uint8_t* sbits = static_cast<const uint8_t*>(GPtr(Rd32(sl + 4)));
        if (CopySurfaceBits(dbits, dpitch, d.format, dw, dh, sbits, spitch, s.format, sw, sh, filter, color_key))
          result = kD3dOk;
        CallSurface(c, "IDirect3DSurface9::UnlockRect", {dst});
      }
      CallSurface(c, "IDirect3DSurface9::UnlockRect", {src});
    }
  } else {
    WarnF("D3DXLoadSurfaceFromSurface: bad surfaces or rectangles\n");
  }
  HeapFreeProcess(scratch);
  return result;
}

// ---- Engine-wide safe Win32 / D3DX9 / WinSock / DbgHelp / AVI / VfW shims ----

HLE("d3dx9_30.dll", D3DXCreateRenderToSurface, 7) {
  const uint32_t pp_out = uint32_t(recomp::hle::Arg(c, 6));
  if (pp_out) recomp::Wr32(pp_out, 0u);
  static std::atomic<bool> warned{false};
  if (!warned.exchange(true))
    recomp::WarnF("d3dx9_30.dll!D3DXCreateRenderToSurface: not implemented (returning E_NOTIMPL)\n");
  return 0x80004001u;  // E_NOTIMPL
}

HLE("d3dx9_30.dll", D3DXSaveTextureToFileA, 4) {
  static std::atomic<bool> warned{false};
  if (!warned.exchange(true))
    recomp::WarnF("d3dx9_30.dll!D3DXSaveTextureToFileA: not implemented (returning E_NOTIMPL)\n");
  return 0x80004001u;
}

HLE("user32.dll", GetWindowDC, 1) {
  return recomp::CallGuest(c, recomp::hle::ThunkFor("user32.dll", "GetDC"),
                           {recomp::hle::Arg(c, 0)});
}

HLE("gdi32.dll", BitBlt, 9) { return 1; }

HLE_NAMED("msvfw32.dll", "#2", VideoForWindowsVersion, 0) {
  // VideoForWindowsVersion(): major.minor in high word (>= 0x010A required by M2TW).
  return 0x040003B6u;
}

// Offline WinSock 1.1 ordinal stubs (TCP/UDP socket creation fails cleanly).
HLE_NAMED("wsock32.dll", "#2", wsock_bind, 3) { return 0xFFFFFFFFu; }
HLE_NAMED("wsock32.dll", "#3", wsock_closesocket, 1) { return 0; }
HLE_NAMED("wsock32.dll", "#16", wsock_recv, 4) { return 0xFFFFFFFFu; }
HLE_NAMED("wsock32.dll", "#17", wsock_recvfrom, 6) { return 0xFFFFFFFFu; }
HLE_NAMED("wsock32.dll", "#18", wsock_select, 5) { return 0xFFFFFFFFu; }
HLE_NAMED("wsock32.dll", "#20", wsock_sendto, 6) { return 0xFFFFFFFFu; }
HLE_NAMED("wsock32.dll", "#21", wsock_setsockopt, 5) { return 0xFFFFFFFFu; }
HLE_NAMED("wsock32.dll", "#23", wsock_socket, 3) { return 0xFFFFFFFFu; }
HLE_NAMED("wsock32.dll", "#111", wsock_WSAGetLastError, 0) { return 10050u; }  // WSAENETDOWN

// Video recording (avifil32.dll): safe failure stubs.
HLE("avifil32.dll", AVIFileInit, 0) { return 0; }
HLE("avifil32.dll", AVIFileRelease, 1) { return 0; }
HLE("avifil32.dll", AVIStreamRelease, 1) { return 0; }
HLE("avifil32.dll", AVIFileOpenA, 4) {
  if (const uint32_t pp = uint32_t(recomp::hle::Arg(c, 0))) recomp::Wr32(pp, 0u);
  return 0x80004005u;
}
HLE("avifil32.dll", AVIFileCreateStreamA, 3) {
  if (const uint32_t pp = uint32_t(recomp::hle::Arg(c, 1))) recomp::Wr32(pp, 0u);
  return 0x80004005u;
}
HLE("avifil32.dll", AVIStreamSetFormat, 4) { return 0x80004005u; }
HLE("avifil32.dll", AVIStreamWrite, 8) { return 0x80004005u; }

// Crash/stack-walk symbol helpers (dbghelp.dll): safe failure stubs.
// 64-bit variants take DWORD64 (2 stack dwords each on x86) and return DWORD64 in EDX:EAX.
HLE("dbghelp.dll", StackWalk64, 9) { return 0; }
HLE("dbghelp.dll", SymEnumSymbols, 6) { return 0; }
HLE("dbghelp.dll", SymFromAddr, 5) { return 0; }
HLE("dbghelp.dll", SymFunctionTableAccess64, 3) { return 0; }
HLE("dbghelp.dll", SymGetLineFromAddr64, 5) { return 0; }
HLE("dbghelp.dll", SymGetModuleBase64, 3) {
  c.edx = 0;
  return 0;
}
HLE("dbghelp.dll", SymGetTypeInfo, 6) { return 0; }
HLE("dbghelp.dll", SymLoadModule64, 7) {
  c.edx = 0;
  return 0;
}
HLE("dbghelp.dll", SymSetContext, 3) { return 0; }

// Kernel32 helpers referenced by medieval2.exe and msvcr71.dll.
HLE("kernel32.dll", IsBadStringPtrA, 2) {
  const uint32_t ptr = uint32_t(recomp::hle::Arg(c, 0));
  const uint32_t max_chars = uint32_t(recomp::hle::Arg(c, 1));
  if (!ptr || !recomp::g_proc) return 1;
  if (max_chars == 0) return 0;
  for (uint32_t i = 0; i < max_chars; ++i) {
    if (!recomp::g_proc->mem.IsCommitted(ptr + i)) return 1;
    if (recomp::Rd8(ptr + i) == 0) return 0;
  }
  return 0;
}

HLE("kernel32.dll", GlobalHandle, 1) { return uint32_t(recomp::hle::Arg(c, 0)); }
HLE("kernel32.dll", GetThreadLocale, 0) { return 0x0409u; }  // en-US LCID
HLE("kernel32.dll", Beep, 2) { return 1; }

HLE("kernel32.dll", GetDiskFreeSpaceA, 5) {
  if (const uint32_t p = uint32_t(recomp::hle::Arg(c, 1))) recomp::Wr32(p, 8u);
  if (const uint32_t p = uint32_t(recomp::hle::Arg(c, 2))) recomp::Wr32(p, 512u);
  if (const uint32_t p = uint32_t(recomp::hle::Arg(c, 3))) recomp::Wr32(p, 10000000u);
  if (const uint32_t p = uint32_t(recomp::hle::Arg(c, 4))) recomp::Wr32(p, 20000000u);
  return 1;
}

HLE("kernel32.dll", GetLogicalDrives, 0) { return 0x4u; }  // C:\

HLE("kernel32.dll", LocalFileTimeToFileTime, 2) {
  const uint32_t src = uint32_t(recomp::hle::Arg(c, 0));
  const uint32_t dst = uint32_t(recomp::hle::Arg(c, 1));
  if (!src || !dst) return 0;
  recomp::Wr32(dst, recomp::Rd32(src));
  recomp::Wr32(dst + 4u, recomp::Rd32(src + 4u));
  return 1;
}

HLE("kernel32.dll", LockFile, 5) { return 1; }
HLE("kernel32.dll", UnlockFile, 5) { return 1; }

HLE("kernel32.dll", MoveFileW, 2) {
  return recomp::CallGuest(c, recomp::hle::ThunkFor("kernel32.dll", "MoveFileExW"),
                           {recomp::hle::Arg(c, 0), recomp::hle::Arg(c, 1), 0u});
}

HLE("kernel32.dll", HeapValidate, 3) { return 1; }
HLE("kernel32.dll", HeapCompact, 2) { return 0; }
HLE("kernel32.dll", HeapWalk, 2) {
  recomp::hle::SetLastError(259u);  // ERROR_NO_MORE_ITEMS
  return 0;
}
HLE("kernel32.dll", SetLocalTime, 1) { return 0; }

HLE("kernel32.dll", CreatePipe, 4) {
  recomp::hle::SetLastError(120u);  // ERROR_CALL_NOT_IMPLEMENTED
  return 0;
}
HLE("kernel32.dll", CreateProcessW, 10) {
  recomp::hle::SetLastError(2u);  // ERROR_FILE_NOT_FOUND
  return 0;
}
HLE("kernel32.dll", GetExitCodeProcess, 2) {
  if (const uint32_t p = uint32_t(recomp::hle::Arg(c, 1))) recomp::Wr32(p, 0u);
  return 1;
}
HLE("kernel32.dll", PeekNamedPipe, 6) { return 0; }
HLE("kernel32.dll", ReadConsoleA, 5) { return 0; }
HLE("kernel32.dll", ReadConsoleW, 5) { return 0; }
HLE("kernel32.dll", ReadConsoleInputA, 4) { return 0; }
HLE("kernel32.dll", ReadConsoleInputW, 4) { return 0; }
HLE("kernel32.dll", PeekConsoleInputA, 4) { return 0; }
HLE("kernel32.dll", GetNumberOfConsoleInputEvents, 2) {
  if (const uint32_t p = uint32_t(recomp::hle::Arg(c, 1))) recomp::Wr32(p, 0u);
  return 1;
}
HLE("kernel32.dll", SetConsoleMode, 2) { return 1; }

// User32 / PSAPI / ComDlg32 shims referenced by lifted diagnostic, dialog, and string code paths.
HLE("user32.dll", CharLowerW, 1) {
  const auto lower16 = [](uint16_t ch) -> uint16_t {
    if (ch >= u'A' && ch <= u'Z') return uint16_t(ch + (u'a' - u'A'));
    if (ch >= 0xC0u && ch <= 0xDEu && ch != 0xD7u) return uint16_t(ch + 0x20u);
    return ch;
  };
  const uint32_t p = uint32_t(recomp::hle::Arg(c, 0));
  if ((p & 0xFFFF0000u) == 0u) return lower16(uint16_t(p & 0xFFFFu));
  for (uint32_t cur = p;; cur += 2u) {
    const uint16_t ch = recomp::Rd16(cur);
    if (!ch) break;
    recomp::Wr16(cur, lower16(ch));
  }
  return p;
}

HLE("user32.dll", GetDialogBaseUnits, 0) { return 0x00100008u; }
HLE("user32.dll", DrawTextW, 5) { return 16; }
HLE("user32.dll", DialogBoxIndirectParamA, 5) { return 0xFFFFFFFFu; }
HLE("user32.dll", GetDlgItem, 2) { return 0; }
HLE("user32.dll", CheckDlgButton, 3) { return 0; }
HLE("user32.dll", GetSystemMenu, 2) { return 0; }
HLE("user32.dll", EnableMenuItem, 3) { return 0xFFFFFFFFu; }
HLE("user32.dll", EndDialog, 2) { return 1; }
HLE("user32.dll", IsDlgButtonChecked, 2) { return 0; }

HLE("psapi.dll", GetModuleInformation, 4) {
  const uint32_t out = uint32_t(recomp::hle::Arg(c, 2));
  const uint32_t cb = uint32_t(recomp::hle::Arg(c, 3));
  if (!out || cb < 12u || !recomp::g_proc) return 0;
  recomp::Wr32(out + 0u, recomp::g_proc->img.image_base);
  recomp::Wr32(out + 4u, recomp::g_proc->img.image_size);
  recomp::Wr32(out + 8u, recomp::g_proc->img.image_base);
  return 1;
}

HLE("comdlg32.dll", GetOpenFileNameA, 1) { return 0; }

// (pDestSurface, pDestPalette, pDestRect, pSrcMemory, SrcFormat, SrcPitch,
//  pSrcPalette, pSrcRect, Filter, ColorKey)
HLE("d3dx9_30.dll", D3DXLoadSurfaceFromMemory, 10) {
  using namespace recomp;
  using namespace recomp::hle;
  const uint32_t dst = uint32_t(Arg(c, 0)), dst_rect = uint32_t(Arg(c, 2));
  const uint32_t src_mem = uint32_t(Arg(c, 3)), src_format = uint32_t(Arg(c, 4)), src_pitch = uint32_t(Arg(c, 5));
  const uint32_t src_rect = uint32_t(Arg(c, 7));
  const uint32_t filter = uint32_t(Arg(c, 8)) & 0xFF, color_key = uint32_t(Arg(c, 9));
  if (!dst || !src_mem || !src_rect) return kD3dErrInvalidCall;
  if (Arg(c, 1) || Arg(c, 6)) WarnF("D3DXLoadSurfaceFromMemory: palettes are ignored\n");
  const int32_t sleft = int32_t(Rd32(src_rect)), stop = int32_t(Rd32(src_rect + 4));
  const int32_t sright = int32_t(Rd32(src_rect + 8)), sbottom = int32_t(Rd32(src_rect + 12));
  if (sleft >= sright || stop >= sbottom) return kD3dErrInvalidCall;
  const uint32_t sw = uint32_t(sright - sleft), sh = uint32_t(sbottom - stop);
  const uint32_t scratch = HeapAllocProcess(64, true);
  SurfaceInfo d;
  uint32_t result = kD3dErrInvalidCall;
  if (ReadSurfaceInfo(c, dst, dst_rect, scratch, &d)) {
    const uint32_t dw = uint32_t(d.right - d.left), dh = uint32_t(d.bottom - d.top);
    const uint32_t dl = scratch + 48;
    if (CallSurface(c, "IDirect3DSurface9::LockRect", {dst, dl, dst_rect, 0}) == kD3dOk) {
      const uint32_t dpitch = Rd32(dl);
      uint8_t* dbits = static_cast<uint8_t*>(GPtr(Rd32(dl + 4)));
      const uint8_t* sbits = static_cast<const uint8_t*>(GPtr(src_mem));
      if (CopySurfaceBits(dbits, dpitch, d.format, dw, dh, sbits, src_pitch, src_format, sw, sh, filter, color_key))
        result = kD3dOk;
      CallSurface(c, "IDirect3DSurface9::UnlockRect", {dst});
    }
  } else {
    WarnF("D3DXLoadSurfaceFromMemory: bad destination surface or rectangle\n");
  }
  HeapFreeProcess(scratch);
  return result;
}
