#pragma once
// Kullandigimiz oyun fonksiyonlari. Hash'ler alloc8or/rdr3-nativedb-data'dan
// (2026-12-13) dogrulandi; tahmin edilen hash yok.
#include <type_traits>
#include "shook.h"

using Cam = int; using Ped = int; using Player = int; using Hash = uint32_t; using BOOL_ = int;

namespace N {
inline Cam  CREATE_CAM(const char* n, bool p1) { return sh::Invoke<Cam>(0xE72CDBA7F0A02DD6, n, (int)p1); }
inline void DESTROY_CAM(Cam c, bool p1) { sh::Invoke<void>(0x4E67E0B6D7FD5145, c, (int)p1); }
inline void RENDER_SCRIPT_CAMS(bool r, bool ease, int t, bool p3, bool p4, int flags) {
    sh::Invoke<void>(0x33281167E4942E4F, (int)r, (int)ease, t, (int)p3, (int)p4, flags); }
inline void SET_CAM_COORD(Cam c, float x, float y, float z) { sh::Invoke<void>(0xF9EE7D419EE49DE6, c, x, y, z); }
inline void SET_CAM_ROT(Cam c, float x, float y, float z, int o) { sh::Invoke<void>(0x63DFA6810AD78719, c, x, y, z, o); }
inline void SET_CAM_FOV(Cam c, float f) { sh::Invoke<void>(0x27666E5988D9D429, c, f); }
inline Vec3 GET_GAMEPLAY_CAM_COORD() { return V(sh::Invoke<NVec3>(0x595320200B98596E)); }
inline Vec3 GET_GAMEPLAY_CAM_ROT(int o) { return V(sh::Invoke<NVec3>(0x0252D2B5582957A6, o)); }
inline void SET_GAMEPLAY_CAM_RELATIVE_HEADING(float h) { sh::Invoke<void>(0x5D1EB123EAC5D071, h, 1.0f); }
inline void SET_GAMEPLAY_CAM_RELATIVE_PITCH(float p) { sh::Invoke<void>(0xFB760AF4F537B8BF, p, 1.0f); }
inline bool FORCE_FIRST_PERSON_CAM_THIS_FRAME() { return sh::Invoke<int>(0x90DA5BA5C2635416) != 0; }
inline bool IS_CINEMATIC_CAM_RENDERING() { return sh::Invoke<int>(0xBF7C780731AADBF8) != 0; }
inline bool IS_SCREEN_FADED_OUT() { return sh::Invoke<int>(0xF5472C80DF2FF847) != 0; }
inline void HIDE_HUD_AND_RADAR_THIS_FRAME() { sh::Invoke<void>(0x36CDD81627A6FCD2); }
inline bool IS_PAUSE_MENU_ACTIVE() { return sh::Invoke<int>(0x535384D6067BA42E) != 0; }
inline Hash GET_HASH_KEY(const char* s) { return sh::Invoke<Hash>(0xFD340785ADF8CFB7, s); }
inline Ped  PLAYER_PED_ID() { return sh::Invoke<Ped>(0x096275889B8E0EE0); }
inline Player PLAYER_ID() { return sh::Invoke<Player>(0x217E9DC48139933D); }
inline bool IS_PLAYER_CONTROL_ON(Player p) { return sh::Invoke<int>(0x7964097FCE4C244B, p) != 0; }
inline bool IS_PED_ON_MOUNT(Ped p) { return sh::Invoke<int>(0x460BC76A0E10655E, p) != 0; }
inline float GET_ENTITY_HEADING(int e) { return sh::Invoke<float>(0xC230DD956E2F5507, e); }
inline void SET_CONTROL_VALUE_NEXT_FRAME(int pad, Hash action, float v) { sh::Invoke<int>(0xE8A25867FBA3B05E, pad, action, v); }
inline void SET_ENTITY_HEADING(Ped e, float h) { sh::Invoke<void>(0xCF2B9C0645C4651B, e, h); }
inline void SET_PED_CAN_ARM_IK(Ped p, bool on) { sh::Invoke<void>(0x6C3B4D6D13B4C841, p, (int)on); }
// ikIndex: 3 = sol kol, 4 = sag kol (GTA V'deki IK_PART siralamasi; RDR2'de oyunda dogrulanacak)
// entity 0 + bone -1 -> offset dunya koordinati olarak kullanilir
inline void SET_IK_TARGET(Ped p, int ikIndex, Vec3 w, int blendIn, int blendOut) {
    sh::Invoke<void>(0xC32779C16FCEECD9, p, ikIndex, 0, -1, w.x, w.y, w.z, 0, blendIn, blendOut); }
inline void DRAW_MARKER(Hash type, Vec3 p, float scale, int r, int g, int b, int a) {
    sh::Invoke<void>(0x2A32FAA57B937173, type, p.x, p.y, p.z, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f,
                     scale, scale, scale, r, g, b, a, 0, 0, 2, 0, (const char*)nullptr, (const char*)nullptr, 0); }
}
