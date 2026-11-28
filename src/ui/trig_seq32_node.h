#pragma once
#include "node.h"
#include "socket.h"
#include <array>

// 32-step trigger sequencer lane. Each cell toggles whether Trig output fires.
class GateLane32Widget final : public Widget {
public:
    static constexpr int   kSteps = 32;
    static constexpr float kH     = 40.f;
    static constexpr float kGap   =  2.f;

    std::array<bool, kSteps> gates      = {};
    int                      activeStep = 0;

    GateLane32Widget() { height = kH; }

    bool contains(Vec2 pt) const override {
        Vec2 wp = worldPos();
        return pt.x >= wp.x && pt.x <= wp.x + width
            && pt.y >= wp.y && pt.y <= wp.y + height;
    }

    void draw(tvg::Scene& scene) override {
        Vec2  wp    = worldPos();
        float cellW = (width - (kSteps - 1) * kGap) / (float)kSteps;

        pushRect(scene, wp.x, wp.y, width, height, 3.f, {18, 18, 26, 255});

        for (int i = 0; i < kSteps; ++i) {
            float cx  = wp.x + i * (cellW + kGap);
            bool  act = (i == activeStep);
            bool  on  = gates[i];

            Color4 bg;
            if (on && act)       bg = {120, 210, 120, 255};
            else if (on)         bg = { 70, 160,  70, 220};
            else if (act)        bg = { 45,  58,  80, 255};
            else                 bg = { 28,  28,  40, 255};

            pushRect(scene, cx, wp.y, cellW, height, 2.f, bg);

            if (act)
                pushCircle(scene, cx + cellW * 0.5f, wp.y + 5.f, 2.5f,
                           {200, 230, 255, 255});
        }
    }

    void onMouseDown(Vec2 pt, int) override {
        int c = cellAt(pt.x);
        if (c >= 0) gates[c] = !gates[c];
    }

    nlohmann::json toJson() const override {
        nlohmann::json j = nlohmann::json::array();
        for (bool v : gates) j.push_back(v);
        return j;
    }

    void fromJson(const nlohmann::json& j) override {
        if (!j.is_array()) return;
        for (int i = 0; i < kSteps && i < (int)j.size(); ++i)
            if (j[i].is_boolean()) gates[i] = j[i].get<bool>();
    }

private:
    int cellAt(float worldX) const {
        Vec2  wp    = worldPos();
        float cellW = (width - (kSteps - 1) * kGap) / (float)kSteps;
        int   c     = (int)((worldX - wp.x) / (cellW + kGap));
        return (c >= 0 && c < kSteps) ? c : -1;
    }
};

class TrigSeq32Node final : public Node {
public:
    SocketWidget* inTrig  = nullptr;
    SocketWidget* inReset = nullptr;
    SocketWidget* outTrig = nullptr;
    SocketWidget* outEOC  = nullptr;

    explicit TrigSeq32Node(Vec2 pos = {}) : Node("Sequencer Trig 32", pos) {
        width = minWidth = 780.f;

        inTrig  = addInput("Trig",  SocketType::Trigger);
        inReset = addInput("Reset", SocketType::Trigger);

        lane = addWidget(std::make_unique<GateLane32Widget>());

        outTrig = addOutput("Trig", SocketType::Trigger);
        outEOC  = addOutput("EOC",  SocketType::Trigger);
    }

    void tick(float /*dt*/) override {
        outEOC->value.trig = false;

        if (inReset->value.trig) {
            step    = 0;
            atStart = true;
        }

        if (inTrig->value.trig) {
            if (atStart) {
                atStart = false;
            } else {
                if (step == GateLane32Widget::kSteps - 1) outEOC->value.trig = true;
                step = (step + 1) % GateLane32Widget::kSteps;
            }
            outTrig->value.trig = lane->gates[step];
        }

        lane->activeStep = step;
    }

private:
    GateLane32Widget* lane    = nullptr;
    int               step    = 0;
    bool              atStart = true;
};
