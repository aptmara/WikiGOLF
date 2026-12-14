/**
 * @file TitleArticlePageMesh.cpp
 * @brief 紙面の頂点位置と法線を布の変位、めくり角、球面への補間率から求める。
 */

#include "TitleArticlePageMesh.h"
#include "../../../core/GameContext.h"
#include "../../../graphics/GraphicsDevice.h"
#include <algorithm>
#include <cmath>

namespace game::scenes::title_cinematic {
namespace {

constexpr float kPi = 3.14159265358979323846f;

} // namespace

resources::MeshHandle
TitleArticlePageMesh::Initialize(core::GameContext &ctx, float width,
                                 float height, float sphereRadius,
                                 float flipDirection) {
  m_width = width;
  m_height = height;
  m_sphereRadius = sphereRadius;
  m_flipDirection = flipDirection;

  const int stride = kCols + 1;
  m_vertices.resize(static_cast<size_t>(stride) * (kRows + 1));
  m_morphNormals.resize(m_vertices.size(), {0.0f, 0.0f, -1.0f});

  for (int r = 0; r <= kRows; ++r) {
    const float v = static_cast<float>(r) / static_cast<float>(kRows);
    for (int c = 0; c <= kCols; ++c) {
      const float u = static_cast<float>(c) / static_cast<float>(kCols);
      const size_t idx = static_cast<size_t>(r) * stride + c;
      auto &vert = m_vertices[idx];
      vert.position = {(u - 0.5f) * m_width, (0.5f - v) * m_height, 0.0f};
      vert.normal = {0.0f, 0.0f, -1.0f};
      vert.texCoord = {u, v};
      vert.color = {1.0f, 1.0f, 1.0f, 1.0f};
      vert.tangent = {1.0f, 0.0f, 0.0f};
      vert.bitangent = {0.0f, -1.0f, 0.0f};
    }
  }

  std::vector<uint32_t> indices;
  indices.reserve(static_cast<size_t>(kCols) * kRows * 6);
  for (int r = 0; r < kRows; ++r) {
    for (int c = 0; c < kCols; ++c) {
      const uint32_t i00 = static_cast<uint32_t>(r * stride + c);
      const uint32_t i10 = i00 + 1u;
      const uint32_t i01 = i00 + static_cast<uint32_t>(stride);
      const uint32_t i11 = i01 + 1u;
      indices.push_back(i00);
      indices.push_back(i10);
      indices.push_back(i01);
      indices.push_back(i10);
      indices.push_back(i11);
      indices.push_back(i01);
    }
  }

  m_cloth.Initialize(kCols, kRows);
  m_meshHandle = ctx.resource.CreateDynamicSkinnedMesh(m_vertices, indices);
  return m_meshHandle;
}

void TitleArticlePageMesh::ResetCloth() {
  m_cloth.Reset();
  m_impactDir = {0.0f, 0.0f, 1.0f};
  m_impactAge = -1.0f;
  m_impactStrength = 0.0f;
}

void TitleArticlePageMesh::TriggerImpact(
    const DirectX::XMFLOAT2 &impactUv, float strength, float radius,
    const DirectX::XMFLOAT3 &localImpactDir) {
  m_cloth.ApplyImpactImpulse(impactUv.x, impactUv.y, strength, radius);
  m_impactUv = impactUv;
  const float len = std::sqrt(localImpactDir.x * localImpactDir.x +
                              localImpactDir.y * localImpactDir.y +
                              localImpactDir.z * localImpactDir.z);
  if (len > 1.0e-4f) {
    m_impactDir = {localImpactDir.x / len, localImpactDir.y / len,
                   localImpactDir.z / len};
  } else {
    m_impactDir = {0.0f, 0.0f, 1.0f};
  }
  m_impactAge = 0.0f;
  m_impactStrength = strength;
}

void TitleArticlePageMesh::Update(core::GameContext &ctx, float dt, float time,
                                  float windStrength, float morphAlpha,
                                  float curlAmount, float unfoldAlpha,
                                  float sectorSpanRad, float centerThetaRad,
                                  float latScale, float centerPhiRad) {
  using namespace DirectX;
  if (dt > 0.0f) {
    m_cloth.Step(dt, time, windStrength);
    if (m_impactAge >= 0.0f) {
      m_impactAge += dt;
      if (m_impactAge >= 2.2f) {
        m_impactAge = -1.0f;
      }
    }
  }
  const int stride = kCols + 1;
  const float planeWeight =
      1.0f - std::clamp(morphAlpha * 1.35f, 0.0f, 1.0f);
  const float unfold = std::clamp(unfoldAlpha, 0.0f, 1.0f);
  const float inv = 1.0f - unfold;
  const float ease = 1.0f - inv * inv * inv;
  const float scaleX = 0.90f + 0.10f * ease;
  const float scaleY = 0.04f + 0.96f * ease;
  const float topY = 0.5f * m_height;

  for (int r = 0; r <= kRows; ++r) {
    const float v = static_cast<float>(r) / static_cast<float>(kRows);
    float dropWave;
    if ((unfold < 0.999f)) {
      dropWave = (1.0f - ease) * std::sin(v * kPi) * 0.34f;
    } else {
      dropWave = 0.0f;
    }

    for (int c = 0; c <= kCols; ++c) {
      const float u = static_cast<float>(c) / static_cast<float>(kCols);
      const size_t idx = static_cast<size_t>(r) * stride + c;

      XMFLOAT3 pos{}, morphNorm{};
      EvaluatePageToSphereSectorMorph(u, v, m_width, m_height, m_sphereRadius,
                                      morphAlpha, sectorSpanRad, centerThetaRad,
                                      0.08f, pos, morphNorm, latScale,
                                      centerPhiRad);

      if (unfold < 0.999f) {
        pos.x *= scaleX;
        pos.y = topY + (pos.y - topY) * scaleY;
        pos.z += dropWave * planeWeight;
      }

      if (planeWeight > 0.001f) {
        float dispZ = m_cloth.GetDisplacement(c, r) * 1.85f;
        if (m_impactAge >= 0.0f) {
          const float aspect = m_height / std::max(m_width, 0.01f);
          const float du = u - m_impactUv.x;
          const float dv = (v - m_impactUv.y) * aspect;
          const float dist = std::sqrt(du * du + dv * dv);
          const float punchEnv =
              std::min(m_impactAge / 0.055f, 1.0f) *
              std::exp(-m_impactAge * 3.0f) *
              (0.68f + 0.32f * std::cos(m_impactAge * 16.5f));
          const float pocket =
              std::exp(-(dist * dist) / (2.0f * 0.21f * 0.21f)) * 1.35f * punchEnv;
          const float waveR = m_impactAge * 1.55f;
          const float dWave = dist - waveR;
          const float ringWave =
              std::exp(-(dWave * dWave) / (2.0f * 0.095f * 0.095f)) *
              std::sin((dist - waveR) * 18.0f + 1.1f) *
              std::exp(-m_impactAge * 2.1f) * 0.42f;
          dispZ += pocket * std::max(m_impactDir.z, 0.35f) + ringWave;
          pos.x += (pocket * m_impactDir.x * 0.55f - du * pocket * 0.10f) *
                   planeWeight * ease;
          pos.y += (pocket * m_impactDir.y * 0.55f + dv * pocket * 0.08f) *
                   planeWeight * ease;
        }
        pos.z += dispZ * planeWeight * ease;

        if (curlAmount > 0.001f) {
          float hinge;
          if (m_flipDirection > 0.0f) {
            hinge = (1.0f - u);
          } else {
            hinge = u;
          }
          const float theta =
              curlAmount * hinge * (0.55f + 0.45f * (1.0f - v));
          pos.x -= m_flipDirection * (1.0f - std::cos(theta)) * hinge * m_width *
                   0.35f * planeWeight;
          pos.z += std::sin(theta) * hinge * m_width * 0.58f * planeWeight;
        }
      }

      m_vertices[idx].position = pos;
      m_morphNormals[idx] = morphNorm;
    }
  }

  for (int r = 0; r <= kRows; ++r) {
    const int r0 = std::max(0, r - 1);
    const int r1 = std::min(kRows, r + 1);
    for (int c = 0; c <= kCols; ++c) {
      const int c0 = std::max(0, c - 1);
      const int c1 = std::min(kCols, c + 1);
      const size_t idx = static_cast<size_t>(r) * stride + c;
      const XMFLOAT3 &pL = m_vertices[static_cast<size_t>(r) * stride + c0].position;
      const XMFLOAT3 &pR = m_vertices[static_cast<size_t>(r) * stride + c1].position;
      const XMFLOAT3 &pU = m_vertices[static_cast<size_t>(r0) * stride + c].position;
      const XMFLOAT3 &pD = m_vertices[static_cast<size_t>(r1) * stride + c].position;

      const XMVECTOR dU = XMVectorSubtract(XMLoadFloat3(&pR), XMLoadFloat3(&pL));
      const XMVECTOR dV = XMVectorSubtract(XMLoadFloat3(&pD), XMLoadFloat3(&pU));
      const XMVECTOR cross = XMVector3Cross(dU, dV);
      if (XMVectorGetX(XMVector3LengthSq(cross)) < 1.0e-8f) {
        m_vertices[idx].normal = m_morphNormals[idx];
      } else {
        XMStoreFloat3(&m_vertices[idx].normal, XMVector3Normalize(cross));
      }
    }
  }

  if (auto *mesh = ctx.resource.GetMesh(m_meshHandle)) {
    mesh->UpdateVertices(ctx.graphics.GetContext(), m_vertices);
  }
}

DirectX::XMFLOAT3 TitleArticlePageMesh::ComputeCenterForLinkPoint(
    const DirectX::XMFLOAT3 &linkWorldPos, float yawRad,
    const DirectX::XMFLOAT2 &linkUv, float width, float height) {
  const float lx = (linkUv.x - 0.5f) * width;
  const float ly = (0.5f - linkUv.y) * height;
  const float cosY = std::cos(yawRad);
  const float sinY = std::sin(yawRad);
  const float wx = lx * cosY;
  const float wz = -lx * sinY;
  return {linkWorldPos.x - wx, linkWorldPos.y - ly, linkWorldPos.z - wz};
}

} // namespace game::scenes::title_cinematic
