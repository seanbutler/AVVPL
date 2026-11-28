#pragma once
#include "node.h"
#include "socket.h"
#include "node_canvas.h"
#include <functional>

// A latched on/off toggle used by SwitchNode.
class SwitchToggleWidget final : public Widget {
public:
    static constexpr float kH = 24.f;

    bool on = true;
    std::function<void(bool)> onChange;

    SwitchToggleWidget() { height = kH; }

    bool contains(Vec2 pt) const override {
        Vec2 wp = worldPos();
        return pt.x >= wp.x && pt.x <= wp.x + width
            && pt.y >= wp.y && pt.y <= wp.y + height;
    }

    void onDrag(Vec2) override {}

    void onMouseDown(Vec2, int) override {
        on = !on;
        if (onChange) onChange(on);
    }

    void draw(tvg::Scene& scene) override {
        Vec2 wp = worldPos();

        // Full-row background and status color.
        pushRect(scene, wp.x, wp.y, width, height, 5.f,
                 on ? Color4{46, 92, 68, 255} : Color4{76, 38, 42, 255},
                 pal::NodeBorder, 1.2f);

        // Slider track.
        constexpr float pad = 3.f;
        const float trackH = height - 2.f * pad;
        const float trackW = 38.f;
        const float trackX = wp.x + width - trackW - pad;
        const float trackY = wp.y + pad;
        pushRect(scene, trackX, trackY, trackW, trackH, trackH * 0.5f,
                 Color4{24, 24, 30, 255});

        // Thumb position indicates ON/OFF state.
        const float thumbR = trackH * 0.38f;
        const float thumbX = on ? (trackX + trackW - thumbR - 4.f)
                                : (trackX + thumbR + 4.f);
        const float thumbY = trackY + trackH * 0.5f;
        pushCircle(scene, thumbX, thumbY, thumbR,
                   on ? Color4{110, 230, 160, 255} : Color4{220, 120, 120, 255});

        if (!NodeCanvas::fontLoaded()) return;
        auto t = tvg::Text::gen();
        if (t->font(NodeCanvas::fontName().c_str(), 10.f) != tvg::Result::Success) return;

        const char* label = on ? "ON" : "OFF";
        t->text(label);
        t->fill(235, 235, 235);
        t->translate(wp.x + 8.f, wp.y + 7.f);
        scene.push(std::move(t));
    }

    nlohmann::json toJson() const override { return on; }

    void fromJson(const nlohmann::json& j) override {
        if (!j.is_boolean()) return;
        on = j.get<bool>();
        if (onChange) onChange(on);
    }
};

// Manual patch gate: passes CV/Trigger through when ON, blocks when OFF.
class SwitchNode final : public Node {
public:
    SocketWidget* inCV    = nullptr;
    SocketWidget* inTrig  = nullptr;
    SocketWidget* outCV   = nullptr;
    SocketWidget* outTrig = nullptr;

    explicit SwitchNode(Vec2 pos = {}) : Node("Switch", pos) {
        width = 170.f;

        inCV   = addInput("In", SocketType::CV);
        inTrig = addInput("Trig In", SocketType::Trigger);

        toggle = addWidget(std::make_unique<SwitchToggleWidget>());

        outCV   = addOutput("Out", SocketType::CV);
        outTrig = addOutput("Trig Out", SocketType::Trigger);

        applyGateState(toggle->on);
        toggle->onChange = [this](bool on) { applyGateState(on); };
    }

    void tick(float /*dt*/) override {
        if (toggle->on) {
            outCV->value.f      = inCV->value.f;
            outTrig->value.trig = inTrig->value.trig;
        } else {
            outCV->value.f      = 0.f;
            outTrig->value.trig = false;
        }
    }

private:
    SwitchToggleWidget* toggle = nullptr;

    void applyGateState(bool on) {
        if (!on) {
            outCV->value.f      = 0.f;
            outTrig->value.trig = false;
        }
    }
};
