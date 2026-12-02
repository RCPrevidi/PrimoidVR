#include "port_dread_skin_fix.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace DreadSkinFix {
namespace {

const char* const kFingers[3] = {"middle", "Ring", "Pinky"};

bool WGet(const VertexWeights& ws, uint32_t id, double& out) {
  for (const auto& p : ws) {
    if (p.first == id) {
      out = static_cast<double>(p.second);
      return true;
    }
  }
  return false;
}

void WRemove(VertexWeights& ws, uint32_t id) {
  ws.erase(std::remove_if(ws.begin(), ws.end(), [id](const std::pair<uint32_t, float>& p) { return p.first == id; }),
           ws.end());
}

void WSet(VertexWeights& ws, uint32_t id, double w) {
  const float v = static_cast<float>(std::min(1.0, std::max(0.0, w)));
  for (auto& p : ws) {
    if (p.first == id) {
      p.second = v;
      return;
    }
  }
  ws.emplace_back(id, v);
}

void WAdd(VertexWeights& ws, uint32_t id, double w) {
  double old = 0.0;
  WGet(ws, id, old);
  WSet(ws, id, old + w);
}

struct V3 {
  double x = 0, y = 0, z = 0;
};
V3 Of(const std::array<float, 3>& p) { return V3{p[0], p[1], p[2]}; }
V3 Of(const float* p) { return V3{p[0], p[1], p[2]}; }
V3 Sub(const V3& a, const V3& b) { return V3{a.x - b.x, a.y - b.y, a.z - b.z}; }
double Dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 Norm(const V3& a) {
  const double l = std::sqrt(Dot(a, a));
  return V3{a.x / l, a.y / l, a.z / l};
}

void JacobiEigen3(const double in[3][3], double vals[3], double v[3][3]) {
  double a[3][3];
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      a[i][j] = in[i][j];
      v[i][j] = i == j ? 1.0 : 0.0;
    }
  }
  const int pairs[3][2] = {{0, 1}, {0, 2}, {1, 2}};
  for (int sweep = 0; sweep < 50; ++sweep) {
    const double off = std::fabs(a[0][1]) + std::fabs(a[0][2]) + std::fabs(a[1][2]);
    if (off < 1e-18) break;
    for (const auto& pq : pairs) {
      const int p = pq[0], q = pq[1];
      if (std::fabs(a[p][q]) < 1e-30) continue;
      const double theta = (a[q][q] - a[p][p]) / (2.0 * a[p][q]);
      const double t = (theta >= 0 ? 1.0 : -1.0) / (std::fabs(theta) + std::sqrt(theta * theta + 1.0));
      const double c = 1.0 / std::sqrt(t * t + 1.0);
      const double s = t * c;
      for (int k = 0; k < 3; ++k) {
        const double akp = a[k][p], akq = a[k][q];
        a[k][p] = c * akp - s * akq;
        a[k][q] = s * akp + c * akq;
      }
      for (int k = 0; k < 3; ++k) {
        const double apk = a[p][k], aqk = a[q][k];
        a[p][k] = c * apk - s * aqk;
        a[q][k] = s * apk + c * aqk;
      }
      for (int k = 0; k < 3; ++k) {
        const double vkp = v[k][p], vkq = v[k][q];
        v[k][p] = c * vkp - s * vkq;
        v[k][q] = s * vkp + c * vkq;
      }
    }
  }
  vals[0] = a[0][0];
  vals[1] = a[1][1];
  vals[2] = a[2][2];
}

V3 PrincipalAxis(const std::vector<std::array<float, 3>>& pos, const std::vector<uint32_t>& idx) {
  V3 c;
  for (uint32_t i : idx) {
    c.x += pos[i][0];
    c.y += pos[i][1];
    c.z += pos[i][2];
  }
  const double n = static_cast<double>(idx.size());
  c = V3{c.x / n, c.y / n, c.z / n};
  double A[3][3] = {};
  for (uint32_t i : idx) {
    const double d[3] = {pos[i][0] - c.x, pos[i][1] - c.y, pos[i][2] - c.z};
    for (int r = 0; r < 3; ++r)
      for (int k = 0; k < 3; ++k) A[r][k] += d[r] * d[k];
  }
  double vals[3], V[3][3];
  JacobiEigen3(A, vals, V);
  int best = 0;
  for (int k = 1; k < 3; ++k)
    if (vals[k] > vals[best]) best = k;
  return Norm(V3{V[0][best], V[1][best], V[2][best]});
}

const SkinJoint* FindJoint(const std::vector<SkinJoint>& joints, const std::string& name) {
  for (const auto& j : joints)
    if (j.name == name) return &j;
  return nullptr;
}

bool Fail(std::string* error, const std::string& m) {
  if (error) *error = m;
  return false;
}

}

Adjacency BuildAdjacency(size_t vertexCount, const std::vector<std::array<uint32_t, 3>>& tris) {
  std::vector<std::set<uint32_t>> s(vertexCount);
  for (const auto& t : tris) {
    const uint32_t e[3][2] = {{t[0], t[1]}, {t[1], t[2]}, {t[2], t[0]}};
    for (const auto& xy : e) {
      if (xy[0] == xy[1] || xy[0] >= vertexCount || xy[1] >= vertexCount) continue;
      s[xy[0]].insert(xy[1]);
      s[xy[1]].insert(xy[0]);
    }
  }
  Adjacency adj(vertexCount);
  for (size_t i = 0; i < vertexCount; ++i) adj[i].assign(s[i].begin(), s[i].end());
  return adj;
}

bool MittenSplit(const std::vector<std::array<float, 3>>& pos, const Adjacency& adj,
                 const std::vector<SkinJoint>& joints, std::vector<VertexWeights>& weights, Report* report,
                 std::string* error) {
  const size_t n = pos.size();
  if (weights.size() != n || adj.size() != n) return Fail(error, "MittenSplit: pos / weights / adjacency sizes differ");
  const SkinJoint* mid1 = FindJoint(joints, "L_middle_1");
  const SkinJoint* ring1 = FindJoint(joints, "L_Ring_1");
  const SkinJoint* J1[3];
  const SkinJoint* J2[3];
  bool haveAll = mid1 && ring1;
  for (int f = 0; f < 3; ++f) {
    J1[f] = FindJoint(joints, std::string("L_") + kFingers[f] + "_1");
    J2[f] = FindJoint(joints, std::string("L_") + kFingers[f] + "_2");
    haveAll = haveAll && J1[f] && J2[f];
  }
  if (!haveAll) {
    if (report) report->mittenMethod = "skipped: the skeleton has no left-hand finger joints";
    return true;
  }
  const uint32_t mitA = mid1->id, mitB = ring1->id;

  std::vector<double> wm(n, 0.0);
  std::vector<char> hasWm(n, 0), inSubset(n, 0);
  for (size_t v = 0; v < n; ++v) {
    double w = 0.0;
    for (const auto& p : weights[v])
      if (p.first == mitA || p.first == mitB) w += static_cast<double>(p.second);
    if (w > 0) {
      wm[v] = w;
      hasWm[v] = 1;
      inSubset[v] = w >= kMittenMin ? 1 : 0;
    }
  }

  std::vector<std::vector<uint32_t>> comps;
  {
    std::vector<char> seen(n, 0);
    for (size_t v0 = 0; v0 < n; ++v0) {
      if (!inSubset[v0] || seen[v0]) continue;
      std::vector<uint32_t> st{static_cast<uint32_t>(v0)}, comp;
      seen[v0] = 1;
      while (!st.empty()) {
        const uint32_t x = st.back();
        st.pop_back();
        comp.push_back(x);
        for (uint32_t y : adj[x]) {
          if (inSubset[y] && !seen[y]) {
            seen[y] = 1;
            st.push_back(y);
          }
        }
      }
      std::sort(comp.begin(), comp.end());
      comps.push_back(std::move(comp));
    }
  }

  std::vector<char> member[3];
  V3 axis[3];
  bool have[3] = {false, false, false};
  std::string method = "pieces";
  bool joined = false;
  for (const auto& c : comps) {
    if (c.size() < kMinPiece) continue;
    double ylo = 1e300, yhi = -1e300;
    for (uint32_t i : c) {
      ylo = std::min(ylo, static_cast<double>(pos[i][1]));
      yhi = std::max(yhi, static_cast<double>(pos[i][1]));
    }
    int inside = -1, count = 0;
    for (int f = 0; f < 3; ++f) {
      const double y = J2[f]->pos[1];
      if (ylo <= y && y <= yhi) {
        inside = f;
        ++count;
      }
    }
    if (count != 1) {
      joined = true;
      break;
    }
    V3 ax = PrincipalAxis(pos, c);
    if (ax.x > 0) ax = V3{-ax.x, -ax.y, -ax.z};
    member[inside].assign(n, 0);
    for (uint32_t i : c) member[inside][i] = 1;
    axis[inside] = ax;
    have[inside] = true;
  }
  if (joined || !(have[0] && have[1] && have[2])) {
    method = "nearest_line";
    V3 dirs[3];
    dirs[1] = Norm(Sub(Of(J2[1]->pos), Of(J1[1]->pos)));
    dirs[2] = Norm(Sub(Of(J2[2]->pos), Of(J1[2]->pos)));
    dirs[0] = dirs[1];
    std::vector<uint32_t> list[3];
    for (int f = 0; f < 3; ++f) {
      member[f].assign(n, 0);
      axis[f] = dirs[f];
      have[f] = true;
    }
    for (size_t v = 0; v < n; ++v) {
      if (!inSubset[v]) continue;
      const V3 co = Of(pos[v]);
      int best = -1;
      double bestd = 0.0;
      for (int f = 0; f < 3; ++f) {
        const V3 d = Sub(co, Of(J2[f]->pos));
        const double t = Dot(d, dirs[f]);
        const V3 perp{d.x - dirs[f].x * t, d.y - dirs[f].y * t, d.z - dirs[f].z * t};
        const double dist = std::sqrt(Dot(perp, perp));
        if (best < 0 || dist < bestd) {
          best = f;
          bestd = dist;
        }
      }
      member[best][v] = 1;
      list[best].push_back(static_cast<uint32_t>(v));
    }
    for (int f = 0; f < 3; ++f) {
      if (list[f].size() >= 10) {
        V3 ax = PrincipalAxis(pos, list[f]);
        if (ax.x > 0) ax = V3{-ax.x, -ax.y, -ax.z};
        axis[f] = ax;
      }
    }
  }

  double bandLo[3], bandHi[3];
  size_t pieceCount[3] = {0, 0, 0};
  for (int f = 0; f < 3; ++f) {
    bandLo[f] = 1e300;
    bandHi[f] = -1e300;
    for (size_t v = 0; v < n; ++v) {
      if (!member[f][v]) continue;
      ++pieceCount[f];
      bandLo[f] = std::min(bandLo[f], static_cast<double>(pos[v][1]));
      bandHi[f] = std::max(bandHi[f], static_cast<double>(pos[v][1]));
    }
    if (pieceCount[f] == 0) return Fail(error, std::string("MittenSplit: no vertices found for finger ") + kFingers[f]);
  }

  size_t changed = 0;
  for (size_t v = 0; v < n; ++v) {
    if (!hasWm[v]) continue;
    const V3 co = Of(pos[v]);
    int f = -1;
    for (int g = 0; g < 3; ++g) {
      if (member[g][v]) {
        f = g;
        break;
      }
    }
    double w1, w2;
    if (f < 0) {
      double bestd = 0.0;
      for (int g = 0; g < 3; ++g) {
        const double d = std::fabs(co.y - (bandLo[g] + bandHi[g]) / 2);
        if (f < 0 || d < bestd) {
          f = g;
          bestd = d;
        }
      }
      w1 = wm[v];
      w2 = 0.0;
    } else {
      const double t = Dot(Sub(co, Of(J2[f]->pos)), axis[f]);
      const double a = std::min(1.0, std::max(0.0, (t + kBlend) / (2 * kBlend)));
      w1 = wm[v] * (1 - a);
      w2 = wm[v] * a;
    }
    VertexWeights& ws = weights[v];
    WRemove(ws, mitA);
    WRemove(ws, mitB);
    if (w1 > 0) WAdd(ws, J1[f]->id, w1);
    if (w2 > 0) WAdd(ws, J2[f]->id, w2);
    ++changed;
  }
  if (report) {
    report->mittenMethod = method;
    report->mittenChanged = changed;
    for (int f = 0; f < 3; ++f) {
      report->fingerPieces[f] = pieceCount[f];
      report->fingerAxes[f][0] = axis[f].x;
      report->fingerAxes[f][1] = axis[f].y;
      report->fingerAxes[f][2] = axis[f].z;
    }
  }
  return true;
}

SeamResult SeamSmooth(const Adjacency& adj, const std::vector<SkinJoint>& joints, std::vector<VertexWeights>& weights,
                      const char* jointA, const char* jointB, double hardThreshold) {
  SeamResult r;
  r.a = jointA;
  r.b = jointB;
  const SkinJoint* ja = FindJoint(joints, jointA);
  const SkinJoint* jb = FindJoint(joints, jointB);
  if (!ja || !jb) return r;
  const uint32_t A = ja->id, B = jb->id;
  const size_t n = weights.size();
  std::vector<double> wa(n, 0.0), wb(n, 0.0), tot(n, 0.0), share(n, 0.0);
  std::vector<char> hasA(n, 0), key(n, 0);
  for (size_t v = 0; v < n; ++v) {
    double x;
    if (WGet(weights[v], A, x)) {
      wa[v] = x;
      hasA[v] = 1;
      key[v] = 1;
    }
    if (WGet(weights[v], B, x)) {
      wb[v] = x;
      key[v] = 1;
    }
    if (key[v]) {
      tot[v] = wa[v] + wb[v];
      share[v] = tot[v] > 0 ? wa[v] / tot[v] : 0.0;
    }
  }
  std::vector<char> inBand(n, 0);
  std::vector<uint32_t> frontier;
  for (size_t x = 0; x < n; ++x) {
    if (!key[x]) continue;
    for (uint32_t y : adj[x]) {
      if (key[y] && std::fabs(share[x] - share[y]) > hardThreshold && tot[x] > 0.3 && tot[y] > 0.3) {
        inBand[x] = 1;
        frontier.push_back(static_cast<uint32_t>(x));
        ++r.seam;
        break;
      }
    }
  }
  for (int ring = 0; ring < kSeamRings; ++ring) {
    std::vector<char> addNow(n, 0);
    std::vector<uint32_t> next;
    for (uint32_t x : frontier) {
      for (uint32_t y : adj[x]) {
        if (key[y] && !inBand[y] && !addNow[y]) {
          addNow[y] = 1;
          next.push_back(y);
        }
      }
    }
    for (uint32_t y : next) inBand[y] = 1;
    frontier.swap(next);
  }
  std::vector<uint32_t> band;
  for (size_t x = 0; x < n; ++x)
    if (inBand[x]) band.push_back(static_cast<uint32_t>(x));
  r.band = band.size();
  std::vector<double> cur = share, nxt;
  for (int it = 0; it < kSeamIters; ++it) {
    nxt = cur;
    for (uint32_t x : band) {
      double sum = 0.0;
      size_t cnt = 0;
      for (uint32_t y : adj[x]) {
        if (key[y]) {
          sum += cur[y];
          ++cnt;
        }
      }
      sum += cur[x];
      ++cnt;
      nxt[x] = sum / static_cast<double>(cnt);
    }
    cur.swap(nxt);
  }
  for (uint32_t x : band) {
    const double na = tot[x] * cur[x], nb = tot[x] * (1 - cur[x]);
    if (std::fabs(na - (hasA[x] ? wa[x] : 0.0)) < 1e-4) continue;
    VertexWeights& ws = weights[x];
    WRemove(ws, A);
    WRemove(ws, B);
    if (na > 1e-5) WSet(ws, A, na);
    if (nb > 1e-5) WSet(ws, B, nb);
    ++r.changed;
  }
  return r;
}

bool FixDreadSkin(const std::vector<std::array<float, 3>>& pos, const std::vector<std::array<uint32_t, 3>>& tris,
                  const std::vector<SkinJoint>& joints, std::vector<VertexWeights>& weights, Report* report,
                  std::string* error) {
  for (const auto& t : tris)
    if (t[0] >= pos.size() || t[1] >= pos.size() || t[2] >= pos.size())
      return Fail(error, "FixDreadSkin: a triangle indexes past the vertices");
  const Adjacency adj = BuildAdjacency(pos.size(), tris);
  Report local;
  Report* rep = report ? report : &local;
  if (!MittenSplit(pos, adj, joints, weights, rep, error)) return false;
  rep->seams.clear();
  for (const auto& p : kSeamPairs) rep->seams.push_back(SeamSmooth(adj, joints, weights, p.a, p.b, p.hard));
  return true;
}

void CleanWeights(std::vector<VertexWeights>& weights, float minWeight) {
  for (auto& ws : weights) {
    ws.erase(std::remove_if(ws.begin(), ws.end(),
                            [minWeight](const std::pair<uint32_t, float>& p) { return p.second <= minWeight; }),
             ws.end());
    std::sort(ws.begin(), ws.end(),
              [](const std::pair<uint32_t, float>& a, const std::pair<uint32_t, float>& b) { return a.first < b.first; });
  }
}

}
