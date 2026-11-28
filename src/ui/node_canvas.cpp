#include "node_canvas.h"
#include "tone_node.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

// ── Font state ────────────────────────────────────────────────────────────────

static bool        s_fontLoaded = false;
static std::string s_fontName;
static float       s_trailDecay = 0.f;
static float       s_colorHue = 0.f;
static float       s_colorSaturation = 1.f;
static float       s_colorBrightness = 1.f;
static float       s_rotationDeg = 0.f;

bool NodeCanvas::loadFont(const std::string& path, const std::string& familyName) {
    if (tvg::Text::load(path) != tvg::Result::Success) return false;
    s_fontName   = familyName;
    s_fontLoaded = true;
    return true;
}
bool               NodeCanvas::fontLoaded()  { return s_fontLoaded; }
const std::string& NodeCanvas::fontName()    { return s_fontName; }
void               NodeCanvas::setTrailDecay(float v) { s_trailDecay = v; }
float              NodeCanvas::getTrailDecay()        { return s_trailDecay; }

void NodeCanvas::setColorFX(float hueDegrees, float saturation, float brightness) {
    float h = std::fmod(hueDegrees, 360.f);
    if (h < 0.f) h += 360.f;

    s_colorHue        = h;
    s_colorSaturation = saturation;
    s_colorBrightness  = brightness;
}

float NodeCanvas::getColorHue()        { return s_colorHue; }
float NodeCanvas::getColorSaturation() { return s_colorSaturation; }
float NodeCanvas::getColorBrightness()  { return s_colorBrightness; }
void  NodeCanvas::setRotationFX(float degrees) { s_rotationDeg = degrees; }
float NodeCanvas::getRotationFX() { return s_rotationDeg; }

// ── NodeCanvas ────────────────────────────────────────────────────────────────

NodeCanvas::NodeCanvas(int w, int h) : cw(w), ch(h) {
    buf.assign(w * h, 0);
    canvas = tvg::SwCanvas::gen();
    canvas->target(buf.data(), w, w, h, tvg::SwCanvas::Colorspace::ARGB8888S);
}

void NodeCanvas::resize(int w, int h) {
    cw = w; ch = h;
    buf.assign(w * h, 0);
    canvas->target(buf.data(), w, w, h, tvg::SwCanvas::Colorspace::ARGB8888S);
}

// Clear trigger flags on output sockets only. Input triggers are overwritten
// each frame by propagate(), so they naturally clear without explicit reset.
static void clearTriggers(Widget* w) {
    if (auto* s = dynamic_cast<SocketWidget*>(w))
        if (s->dir == SocketDir::Output) s->value.trig = false;
    for (auto& c : w->children) clearTriggers(c.get());
}

void NodeCanvas::tick(float dt) {
    if (transportState != Transport::Playing) return;

    // 1. Clear stale one-frame triggers from last tick's propagation.
    for (auto& n : nodes) clearTriggers(n.get());

    // 2. Execute all nodes (read inputs → update state → write outputs).
    for (auto& n : nodes) n->tick(dt);

    // 3. Propagate output values along wires to downstream input sockets.
    wireLayer.propagate();
}

void NodeCanvas::play() {
    ToneNode::setAllMuted(false);
    transportState = Transport::Playing;
}

void NodeCanvas::pause() {
    ToneNode::setAllMuted(true);
    transportState = Transport::Paused;
}

void NodeCanvas::stop() {
    ToneNode::setAllMuted(true);
    transportState = Transport::Stopped;
    // Send a reset trigger to every node's first input socket named "Reset"
    // by setting it high for one tick, then ticking all nodes once.
    for (auto& n : nodes) {
        for (auto& c : n->children) {
            auto* s = dynamic_cast<SocketWidget*>(c.get());
            if (s && s->dir == SocketDir::Input && s->label == "Reset")
                s->value.trig = true;
        }
    }
    for (auto& n : nodes) n->tick(0.f);
    for (auto& n : nodes) clearTriggers(n.get());
    wireLayer.propagate();
}

Node* NodeCanvas::addNode(std::unique_ptr<Node> n) {
    auto* raw = n.get();
    nodes.push_back(std::move(n));
    return raw;
}

void NodeCanvas::clear() {
    wireLayer.wires.clear();
    wireLayer.cancelDraft();
    nodes.clear();
    captured       = nullptr;
    isWireDrag     = false;
    capturedIsDrag = false;
    isRubberBand   = false;
}

void NodeCanvas::clearSelection() {
    for (auto& n : nodes) n->selected = false;
}

void NodeCanvas::deleteSelected() {
    for (auto& n : nodes)
        if (n->selected)
            for (auto& c : n->children)
                if (auto* s = dynamic_cast<SocketWidget*>(c.get()))
                    wireLayer.disconnectSocket(s);
    nodes.erase(std::remove_if(nodes.begin(), nodes.end(),
        [](const auto& n){ return n->selected; }), nodes.end());
    if (auto* cn = dynamic_cast<Node*>(captured))
        if (cn->selected) captured = nullptr;
}

void NodeCanvas::drawRubberBand(tvg::Scene& world) const {
    if (!isRubberBand) return;
    float x = std::min(rubberBandStart.x, rubberBandEnd.x);
    float y = std::min(rubberBandStart.y, rubberBandEnd.y);
    float w = std::abs(rubberBandEnd.x - rubberBandStart.x);
    float h = std::abs(rubberBandEnd.y - rubberBandStart.y);
    auto sh = tvg::Shape::gen();
    sh->appendRect(x, y, w, h, 0.f, 0.f);
    sh->fill(80, 140, 220, 35);
    sh->stroke(1.5f);
    sh->stroke(100, 160, 255, 180);
    world.push(std::move(sh));
}

// Walk a widget tree collecting the first SocketWidget that contains pt.
static SocketWidget* findSocket(Widget* w, Vec2 pt) {
    if (!w || !w->visible) return nullptr;
    if (auto* s = dynamic_cast<SocketWidget*>(w))
        if (s->contains(pt)) return s;
    for (auto& c : w->children)
        if (auto* found = findSocket(c.get(), pt)) return found;
    return nullptr;
}

SocketWidget* NodeCanvas::socketAt(Vec2 pt) const {
    for (auto it = nodes.rbegin(); it != nodes.rend(); ++it)
        if (auto* s = findSocket(it->get(), pt)) return s;
    return nullptr;
}

void NodeCanvas::render() {
    canvas->clear(true);
    auto root = tvg::Scene::gen();

    // Background (screen space, always fills window)
    {
        auto bg = tvg::Shape::gen();
        bg->appendRect(0, 0, (float)cw, (float)ch, 0, 0);
        bg->fill(pal::CanvasBg.r, pal::CanvasBg.g, pal::CanvasBg.b, 255);
        root->push(std::move(bg));
    }

    // World scene — everything here is in world space; camera transform applied below.
    {
        auto world = tvg::Scene::gen();

        // Grid lines: single shape; step doubles until lines are >= 20px apart on screen.
        if (showGrid) {
            const float baseStep = 64.f;
            float screenStep = baseStep * camZoom;
            while (screenStep < 48.f) screenStep *= 2.f;
            float step = screenStep / camZoom;

            float wx0 = std::floor((-camPan.x) / camZoom / step) * step;
            float wy0 = std::floor((-camPan.y) / camZoom / step) * step;
            float wx1 = ((float)cw - camPan.x) / camZoom;
            float wy1 = ((float)ch - camPan.y) / camZoom;

            auto grid = tvg::Shape::gen();
            for (float gx = wx0; gx <= wx1; gx += step) {
                grid->moveTo(gx, wy0);
                grid->lineTo(gx, wy1);
            }
            for (float gy = wy0; gy <= wy1; gy += step) {
                grid->moveTo(wx0, gy);
                grid->lineTo(wx1, gy);
            }
            grid->stroke(1.f);
            grid->stroke(45, 45, 55, 60);
            grid->fill(0, 0, 0, 0);
            world->push(std::move(grid));
        }

        wireLayer.draw(*world);
        for (auto& n : nodes) n->drawAll(*world);
        drawRubberBand(*world);

        tvg::Matrix mat = {
            camZoom, 0.f,     camPan.x,
            0.f,     camZoom, camPan.y,
            0.f,     0.f,     1.f
        };
        world->transform(mat);
        root->push(std::move(world));
    }

    if (overlayFn) overlayFn(*root);

    canvas->push(std::move(root));
    canvas->draw();
    canvas->sync();
}

Widget* NodeCanvas::hitTest(Vec2 pt) {
    for (auto it = nodes.rbegin(); it != nodes.rend(); ++it)
        if (auto* h = (*it)->hitTest(pt)) return h;
    return nullptr;
}

void NodeCanvas::onMouseDown(float x, float y, int btn) {
    lastMouse = {x, y};

    // Start canvas pan with middle button, or Alt+left as a fallback gesture.
    if (btn == SDL_BUTTON_MIDDLE ||
        (btn == SDL_BUTTON_LEFT && (SDL_GetModState() & SDL_KMOD_ALT))) {
        isPanning = true;
        panButton = btn;
        return;
    }

    Vec2 pt = screenToWorld({x, y});

    // Right-click: disconnect socket, delete node, or remove wire.
    if (btn == SDL_BUTTON_RIGHT) {
        if (auto* sock = socketAt(pt)) {
            wireLayer.disconnectSocket(sock);
        } else if (Widget* hit = hitTest(pt)) {
            Widget* w = hit;
            Node*   n = nullptr;
            while (w) { if ((n = dynamic_cast<Node*>(w))) break; w = w->parent; }
            if (n) {
                for (auto& child : n->children)
                    if (auto* s = dynamic_cast<SocketWidget*>(child.get()))
                        wireLayer.disconnectSocket(s);
                nodes.erase(std::remove_if(nodes.begin(), nodes.end(),
                    [n](const auto& owned){ return owned.get() == n; }), nodes.end());
                if (captured && (captured == n || captured->parent == n))
                    captured = nullptr;
            }
        } else {
            int idx = wireLayer.wireAt(pt);
            if (idx >= 0) wireLayer.removeWire(idx);
        }
        return;
    }

    // Socket click → wire drag (check before general hit test).
    if (auto* sock = socketAt(pt)) {
        wireLayer.beginDraft(sock, pt);
        isWireDrag = true;
        return;
    }

    Widget* hit = hitTest(pt);

    // Left-click on empty canvas: start rubber-band selection.
    if (!hit) {
        if (!(SDL_GetModState() & SDL_KMOD_SHIFT)) clearSelection();
        isRubberBand     = true;
        rubberBandStart  = rubberBandEnd = pt;
        return;
    }

    if (auto* s = dynamic_cast<SocketWidget*>(hit)) {
        wireLayer.beginDraft(s, pt);
        isWireDrag = true;
        return;
    }

    captured          = hit;
    capturedIsDrag    = false;
    capturedIsResize  = false;

    // Shift+click on a node title bar: toggle selection without starting a drag.
    if (auto* node = dynamic_cast<Node*>(hit)) {
        if (SDL_GetModState() & SDL_KMOD_SHIFT) {
            node->selected = !node->selected;
            captured = nullptr;
            return;
        }
        // Resize handle takes priority over title-bar drag.
        if (node->resizeHandleHit(pt)) {
            capturedIsResize = true;
            return;
        }
        capturedIsDrag = node->titleBarHit(pt);
        lastSelected   = node;
        // Title-bar click without shift: clear others and select this node.
        if (capturedIsDrag) {
            if (!node->selected) clearSelection();
            node->selected = true;
        }
    }

    hit->onMouseDown(pt, btn);
}

void NodeCanvas::onMouseUp(float x, float y, int btn) {
    if (isPanning && btn == panButton) { isPanning = false; return; }

    Vec2 pt = screenToWorld({x, y});

    if (isWireDrag) {
        wireLayer.completeDraft(socketAt(pt));
        isWireDrag = false;
        return;
    }

    if (isRubberBand) {
        isRubberBand = false;
        float x0 = std::min(rubberBandStart.x, rubberBandEnd.x);
        float y0 = std::min(rubberBandStart.y, rubberBandEnd.y);
        float x1 = std::max(rubberBandStart.x, rubberBandEnd.x);
        float y1 = std::max(rubberBandStart.y, rubberBandEnd.y);
        for (auto& n : nodes) {
            Vec2 np = n->localPos;
            if (np.x < x1 && np.x + n->width  > x0 &&
                np.y < y1 && np.y + n->height > y0)
                n->selected = true;
        }
        return;
    }

    if (captured) {
        captured->onMouseUp(pt, btn);
        captured = nullptr;
    }
}

void NodeCanvas::onMouseMove(float x, float y, float dx, float dy) {
    lastMouse = {x, y};

    if (isPanning) {
        Vec2 panDelta = inverseRotateScreenDelta({dx, dy});
        camPan.x += panDelta.x;
        camPan.y += panDelta.y;
        return;
    }

    Vec2 pt = screenToWorld({x, y});
    Vec2 screenDelta = inverseRotateScreenDelta({dx, dy});
    Vec2 worldDelta = {screenDelta.x / camZoom, screenDelta.y / camZoom};

    if (isWireDrag) {
        wireLayer.updateDraft(pt);
        return;
    }

    if (isRubberBand) {
        rubberBandEnd = pt;
        return;
    }

    if (!captured) return;

    if (auto* node = dynamic_cast<Node*>(captured)) {
        if (capturedIsResize) {
            node->setWidth(pt.x - node->localPos.x);
            return;
        }
        if (capturedIsDrag) {
            // Move all selected nodes together; fall back to just this node.
            if (node->selected) {
                for (auto& n : nodes)
                    if (n->selected) n->onDrag(worldDelta);
            } else {
                node->onDrag(worldDelta);
            }
        }
        return;
    }

    captured->onMouseMove(pt, worldDelta);
}

void NodeCanvas::onMouseWheel(float x, float y, float delta) {
    Vec2 cursor = {x, y};
    Vec2 world = screenToWorld(cursor);
    Vec2 unrotatedCursor = inverseRotateScreen(cursor);
    float factor = delta > 0.f ? 1.1f : 1.f / 1.1f;
    camZoom = std::clamp(camZoom * factor, 0.35f, 3.f);
    camPan.x = unrotatedCursor.x - world.x * camZoom;
    camPan.y = unrotatedCursor.y - world.y * camZoom;
}

Vec2 NodeCanvas::inverseRotateScreen(Vec2 point) const {
    float angle = getRotationFX();
    if (std::fabs(angle) < 0.001f) return point;

    constexpr float kDegToRad = 3.14159265358979323846f / 180.f;
    float radians = -angle * kDegToRad;
    float cosA = std::cos(radians);
    float sinA = std::sin(radians);
    float cx = cw * 0.5f;
    float cy = ch * 0.5f;
    float px = point.x - cx;
    float py = point.y - cy;
    return {cx + px * cosA - py * sinA,
            cy + px * sinA + py * cosA};
}

Vec2 NodeCanvas::inverseRotateScreenDelta(Vec2 delta) const {
    float angle = getRotationFX();
    if (std::fabs(angle) < 0.001f) return delta;

    constexpr float kDegToRad = 3.14159265358979323846f / 180.f;
    float radians = -angle * kDegToRad;
    float cosA = std::cos(radians);
    float sinA = std::sin(radians);
    return {delta.x * cosA - delta.y * sinA,
            delta.x * sinA + delta.y * cosA};
}

Vec2 NodeCanvas::screenToWorld(Vec2 s) const {
    Vec2 unrotated = inverseRotateScreen(s);
    return {(unrotated.x - camPan.x) / camZoom,
            (unrotated.y - camPan.y) / camZoom};
}

Vec2 NodeCanvas::worldToScreen(Vec2 w) const {
    return {w.x * camZoom + camPan.x,
            w.y * camZoom + camPan.y};
}

bool NodeCanvas::patchBounds(float& minX, float& minY, float& maxX, float& maxY) const {
    if (nodes.empty()) return false;

    minX = nodes.front()->localPos.x;
    minY = nodes.front()->localPos.y;
    maxX = nodes.front()->localPos.x + nodes.front()->width;
    maxY = nodes.front()->localPos.y + nodes.front()->height;

    for (const auto& n : nodes) {
        minX = std::min(minX, n->localPos.x);
        minY = std::min(minY, n->localPos.y);
        maxX = std::max(maxX, n->localPos.x + n->width);
        maxY = std::max(maxY, n->localPos.y + n->height);
    }
    return true;
}

bool NodeCanvas::selectedBounds(float& minX, float& minY, float& maxX, float& maxY) const {
    const Node* first = nullptr;
    for (const auto& n : nodes) {
        if (n->selected) {
            first = n.get();
            break;
        }
    }
    if (!first) return false;

    minX = first->localPos.x;
    minY = first->localPos.y;
    maxX = first->localPos.x + first->width;
    maxY = first->localPos.y + first->height;

    for (const auto& n : nodes) {
        if (!n->selected) continue;
        minX = std::min(minX, n->localPos.x);
        minY = std::min(minY, n->localPos.y);
        maxX = std::max(maxX, n->localPos.x + n->width);
        maxY = std::max(maxY, n->localPos.y + n->height);
    }
    return true;
}

void NodeCanvas::panToPatchCenter() {
    float minX = 0.f, minY = 0.f, maxX = 0.f, maxY = 0.f;
    if (!patchBounds(minX, minY, maxX, maxY)) return;

    float centerX = (minX + maxX) * 0.5f;
    float centerY = (minY + maxY) * 0.5f;
    camPan.x = cw * 0.5f - centerX * camZoom;
    camPan.y = ch * 0.5f - centerY * camZoom;
}

void NodeCanvas::zoomToPatchExtent() {
    float minX = 0.f, minY = 0.f, maxX = 0.f, maxY = 0.f;
    if (!patchBounds(minX, minY, maxX, maxY)) return;

    constexpr float kWorldPadding = 80.f;
    constexpr float kScreenPadding = 24.f;

    float width = std::max(1.f, (maxX - minX) + kWorldPadding * 2.f);
    float height = std::max(1.f, (maxY - minY) + kWorldPadding * 2.f);
    float availW = std::max(1.f, cw - kScreenPadding * 2.f);
    float availH = std::max(1.f, ch - kScreenPadding * 2.f);

    float zoomX = availW / width;
    float zoomY = availH / height;
    camZoom = std::clamp(std::min(zoomX, zoomY), 0.35f, 3.f);

    panToPatchCenter();
}

void NodeCanvas::zoomToSelection() {
    float minX = 0.f, minY = 0.f, maxX = 0.f, maxY = 0.f;
    if (!selectedBounds(minX, minY, maxX, maxY)) {
        zoomToPatchExtent();
        return;
    }

    constexpr float kWorldPadding = 48.f;
    constexpr float kScreenPadding = 24.f;

    float width = std::max(1.f, (maxX - minX) + kWorldPadding * 2.f);
    float height = std::max(1.f, (maxY - minY) + kWorldPadding * 2.f);
    float availW = std::max(1.f, cw - kScreenPadding * 2.f);
    float availH = std::max(1.f, ch - kScreenPadding * 2.f);

    float zoomX = availW / width;
    float zoomY = availH / height;
    camZoom = std::clamp(std::min(zoomX, zoomY), 0.35f, 3.f);

    float centerX = (minX + maxX) * 0.5f;
    float centerY = (minY + maxY) * 0.5f;
    camPan.x = cw * 0.5f - centerX * camZoom;
    camPan.y = ch * 0.5f - centerY * camZoom;
}
