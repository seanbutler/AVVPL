#pragma once
#include "types.h"
#include <thorvg.h>
#include <vector>
#include <algorithm>

class SocketWidget;
class Widget;

struct Wire {
    SocketWidget* from;      // output socket
    SocketWidget* to;        // input socket
    float         activity = 0.f;  // 0 = idle, 1 = fully active; decays each tick
};

class WireLayer {
public:
    std::vector<Wire> wires;

    SocketWidget* draftFrom = nullptr;
    Vec2          draftEnd  = {};
    bool          hasDraft  = false;

    void beginDraft (SocketWidget* from, Vec2 mousePos);
    void updateDraft(Vec2 mousePos);
    // Returns the input socket that was connected, or nullptr.
    SocketWidget* completeDraft(SocketWidget* dropTarget);
    void cancelDraft();

    // Connect output -> input. Trigger inputs allow multiple incoming wires;
    // CV/Audio inputs remain single-source.
    void connect         (SocketWidget* from, SocketWidget* to);
    void disconnectSocket(SocketWidget* sock);
    void removeWire      (int idx);

    // Returns index into wires[] of the wire nearest to pt, or -1 if none within threshold.
    int  wireAt(Vec2 pt, float threshold = 6.f) const;

    // Walk widget tree collecting all SocketWidgets.
    SocketWidget* findSocketAt(Vec2 worldPt, const std::vector<std::unique_ptr<Widget>>& roots) const;

    // Copy each output socket's value to connected input sockets.
    // Trigger inputs OR pulses from all incoming trigger wires.
    // Call once per tick, after all nodes have written their outputs.
    void propagate();

    void draw(tvg::Scene& scene) const;

private:
    static void drawWire(tvg::Scene&, Vec2 a, Vec2 b, Color4 c, float sw);
};
