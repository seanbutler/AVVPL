#pragma once
#include "node.h"
#include "socket.h"
#include "slider.h"
#include <algorithm>

// Mixes two continuous CV values using a weighted, normalized sum.
class WaveMixNode final : public Node {
public:
    SocketWidget* inA = nullptr;
    SocketWidget* inB = nullptr;
    SocketWidget* inMix = nullptr;
    SocketWidget* outWave = nullptr;

    explicit WaveMixNode(Vec2 pos = {}) : Node("Wave Mix", pos) {
        width = minWidth = 220.f;

        inA = addInput("Wave A", SocketType::CV);
        inB = addInput("Wave B", SocketType::CV);
        inMix = addInput("Mix", SocketType::CV);

        inA->value.f = 0.f;
        inB->value.f = 1.f;
        inMix->value.f = 0.f;

        auto* mix = addWidget(std::make_unique<SliderWidget>("Mix", 0.f, 1.f, 0.f));
        mix->onChange = [this](float v){ baseMix = v; };

        outWave = addOutput("Wave", SocketType::CV);
        outWave->value.f = 0.f;
    }

    void tick(float /*dt*/) override {
        float a = std::clamp(inA->value.f, -1.f, 1.f);
        float b = std::clamp(inB->value.f, -1.f, 1.f);
        float mixCv = inMix->connected ? inMix->value.f : 0.f;
        float mix = std::clamp(baseMix + mixCv, 0.f, 1.f);

        float weightA = 1.f - mix;
        float weightB = mix;
        float weightSum = std::fabs(weightA) + std::fabs(weightB);
        float combined = (a * weightA + b * weightB)
                       / std::max(weightSum, 0.0001f);
        outWave->value.f = std::clamp(combined, -1.f, 1.f);
    }

    nlohmann::json toJson() const override {
        return {{"a", inA->value.f}, {"b", inB->value.f}, {"mix", baseMix}};
    }

    void fromJson(const nlohmann::json& j) override {
        if (j.contains("a")) inA->value.f = j["a"].get<float>();
        if (j.contains("b")) inB->value.f = j["b"].get<float>();
        if (j.contains("mix")) baseMix = std::clamp(j["mix"].get<float>(), 0.f, 1.f);
    }

private:
    float baseMix = 0.f;
};
