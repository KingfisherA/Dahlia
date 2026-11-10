#include <algorithm>
#include <cmath>
#include<iostream>
#define GLM_RADIANS
#include <glm/glm.hpp>
#include <glm/gtx/norm.hpp>
#include<glm/gtx/transform.hpp>

#include "Dahlia/Scene/Camera3D.h"

//
//
namespace DH {
    //
    //
    Camera3D::Camera3D(float pitchYawAcc, float posAcc, float zoomAcc, float decayFactor) : mViewMatrix(1.0f),
        mPosVel(0.0f), mCentrePos(0.0f), mPitchYawAcc(pitchYawAcc), mPosAcc(posAcc), mZoomAcc(zoomAcc),
        mDecayFactor(decayFactor) {
        RecalculateActualPos();
    }

    //
    void Camera3D::UpdateMovement(const glm::vec2 mouseDPosNormalised, MouseButton buttonClicked, KeyCode key, int modKeys) {
        if (buttonClicked != MouseButton::None && ((modKeys & ModKeyBits::MOD_BIT_SHIFT) || key == KeyCode::K_LEFT_SHIFT)) {
            mZoomVel += glm::length(mouseDPosNormalised) * glm::sign(mouseDPosNormalised.y) * 2.0f * mZoomAcc;
        } else if (buttonClicked == MouseButton::Right) {
            mPosVel += glm::vec3(
                        this->GetInverseViewMatrix() * glm::vec4(-mouseDPosNormalised.x, mouseDPosNormalised.y, 0.0f,
                                                                 0.0f)) *
                    mPosAcc;
        } else if (buttonClicked == MouseButton::Left) {
            mPitchVel -= mouseDPosNormalised.y * mPitchYawAcc;
            mYawVel += mouseDPosNormalised.x * mPitchYawAcc;
        } else if (key == KeyCode::K_W || key == KeyCode::K_S || key == KeyCode::K_A || key == KeyCode::K_D) {
            UpdateKeyMovement(key == KeyCode::K_W, key == KeyCode::K_S, key == KeyCode::K_A, key == KeyCode::K_D, 1.0f / 60.0f);
        }
    }

    glm::vec3 Camera3D::GetKeyDirection(const bool forward, const bool backward, const bool left, const bool right) const {
        // The camera's axes in world space: it looks along -z, with x to its right
        const glm::vec3 viewRight(mInvViewMatrix[0]);
        const glm::vec3 viewForward(-mInvViewMatrix[2]);

        glm::vec3 direction(0.0f);
        if (forward)
            direction += viewForward;
        if (backward)
            direction -= viewForward;
        if (left)
            direction -= viewRight;
        if (right)
            direction += viewRight;
        return glm::length2(direction) > 1e-12f ? glm::normalize(direction) : glm::vec3(0.0f);
    }

    void Camera3D::UpdateKeyMovement(const bool forward, const bool backward, const bool left, const bool right, const float deltaTime) {
        UpdateKeyMovement(GetKeyDirection(forward, backward, left, right), mKeySpeed * mZoom, deltaTime);
    }

    void Camera3D::UpdateKeyMovement(const glm::vec3 &direction, const float speed, const float deltaTime) {
        if (deltaTime <= 0.0f)
            return;
        // Eased towards the velocity the keys ask for (exponentially, so the same at any frame rate)
        const glm::vec3 target = direction * speed;
        const float blend = mKeySmoothing > 0.0f ? 1.0f - std::exp(-deltaTime / mKeySmoothing) : 1.0f;
        mKeyVel += (target - mKeyVel) * blend;
        // At rest once the distance left to glide is too small to see (relative to the zoom, so at
        // any scale)
        if (glm::length2(target) == 0.0f && glm::length(mKeyVel) * std::max(mKeySmoothing, deltaTime) < 1e-4f * mZoom)
            mKeyVel = glm::vec3(0.0f);
        if (glm::length2(mKeyVel) == 0.0f)
            return;

        mCentrePos += mKeyVel * deltaTime;
        RecalculateActualPos();
        RecalculateViewMatrix();
    }

    void Camera3D::UpdateZoom(double mouseWheelD) {
        mZoomVel -= static_cast<float>(mouseWheelD) * mZoomAcc;
    }

    void Camera3D::UpdateCamera(float deltaTime) {
        mCentrePos += mPosVel * deltaTime;
        mPosVel *= mDecayFactor;

        mZoomVel *= mDecayFactor;

        mYaw += mYawVel * deltaTime;
        mPitch += mPitchVel * deltaTime;
        mZoom += mZoomVel * deltaTime;
        mZoom = std::max(mZoom, 0.0f);

        mPitchVel *= mDecayFactor;
        mYawVel *= mDecayFactor;

        RecalculateActualPos();
        RecalculateViewMatrix();
    }

    //
    void Camera3D::RecalculateActualPos() {
        float horiDistanceFromCentre = mZoom * (float) cos(glm::radians(mPitch));
        float vertiDistanceFromCentre = mZoom * (float) sin(glm::radians(mPitch));

        mActualPos = mCentrePos;
        mActualPos.x -= horiDistanceFromCentre * (float) sin(glm::radians(180.0f - mYaw));
        mActualPos.y += vertiDistanceFromCentre;
        mActualPos.z -= horiDistanceFromCentre * (float) cos(glm::radians(180.0f - mYaw));
    }

    void Camera3D::RecalculateViewMatrix() {
        mViewMatrix = glm::rotate(glm::radians(mPitch), glm::vec3(1, 0, 0)) *
                      glm::rotate(glm::radians(mYaw), glm::vec3(0, 1, 0)) * glm::rotate(
                          glm::radians(mRoll), glm::vec3(0, 0, 1)) * glm::translate(-mActualPos);
        mInvViewMatrix = glm::inverse(mViewMatrix);
    }

    //
}
