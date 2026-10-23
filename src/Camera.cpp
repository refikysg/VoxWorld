#include "Camera.h"

using namespace DirectX;

Camera::Camera()
    : m_position{0.0f, 68.0f, 4.0f}
    , m_yaw{XM_PI}              // look toward the river valley at spawn
    , m_pitch{0.55f}            // angled down to show the river and terraces
{
}

void Camera::SetKeyState(int vkey, bool pressed) {
    if (vkey >= 0 && vkey < 256)
        m_keys[vkey] = pressed;
}

void Camera::AddMouseDelta(int dx, int dy) {
    m_mouseDX += dx;
    m_mouseDY += dy;
}

void Camera::Update(float dt) {
    // Mouse look
    m_yaw   += m_mouseDX * m_sensitivity;
    m_pitch += m_mouseDY * m_sensitivity;
    m_pitch  = std::clamp(m_pitch, -XM_PIDIV2 + 0.01f, XM_PIDIV2 - 0.01f);
    m_mouseDX = 0;
    m_mouseDY = 0;

    // Calculate forward and right vectors (in XZ plane for movement)
    float cosYaw = cosf(m_yaw);
    float sinYaw = sinf(m_yaw);

    XMFLOAT3 forward = {sinYaw, 0.0f, cosYaw};
    XMFLOAT3 right   = {cosYaw, 0.0f, -sinYaw};
    XMFLOAT3 up      = {0.0f, 1.0f, 0.0f};

    float speed = m_speed;
    if (m_keys[VK_SHIFT]) speed *= 3.0f;

    // WASD movement
    if (m_keys['W']) {
        m_position.x += forward.x * speed * dt;
        m_position.z += forward.z * speed * dt;
    }
    if (m_keys['S']) {
        m_position.x -= forward.x * speed * dt;
        m_position.z -= forward.z * speed * dt;
    }
    if (m_keys['D']) {
        m_position.x += right.x * speed * dt;
        m_position.z += right.z * speed * dt;
    }
    if (m_keys['A']) {
        m_position.x -= right.x * speed * dt;
        m_position.z -= right.z * speed * dt;
    }
    if (m_keys[VK_SPACE]) {
        m_position.y += speed * dt;
    }
    if (m_keys[VK_CONTROL]) {
        m_position.y -= speed * dt;
    }
}

XMMATRIX Camera::GetViewMatrix() const {
    float cosYaw   = cosf(m_yaw);
    float sinYaw   = sinf(m_yaw);
    float cosPitch = cosf(m_pitch);
    float sinPitch = sinf(m_pitch);

    // Look direction
    XMFLOAT3 lookDir = {
        sinYaw * cosPitch,
        -sinPitch,
        cosYaw * cosPitch
    };

    XMVECTOR eye = XMLoadFloat3(&m_position);
    XMVECTOR dir = XMLoadFloat3(&lookDir);
    XMVECTOR upv = XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

    return XMMatrixLookToLH(eye, dir, upv);
}

XMMATRIX Camera::GetProjectionMatrix(float aspectRatio) const {
    return XMMatrixPerspectiveFovLH(m_fov, aspectRatio, m_nearPlane, m_farPlane);
}

XMFLOAT3 Camera::GetForwardVector() const {
    float cosYaw   = cosf(m_yaw);
    float sinYaw   = sinf(m_yaw);
    float cosPitch = cosf(m_pitch);
    float sinPitch = sinf(m_pitch);

    return {
        sinYaw * cosPitch,
        -sinPitch,
        cosYaw * cosPitch
    };
}

XMFLOAT3 Camera::GetRightVector() const {
    float cosYaw = cosf(m_yaw);
    float sinYaw = sinf(m_yaw);

    return { cosYaw, 0.0f, -sinYaw };
}

XMFLOAT3 Camera::GetUpVector() const {
    return { 0.0f, 1.0f, 0.0f };
}
