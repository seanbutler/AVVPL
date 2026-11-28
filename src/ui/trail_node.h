#pragma once
#include "node.h"
#include "socket.h"
#include "slider.h"
#include "node_canvas.h"
#include <algorithm>

// TrailNode — controls the visual persistence/trail effect for the whole canvas.
// Decay = 0 means no trail (normal rendering). Decay near 1.0 means long ghosting.
// Connect an LFO or envelope CV to modulate the decay amount in time with the music.
class TrailNode final : public Node {
public:
    SocketWidget* inCV = nullptr;

    explicit TrailNode(Vec2 pos = {}) : Node("Trail", pos) {
        width = minWidth = 200.f;

        inCV = addInput("CV", SocketType::CV);

        auto* sl = addWidget(std::make_unique<SliderWidget>("Decay", 0.f, 0.98f, 0.f));
        sl->onChange = [this](float v){ baseDecay = v; };

        addOutput("", SocketType::CV); // dummy so node has symmetric look
    }

    void tick(float /*dt*/) override {
        float cv    = std::clamp(inCV->value.f, 0.f, 1.f);
        float decay = std::clamp(baseDecay + cv * (0.98f - baseDecay), 0.f, 0.98f);
        NodeCanvas::setTrailDecay(decay);
    }

private:
    float baseDecay = 0.f;
};
