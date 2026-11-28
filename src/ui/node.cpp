#include "node.h"
#include "node_canvas.h"
#include <random>

uint64_t Node::genGuid() {
    static std::mt19937_64 rng{std::random_device{}()};
    return rng();
}

Node::Node(std::string t, Vec2 pos)
    : title(std::move(t)), guid(genGuid())
{
    localPos = pos;
    width    = kMinWidth;
    height   = kTitleH + kPadY;
}

void Node::drawAll(tvg::Scene& scene) {
    if (!visible) return;
    // Draw node body, then all children (body widgets paint over socket area).
    draw(scene);
    for (auto& c : children) c->drawAll(scene);
    // Draw socket labels last so they always appear on top of body widgets.
    if (!NodeCanvas::fontLoaded()) return;
    for (auto& child : children) {
        auto* s = dynamic_cast<SocketWidget*>(child.get());
        if (!s || s->label.empty()) continue;
        auto t = tvg::Text::gen();
        if (t->font(NodeCanvas::fontName().c_str(), 9.f) != tvg::Result::Success) break;
        t->text(s->label.c_str());
        t->fill(150, 150, 170);
        Vec2 c = s->worldCenter();
        if (s->dir == SocketDir::Input) {
            t->translate(c.x + SocketWidget::kR + 3.f, c.y - 5.f);
        } else {
            float labelW = s->label.size() * 5.5f;
            t->translate(c.x - SocketWidget::kR - 3.f - labelW, c.y - 5.f);
        }
        scene.push(std::move(t));
    }
}

SocketWidget* Node::addInput(std::string label, SocketType type) {
    auto s = std::make_unique<SocketWidget>(SocketDir::Input, sockInputCount, std::move(label), type);
    float y = kSockOffY + sockInputCount * kSockSpaceY;
    s->localPos = {-SocketWidget::kR, y};
    ++sockInputCount;
    // Grow height if sockets extend beyond current body
    float needed = s->localPos.y + SocketWidget::kR * 2.f + kPadY;
    if (needed > height) height = needed;
    auto* raw = s.get();
    addChild(std::move(s));
    return raw;
}

SocketWidget* Node::addOutput(std::string label, SocketType type) {
    auto s = std::make_unique<SocketWidget>(SocketDir::Output, sockOutputCount, std::move(label), type);
    float y = kSockOffY + sockOutputCount * kSockSpaceY;
    s->localPos = {width - SocketWidget::kR, y};
    ++sockOutputCount;
    float needed = s->localPos.y + SocketWidget::kR * 2.f + kPadY;
    if (needed > height) height = needed;
    auto* raw = s.get();
    addChild(std::move(s));
    return raw;
}

void Node::setWidth(float newWidth) {
    width = std::max(newWidth, minWidth);
    for (auto* w : bodyWidgets)
        w->width = width - 2.f * kPadX;
    for (auto& child : children)
        if (auto* s = dynamic_cast<SocketWidget*>(child.get()))
            if (s->dir == SocketDir::Output)
                child->localPos.x = width - SocketWidget::kR;
}

bool Node::resizeHandleHit(Vec2 worldPt) const {
    Vec2 wp = worldPos();
    return worldPt.x >= wp.x + width - kResizeGripW
        && worldPt.x <= wp.x + width + kResizeGripW
        && worldPt.y >= wp.y
        && worldPt.y <= wp.y + height;
}

void Node::draw(tvg::Scene& scene) {
    Vec2 wp = worldPos();

    // Shadow (subtle, offset)
    pushRect(scene, wp.x+4, wp.y+4, width, height, kCornerR,
             {0,0,0,60});

    // Body
    pushRect(scene, wp.x, wp.y, width, height, kCornerR,
             pal::NodeBg, pal::NodeBorder, 1.5f);

    // Title bar (rounded top corners only — approximated by full-corner rect clipped by body)
    Color4 titleCol = selected ? pal::TitleBgSel : pal::TitleBg;
    pushRect(scene, wp.x, wp.y, width, kTitleH, kCornerR, titleCol);
    // Cover bottom-round of title bar with a square-bottomed rect
    pushRect(scene, wp.x, wp.y + kTitleH * 0.5f, width, kTitleH * 0.5f, 0.f, titleCol);
    // Category stripe along the bottom of the title bar — matches the palette button colour
    if (accent.a > 0)
        pushRect(scene, wp.x, wp.y + kTitleH - kAccentH, width, kAccentH, 0.f, accent);

    // Resize grip — three short horizontal dashes on the right edge
    {
        float gx = wp.x + width - 5.f;
        float gy = wp.y + height - 10.f;
        for (int i = 0; i < 3; ++i) {
            float ly = gy + i * 4.f;
            pushLine(scene, gx - 6.f, ly, gx, ly, {90, 90, 110, 160}, 1.f);
        }
    }

    // Title text
    if (NodeCanvas::fontLoaded() && !title.empty()) {
        auto t = tvg::Text::gen();
        if (t->font(NodeCanvas::fontName().c_str(), 11.f) == tvg::Result::Success) {
            t->text(title.c_str());
            t->fill(220, 220, 235);
            t->translate(wp.x + kPadX, wp.y + kTitleH * 0.5f - 7.f);
            scene.push(std::move(t));
        }
    }

}
