#pragma once

#include "port_model_variant.h"

#include <cstdint>

namespace PortRemastered {

struct DiscLook {
  uint32_t id;
  const char* what;
};

inline constexpr DiscLook kDiscLooks[] = {
    {0x9A43BD70, "Parasite Queen"},  {0xF16C12A6, "Parasite Queen skin"},
    {0xB2B41738, "Meta Ridley"},     {0xD99BB8EE, "Meta Ridley skin"},
    {0x4A11192A, "Ridley (snow)"},   {0x213EB6FC, "Ridley (snow) skin"},
    {0x1055E8DD, "Thardus rock01"},  {0x96C19A73, "Thardus rock02"},
    {0x5D9D49D6, "Thardus rock03"},  {0x4098796E, "Thardus rock04"},
    {0x8BC4AACB, "Thardus rock05"},  {0x0D50D865, "Thardus rock06"},
    {0x7D37C77B, "Thardus rock_head"}, {0x730F3731, "Thardus phason01"},
    {0xF59B459F, "Thardus phason02"}, {0x3EC7963A, "Thardus phason03"},
    {0x23C2A682, "Thardus phason04"}, {0xE89E7527, "Thardus phason05"},
    {0x6E0A0789, "Thardus phason06"}, {0x50D18FE6, "Thardus phason_head"},
    {0x72FAE98F, "Omega Pirate veins"}, {0x19D54659, "Omega Pirate veins skin"},
    {0x127400A5, "Omega Pirate X-ray"}, {0x795BAF73, "Omega Pirate X-ray skin"},
    {0x0B7E0559, "Omega Pirate l_phason_thigh"}, {0x8C4128C5, "Omega Pirate r_phason_thigh"},
    {0xF7D73AB5, "Omega Pirate l_phasonarm"},    {0x3172F280, "Omega Pirate r_phasonarm"},
    {0x2D6D6AED, "Metroid Prime head X-ray"},    {0x4642C53B, "Metroid Prime head X-ray skin"},
    {0xA5C89316, "Metroid Prime body frozen"},   {0xCEE73CC0, "Metroid Prime body frozen skin"},
    {0x55CC300A, "Plated Beetle"},   {0x3EE39FDC, "Plated Beetle skin"},
    {0x7B3904EB, "Space Pirate"},    {0x1016AB3D, "Space Pirate skin"},
    {0x1E637FCB, "Space Pirate type2"}, {0x754CD01D, "Space Pirate type2 skin"},
    {0xD53FAC6E, "Space Pirate type3"}, {0xBE1003B8, "Space Pirate type3 skin"},
    {0xC83A9CD6, "Space Pirate type4"}, {0xA3153300, "Space Pirate type4 skin"},
    {0xF8691B86, "Power Trooper"},   {0x9346B450, "Power Trooper skin"},
    {0x45E6DE5B, "Ice Trooper"},     {0x2EC9718D, "Ice Trooper skin"},
    {0x5EB5ADFA, "Wave Trooper"},    {0x359A022C, "Wave Trooper skin"},
    {0x202AC74C, "Plasma Trooper"},  {0x4B05689A, "Plasma Trooper skin"},
    {0x6B45F06D, "Elite Pirate ANCS"},
    {0x392A6CF7, "Aqua Pirate"},     {0x5205C321, "Aqua Pirate skin"},
    {0xBC978532, "visor splashes (waterfall)"}, {0x52E2D0FB, "visor runoff (out of the ball)"},
    {0x4E57CE08, "Morph Ball"},      {0x180418E0, "Morph Ball low poly"},
    {0x223353FE, "Spider Ball"},     {0x0B57F9E8, "Spider Ball low poly"},
    {0x1922EF7C, "Phazon Ball"},
    {0x1EB0DCCE, "Morph Ball ANCS"}, {0x1EB5AEF8, "Morph Ball ANCS 2"},
    {0x257861DE, "Morph Ball skin"}, {0x491CFC28, "Morph Ball skin 2"},
    {0x6078563E, "Morph Ball skin 3"}, {0x732BB736, "Morph Ball skin 4"},
};

struct DiscRoom {
  uint32_t mrea;
  const char* what;
};

inline constexpr DiscRoom kDiscRooms[] = {
    {0x87452DC1, "Frigate Reactor Core (Parasite Queen)"},
    {0xC8309DF6, "Hive Totem (Hive Mecha)"},
    {0x9A0A03EB, "Sunchamber (Flaahgra)"},
    {0x3C785450, "Ruined Shrine (Plated Beetle)"},
    {0x70181194, "Quarantine Cave (Thardus)"},
    {0x8A97BB54, "Elite Research (Phazon Elite)"},
    {0x3953C353, "Elite Quarters (Omega Pirate)"},
    {0x2398E906, "Artifact Temple (Meta Ridley)"},
    {0x0749DF46, "Impact Crater"},
    {0x1A666C55, "Impact Crater"},
    {0x67156A0D, "Impact Crater"},
    {0x77714498, "Impact Crater"},
    {0x7A3AD91E, "Impact Crater"},
    {0xA7AC009B, "Impact Crater"},
    {0xDADF06C3, "Impact Crater"},
};

inline bool KeepsDiscRoom(uint32_t mrea) {
  for (const DiscRoom& room : kDiscRooms) {
    if (room.mrea == mrea) {
      return true;
    }
  }
  return false;
}

inline constexpr uint32_t kTrooperAncs = 0x8169653A;

inline bool KeepsDiscLook(uint32_t id) {
  for (const DiscLook& look : kDiscLooks) {
    if (look.id == id) {
      return true;
    }
  }
  for (int key = 0; key < 16; ++key) {
    if (PortModelVariant::Id(kTrooperAncs, key) == id) {
      return true;
    }
  }
  return false;
}

}
