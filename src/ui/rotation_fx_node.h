#pragma once
#include "node.h"
#include "socket.h"
#include "slider.h"
#include "node_canvas.h"
#include <algorithm>
#include <cmath>

// RotationFXNode — rotates the complete rendered canvas, delta-time controlled.
class RotationFXNode final : public Node {
public:
    SocketWidget* inAngle = nullptr;
    SocketWidget* inSpeed = nullptr;

    explicit RotationFXNode(Vec2 pos = {}) : Node("Rotation FX", pos) {
        width = minWidth = 220.f;

        inAngle = addInput("Angle", SocketType::CV);
        inSpeed = addInput("Speed", SocketType::CV);

        auto* angle = addWidget(std::make_unique<SliderWidget>("Angle", -180.f, 180.f, 0.f));
        angle->onChange = [this](float v){ baseAngle = v; };

        auto* speed = addWidget(std::make_unique<SliderWidget>("Speed deg/s", -360.f, 360.f, 0.f));
        speed->onChange = [this](float v){ baseSpeed = v; };
    }

    void tick(float dt) override {
        float speed = baseSpeed + inSpeed->value.f * 360.f;
        phase += speed * dt;
        if (phase >= 360.f || phase <= -360.f) phase = std::fmod(phase, 360.f);

        float angle = baseAngle + inAngle->value.f * 360.f + phase;
        angle = std::fmod(angle, 360.f);
        if (angle > 180.f) angle -= 360.f;
        if (angle < -180.f) angle += 360.f;
        NodeCanvas::setRotationFX(angle);
    }

    nlohmann::json toJson() const override {
        return {{"angle", baseAngle}, {"speed", baseSpeed}};
    }

    void fromJson(const nlohmann::json& j) override {
        if (j.contains("angle")) baseAngle = j["angle"].get<float>();
        if (j.contains("speed")) baseSpeed = j["speed"].get<float>();
        phase = 0.f;
    }

private:
    float baseAngle = 0.f;
    float baseSpeed = 0.f;
    float phase = 0.f;
};
