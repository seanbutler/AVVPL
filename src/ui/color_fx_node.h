#pragma once
#include "node.h"
#include "socket.h"
#include "slider.h"
#include "node_canvas.h"
#include <algorithm>

// ColorFXNode — applies hue, saturation and brightness to the rendered canvas.
class ColorFXNode final : public Node {
public:
    SocketWidget* inHue = nullptr;
    SocketWidget* inSat = nullptr;
    SocketWidget* inBright = nullptr;

    explicit ColorFXNode(Vec2 pos = {}) : Node("Color FX", pos) {
        width = minWidth = 220.f;

        inHue = addInput("Hue", SocketType::CV);
        inSat = addInput("Sat", SocketType::CV);
        inBright = addInput("Bright", SocketType::CV);

        auto* hue = addWidget(std::make_unique<SliderWidget>("Hue", -180.f, 180.f, 0.f));
        hue->onChange = [this](float v){ baseHue = v; };

        auto* sat = addWidget(std::make_unique<SliderWidget>("Saturation", 0.f, 2.f, 1.f));
        sat->onChange = [this](float v){ baseSat = v; };

        auto* bright = addWidget(std::make_unique<SliderWidget>("Brightness", 0.f, 2.f, 1.f));
        bright->onChange = [this](float v){ baseBright = v; };
    }

    void tick(float /*dt*/) override {
        float hue = std::clamp(baseHue + inHue->value.f * 360.f, -180.f, 180.f);
        float sat = std::clamp(baseSat * (1.f + inSat->value.f), 0.f, 2.f);
        float bright = std::clamp(baseBright * (1.f + inBright->value.f), 0.f, 2.f);

        NodeCanvas::setColorFX(hue, sat, bright);
    }

    nlohmann::json toJson() const override {
        return {{"hue", baseHue}, {"sat", baseSat}, {"bright", baseBright}};
    }

    void fromJson(const nlohmann::json& j) override {
        if (j.contains("hue")) baseHue = std::clamp(j["hue"].get<float>(), -180.f, 180.f);
        if (j.contains("sat")) baseSat = std::clamp(j["sat"].get<float>(), 0.f, 2.f);
        if (j.contains("bright")) baseBright = std::clamp(j["bright"].get<float>(), 0.f, 2.f);
    }

private:
    float baseHue = 0.f;
    float baseSat = 1.f;
    float baseBright = 1.f;
};
