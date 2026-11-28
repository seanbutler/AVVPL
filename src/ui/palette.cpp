#include "palette.h"
#include "node_canvas.h"
#include "node_registry.h"
#include "widget.h"
#include <cmath>

// ── Palette ───────────────────────────────────────────────────────────────────

Palette::Palette(int canvasH, NodeCanvas& canvas)
    : nc(canvas) {
    auto& reg = NodeRegistry::get();

    // One button per registered node type, with a header at each category change.
    // Registration order in main.cpp already groups types by category.
    bool first = true;
    NodeCategory curCat{};
    for (auto& typeName : reg.typeOrder()) {
        auto* info = reg.find(typeName);
        if (!info) continue;
        if (first || info->category != curCat) {
            Button hdr;
            hdr.label = categoryName(info->category);
            hdr.kind  = Kind::Header;
            buttons.push_back(std::move(hdr));
            curCat = info->category;
            first  = false;
        }
        Button btn;
        btn.label  = info->label;
        btn.color  = categoryColor(info->category);
        btn.action = [this, typeName, &reg] {
            auto* info2 = reg.find(typeName);
            if (info2) nc.addNode(info2->create(nextSpawnPos()));
        };
        buttons.push_back(std::move(btn));
    }

    resize(canvasH);
}

void Palette::resize(int canvasH) {
    panelH = (float)canvasH;
    layout();
}

void Palette::layout() {
    const float fullW = kW - kPadX * 2.f;

    // Node list, top-down
    float y = kPadY;
    for (auto& b : buttons) {
        b.x = kPadX; b.y = y; b.w = fullW;
        y += (b.kind == Kind::Header ? kHeaderH : kBtnH) + kBtnGap;
    }
}

bool Palette::contains(float x, float y) const {
    return x < kW && y < panelH;
}

void Palette::onMouseMove(float x, float y) {
    hoveredIdx = contains(x, y) ? buttonAt(x, y) : -1;
}

bool Palette::onMouseDown(float x, float y) {
    if (!contains(x, y)) return false;
    int idx = buttonAt(x, y);
    if (idx >= 0 && buttons[idx].action)
        buttons[idx].action();
    return true;
}

int Palette::buttonAt(float x, float y) const {
    for (int i = 0; i < (int)buttons.size(); ++i) {
        const auto& b = buttons[i];
        if (b.kind == Kind::Header) continue;
        if (x >= b.x && x <= b.x + b.w && y >= b.y && y <= b.y + kBtnH) return i;
    }
    return -1;
}

Vec2 Palette::nextSpawnPos() {
    Vec2 screenCenter = {nc.canvasW() * 0.5f, nc.canvasH() * 0.5f};
    Vec2 center = nc.screenToWorld(screenCenter);
    center.x -= 90.f;
    center.y -= 70.f;

    for (int ring = 0; ring <= 8; ++ring) {
        for (int dy = -ring; dy <= ring; ++dy) {
            for (int dx = -ring; dx <= ring; ++dx) {
                if (ring > 0 && std::abs(dx) != ring && std::abs(dy) != ring) continue;
                Vec2 candidate = {center.x + dx * 32.f, center.y + dy * 32.f};

                bool overlaps = false;
                for (const auto& node : nc.allNodes()) {
                    if (candidate.x < node->localPos.x + node->width + 12.f &&
                        candidate.x + 180.f + 12.f > node->localPos.x &&
                        candidate.y < node->localPos.y + node->height + 12.f &&
                        candidate.y + 180.f + 12.f > node->localPos.y) {
                        overlaps = true;
                        break;
                    }
                }
                if (!overlaps) return candidate;
            }
        }
    }

    Vec2 p = center;
    p.x += spawnCursorOffset;
    p.y += spawnCursorOffset;
    spawnCursorOffset += 24.f;
    return p;
}

// ── Drawing ───────────────────────────────────────────────────────────────────

void Palette::pushText(tvg::Scene& scene, const std::string& text,
                       float x, float y, float size, Color4 color)
{
    if (!NodeCanvas::fontLoaded()) return;
    auto t = tvg::Text::gen();
    if (t->font(NodeCanvas::fontName().c_str(), size) != tvg::Result::Success) return;
    t->text(text.c_str());
    t->fill(color.r, color.g, color.b);
    t->translate(x, y);
    scene.push(std::move(t));
}

void Palette::drawButton(tvg::Scene& scene, int idx, bool hovered) const {
    const auto& btn = buttons[idx];
    const float textY = btn.y + kBtnH * 0.5f - 7.f;

    // Dark neutral fill + category-coloured stripe on the left edge
    Color4 bg = hovered ? pal::PalBtnHover : pal::PalBtn;
    auto sh = tvg::Shape::gen();
    sh->appendRect(btn.x, btn.y, btn.w, kBtnH, kCorner, kCorner);
    sh->fill(bg.r, bg.g, bg.b, bg.a);
    scene.push(std::move(sh));

    auto stripe = tvg::Shape::gen();
    stripe->appendRect(btn.x, btn.y, kStripeW, kBtnH, 2.f, 2.f);
    stripe->fill(btn.color.r, btn.color.g, btn.color.b, btn.color.a);
    scene.push(std::move(stripe));

    pushText(scene, btn.label, btn.x + kStripeW + 7.f, textY, 11.f, pal::PalBtnText);
}

void Palette::draw(tvg::Scene& scene) const {
    // Panel background
    {
        auto sh = tvg::Shape::gen();
        sh->appendRect(0, 0, kW, panelH, 0, 0);
        sh->fill(pal::PalBg.r, pal::PalBg.g, pal::PalBg.b, pal::PalBg.a);
        scene.push(std::move(sh));
        // Right border
        auto border = tvg::Shape::gen();
        border->moveTo(kW, 0);
        border->lineTo(kW, panelH);
        border->stroke(1.f);
        border->stroke(pal::PalBorder.r, pal::PalBorder.g, pal::PalBorder.b, pal::PalBorder.a);
        border->fill(0,0,0,0);
        scene.push(std::move(border));
    }

    for (int i = 0; i < (int)buttons.size(); ++i) {
        const auto& b = buttons[i];
        if (b.kind == Kind::Header) {
            // Small dim category label
            pushText(scene, b.label, kPadX + 2.f, b.y, 9.f, pal::PalHeader);
        } else {
            drawButton(scene, i, i == hoveredIdx);
        }
    }
}
