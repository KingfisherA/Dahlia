#pragma once

#include "Dahlia/Dahlia-API.h"
#include <glm/glm.hpp>

#include "Dahlia/Events/KeyEvents.h"
#include "Dahlia/Events/MouseEvents.h"

namespace DH {
    class DH_API  Camera3D {
    public:
        explicit Camera3D(float pitchYawAcc = 10100.0f, float posAcc = 5000.0f, float zoomAcc = 5000.0f,
                          float decayFactor = 0.91f);
        //
        // Dragging: orbits (left button), pans (right) or zooms (with Shift). With no button, a
        // movement key (W/A/S/D) moves the centre by one 60th of a second of UpdateKeyMovement.
        void UpdateMovement(glm::vec2 mouseDPosNormalised, MouseButton buttonClicked, KeyCode key = KeyCode::UNKNOWN, int modKeys = 0);
        void UpdateZoom(double mouseWheelD);
        // Moves the centre while movement keys are held (call once a frame, held or not, so it can
        // slow down): W forwards and S backwards along the direction the camera is looking, A to its
        // left and D to its right, at GetKeySpeed() zooms (the camera's distance from its centre) per
        // second. It eases up to that speed when a key is pressed and back to rest when released,
        // over about GetKeySmoothing() seconds.
        void UpdateKeyMovement(bool forward, bool backward, bool left, bool right, float deltaTime);
        // As above, towards a velocity of `direction` (world space: zero when no key is held) times
        // `speed` (world units per second)
        void UpdateKeyMovement(const glm::vec3 &direction, float speed, float deltaTime);
        // Brings key movement to rest at once (e.g. when the camera is sent somewhere)
        void StopKeyMovement() { mKeyVel = glm::vec3(0.0f); }
        // The direction (world space, unit, or zero) those keys move in, for moving at a speed of
        // one's own
        [[nodiscard]] glm::vec3 GetKeyDirection(bool forward, bool backward, bool left, bool right) const;
        //
        [[nodiscard]] float GetPitch() const { return mPitch; }
        [[nodiscard]] float GetYaw() const { return mYaw; }
        [[nodiscard]] float GetRoll() const { return mRoll; }
        //
        [[nodiscard]] glm::vec3 GetRotation() const { return {mPitch, mYaw, mRoll}; }
        //
        void UpdateCamera(float deltaTime);
        //
        [[nodiscard]] const glm::mat4 &GetViewMatrix() const { return mViewMatrix; }
        [[nodiscard]] const glm::mat4 &GetInverseViewMatrix() const { return mInvViewMatrix; }
        [[nodiscard]] const glm::vec3 &GetCentrePosition() const { return mCentrePos; }
        void SetCentrePosition(const glm::vec3 &pos) {
            mCentrePos = pos;
        }
        [[nodiscard]] const glm::vec3 &GetActualPosition() const { return mActualPos; }
        [[nodiscard]] const float &GetZoom() const { return mZoom; }
        void SetZoom(const float zoomIn) {
            mZoom = zoomIn;
        }
        //
        [[nodiscard]] const float &GetX() const { return mCentrePos.x; }
        [[nodiscard]] const float &GetY() const { return mCentrePos.y; }
        [[nodiscard]] const float &GetZ() const { return mCentrePos.z; }
        //
        [[nodiscard]] const glm::vec3 &GetVelocity() const { return mPosVel; }
        //
        [[nodiscard]] const float &GetPitchYawAcc() const {
            return mPitchYawAcc;
        }
        void SetPitchYawAcc(float v) {
            mPitchYawAcc = v;
        }
        [[nodiscard]] const float &GetPosAcc() const {
            return mPosAcc;
        }
        void SetPosAcc(float v) {
            mPosAcc = v;
        }
        [[nodiscard]] const float &GetZoomAcc() const {
            return mZoomAcc;
        }
        void SetZoomAcc(float v) {
            mZoomAcc = v;
        }
        [[nodiscard]] const float &GetDecayFactor() const {
            return mDecayFactor;
        }
        void SetDecayFactor(float v) {
            mDecayFactor = v;
        }
        [[nodiscard]] const float &GetKeySpeed() const {
            return mKeySpeed;
        }
        void SetKeySpeed(float v) {
            mKeySpeed = v;
        }
        // The time constant (s) key movement eases in and out with (0 for none)
        [[nodiscard]] const float &GetKeySmoothing() const {
            return mKeySmoothing;
        }
        void SetKeySmoothing(float v) {
            mKeySmoothing = v;
        }
        //
    private:
        //
        void RecalculateActualPos();
        void RecalculateViewMatrix();
        //
        glm::mat4 mViewMatrix;
        glm::mat4 mInvViewMatrix{};
        //
        glm::vec3 mPosVel;
        //
        glm::vec3 mCentrePos;
        glm::vec3 mActualPos{};
        //
        float mPitchYawAcc, mPosAcc, mZoomAcc, mDecayFactor;
        float mKeySpeed = 1.0f; // Zooms per second
        float mKeySmoothing = 0.2f; // Seconds
        glm::vec3 mKeyVel{0.0f};
        //
        float mRoll = 0.0f; // Z axis
        //
        float mPitch = 0.0f; // X axis
        float mPitchVel = 0.0f;
        //
        float mYaw = 0.0f; // Y axis
        float mYawVel = 0.0f;
        //
        float mZoom = 5.0f;
        float mZoomVel = 0.0f;
        //
    };
}
