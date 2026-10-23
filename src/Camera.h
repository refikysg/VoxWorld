#pragma once

#include <DirectXMath.h>
#include <Windows.h>
#include <algorithm>
#include <cmath>

class Camera {
public:
    Camera();

    void SetKeyState(int vkey, bool pressed);
    void AddMouseDelta(int dx, int dy);
    void Update(float dt);

    void SetPosition(const DirectX::XMFLOAT3& position) { m_position = position; }
    void SetOrientation(float yawRadians, float pitchRadians) {
        m_yaw = yawRadians;
        m_pitch = std::clamp(pitchRadians, -DirectX::XM_PIDIV2 + 0.01f,
                            DirectX::XM_PIDIV2 - 0.01f);
    }

    DirectX::XMMATRIX GetViewMatrix() const;
    DirectX::XMMATRIX GetProjectionMatrix(float aspectRatio) const;
    DirectX::XMFLOAT3 GetPosition() const { return m_position; }
    DirectX::XMFLOAT3 GetForwardVector() const;
    DirectX::XMFLOAT3 GetRightVector() const;
    DirectX::XMFLOAT3 GetUpVector() const;

private:
    DirectX::XMFLOAT3 m_position;
    float m_yaw;    // radians, around Y axis
    float m_pitch;  // radians, around X axis

    float m_speed       = 30.0f;
    float m_sensitivity = 0.002f;
    float m_fov         = DirectX::XM_PIDIV4;
    float m_nearPlane   = 0.1f;
    float m_farPlane    = 1000.0f;

    bool m_keys[256] = {};
    int  m_mouseDX = 0;
    int  m_mouseDY = 0;
};
