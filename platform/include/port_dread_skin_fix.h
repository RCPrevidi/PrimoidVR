#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace DreadSkinFix {

struct SkinJoint {
  uint32_t id = 0;
  std::string name;
  float pos[3] = {0.f, 0.f, 0.f};
};

using VertexWeights = std::vector<std::pair<uint32_t, float>>;
using Adjacency = std::vector<std::vector<uint32_t>>;

struct SeamResult {
  std::string a, b;
  size_t seam = 0;
  size_t band = 0;
  size_t changed = 0;
};

struct Report {
  std::string mittenMethod;
  size_t mittenChanged = 0;
  size_t fingerPieces[3] = {0, 0, 0};
  double fingerAxes[3][3] = {};
  std::vector<SeamResult> seams;
};

constexpr double kBlend = 0.008;
constexpr double kMittenMin = 0.3;
constexpr size_t kMinPiece = 30;
constexpr int kSeamRings = 3;
constexpr int kSeamIters = 12;
struct SeamPair { const char* a; const char* b; double hard; };
constexpr SeamPair kSeamPairs[] = {
    {"L_collar", "L_shoulder", 0.6}, {"R_collar", "R_shoulder", 0.6}, {"Pelvis", "L_hip", 0.25},
    {"Pelvis", "R_hip", 0.25},       {"Collar", "Neck_1", 0.6},       {"Collar", "Head_1", 0.6},
};

Adjacency BuildAdjacency(size_t vertexCount, const std::vector<std::array<uint32_t, 3>>& tris);

bool MittenSplit(const std::vector<std::array<float, 3>>& pos, const Adjacency& adj,
                 const std::vector<SkinJoint>& joints, std::vector<VertexWeights>& weights, Report* report,
                 std::string* error);

SeamResult SeamSmooth(const Adjacency& adj, const std::vector<SkinJoint>& joints, std::vector<VertexWeights>& weights,
                      const char* jointA, const char* jointB, double hardThreshold);

bool FixDreadSkin(const std::vector<std::array<float, 3>>& pos, const std::vector<std::array<uint32_t, 3>>& tris,
                  const std::vector<SkinJoint>& joints, std::vector<VertexWeights>& weights, Report* report = nullptr,
                  std::string* error = nullptr);

void CleanWeights(std::vector<VertexWeights>& weights, float minWeight = 1e-6f);

}
