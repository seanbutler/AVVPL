#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <thorvg.h>

#include "ui/node_canvas.h"
#include "ui/node_registry.h"
#include "ui/graph_io.h"
#include "ui/palette.h"
#include "ui/timer_node.h"
#include "ui/tone_node.h"
#include "ui/envelope_node.h"
#include "ui/number_node.h"
#include "ui/button_node.h"
#include "ui/waveform_node.h"
#include "ui/wave_mix_node.h"
#include "ui/pulse_node.h"
#include "ui/clock_div_node.h"
#include "ui/tempo_node.h"
#include "ui/step_seq_node.h"
#include "ui/trig_seq_node.h"
#include "ui/trig_seq8_node.h"
#include "ui/trig_seq32_node.h"
#include "ui/step_router_node.h"
#include "ui/scale_node.h"
#include "ui/quantise_node.h"
#include "ui/poly_node.h"
#include "ui/scope_node.h"
#include "ui/mux_node.h"
#include "ui/switch_node.h"
#include "ui/lfo_node.h"
#include "ui/step_seq8_node.h"
#include "ui/step_seq32_node.h"
#include "ui/trail_node.h"
#include "ui/color_fx_node.h"
#include "ui/rotation_fx_node.h"
#include "ui/transport_bar.h"

#include <SDL3/SDL_dialog.h>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <string>

static int W = 1280;
static int H = 800;


// ── File dialog ───────────────────────────────────────────────────────────────

struct PendingFile {
    std::mutex  mtx;
    std::string path;
    bool        ready    = false;
    bool        isSave   = false;
    bool        additive = false;
};

static void SDLCALL dialogCb(void* userdata, const char* const* filelist, int /*filter*/) {
    auto* pf = static_cast<PendingFile*>(userdata);
    std::lock_guard<std::mutex> lk(pf->mtx);
    pf->path  = (filelist && filelist[0]) ? filelist[0] : "";
    pf->ready = true;
}

static const SDL_DialogFileFilter kJsonFilter[] = {
    { "AVVPL graph", "json" },
    { "All files",   "*"    },
};

static void colorModFromFX(float hue, float saturation, float brightness,
                           float& r, float& g, float& b);

static std::string defaultGraphPath() {
    // Use the executable's directory so the dialog opens next to the binary.
    const char* base = SDL_GetBasePath();
    std::string path = base ? std::string(base) + "graph.json" : "graph.json";
    return path;
}

static void openSaveDialog(SDL_Window* win, PendingFile& pf) {
    std::lock_guard<std::mutex> lk(pf.mtx);
    pf.ready  = false;
    pf.isSave = true;
    static std::string def = defaultGraphPath();
    SDL_ShowSaveFileDialog(dialogCb, &pf, win, kJsonFilter, 2, def.c_str());
}

static void openLoadDialog(SDL_Window* win, PendingFile& pf, bool additive = false) {
    std::lock_guard<std::mutex> lk(pf.mtx);
    pf.ready    = false;
    pf.isSave   = false;
    pf.additive = additive;
    static std::string def = defaultGraphPath();
    SDL_ShowOpenFileDialog(dialogCb, &pf, win, kJsonFilter, 2, def.c_str(), false);
}

// ── Register all node types ───────────────────────────────────────────────────

static void registerNodes() {
    auto& reg = NodeRegistry::get();
    using C = NodeCategory;

    // Sound
    reg.reg("Tone",       "Tone",       C::Sound,
            [](Vec2 pos){ return std::make_unique<ToneNode>(pos); });
    reg.reg("Envelope",   "Envelope",   C::Sound,
            [](Vec2 pos){ return std::make_unique<EnvelopeNode>(pos); });
    reg.reg("Waveform",   "Waveform",   C::Sound,
            [](Vec2 pos){ return std::make_unique<WaveformNode>(pos); });
    reg.reg("Wave Mix",   "Wave Mix",   C::Sound,
            [](Vec2 pos){ return std::make_unique<WaveMixNode>(pos); });

    // Sound
    reg.reg("LFO",        "LFO",        C::Sound,
            [](Vec2 pos){ return std::make_unique<LfoNode>(pos); });

    // Timing
    reg.reg("Tempo",      "Tempo",      C::Timing,
            [](Vec2 pos){ return std::make_unique<TempoNode>(pos); });
    reg.reg("Clock Div",  "Clock Div",  C::Timing,
            [](Vec2 pos){ return std::make_unique<ClockDivNode>(pos); });
    reg.reg("Loop",       "Loop",       C::Timing,
            [](Vec2 pos){ return std::make_unique<LoopTimerNode>(pos); });
    reg.reg("Timer",      "Timer",      C::Timing,
            [](Vec2 pos){ return std::make_unique<TimerNode>(pos); });
    reg.reg("Pulse",      "Pulse",      C::Timing,
            [](Vec2 pos){ return std::make_unique<PulseNode>(pos); });

    // Sequence
    reg.reg("Sequencer CV 8",   "Seq CV 8",   C::Sequence,
            [](Vec2 pos){ return std::make_unique<StepSeq8Node>(pos); });
    reg.reg("Sequencer CV",     "Seq CV",     C::Sequence,
            [](Vec2 pos){ return std::make_unique<StepSeqNode>(pos); });
    reg.reg("Sequencer CV 32",  "Seq CV 32",  C::Sequence,
            [](Vec2 pos){ return std::make_unique<StepSeq32Node>(pos); });
        reg.reg("Sequencer Trig 8", "Seq Trig 8", C::Sequence,
            [](Vec2 pos){ return std::make_unique<TrigSeq8Node>(pos); });
        reg.reg("Sequencer Trig",   "Seq Trig 16", C::Sequence,
            [](Vec2 pos){ return std::make_unique<TrigSeqNode>(pos); });
        reg.reg("Sequencer Trig 32", "Seq Trig 32", C::Sequence,
            [](Vec2 pos){ return std::make_unique<TrigSeq32Node>(pos); });
    reg.reg("Sequencer Router", "Seq Router", C::Sequence,
            [](Vec2 pos){ return std::make_unique<StepRouterNode>(pos); });

    // Utility
    reg.reg("Mux",        "Mux",        C::Utility,
            [](Vec2 pos){ return std::make_unique<MuxNode>(pos); });
        reg.reg("Switch",     "Switch",     C::Utility,
            [](Vec2 pos){ return std::make_unique<SwitchNode>(pos); });
    reg.reg("Number",     "Number",     C::Utility,
            [](Vec2 pos){ return std::make_unique<NumberNode>(pos); });
    reg.reg("Scale",      "Scale",      C::Utility,
            [](Vec2 pos){ return std::make_unique<ScaleNode>(pos); });
    reg.reg("Quantise",   "Quantise",   C::Utility,
            [](Vec2 pos){ return std::make_unique<QuantiseNode>(pos); });
    reg.reg("Button",     "Button",     C::Utility,
            [](Vec2 pos){ return std::make_unique<ButtonNode>(pos); });

    // Display
    reg.reg("Scope",      "Scope",      C::Display,
            [](Vec2 pos){ return std::make_unique<ScopeNode>(pos); });
    reg.reg("Polygon",    "Polygon",    C::Display,
            [](Vec2 pos){ return std::make_unique<PolyNode>(pos); });
    reg.reg("Trail",      "Trail",      C::Display,
            [](Vec2 pos){ return std::make_unique<TrailNode>(pos); });
    reg.reg("Color FX",   "Color FX",   C::Display,
            [](Vec2 pos){ return std::make_unique<ColorFXNode>(pos); });
    reg.reg("Rotation FX", "Rotation FX", C::Display,
            [](Vec2 pos){ return std::make_unique<RotationFXNode>(pos); });
}

// ── Main ──────────────────────────────────────────────────────────────────────

int main(int /*argc*/, char* /*argv*/[])
{
    if (tvg::Initializer::init(tvg::CanvasEngine::Sw, 0) != tvg::Result::Success) {
        SDL_Log("ThorVG init failed");
        return EXIT_FAILURE;
    }

    NodeCanvas::loadFont("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "DejaVuSans");

    // Ask for small audio buffers: SDL's default adds noticeable output latency, which
    // makes sounds land after the sequencer step that triggered them is highlighted.
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "256");

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO)) {
        SDL_Log("SDL_Init: %s", SDL_GetError());
        tvg::Initializer::term(tvg::CanvasEngine::Sw);
        return EXIT_FAILURE;
    }

    SDL_Window*   window   = SDL_CreateWindow("AVVPL — Node Graph", W, H, SDL_WINDOW_RESIZABLE);
    SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, nullptr) : nullptr;
    if (!renderer) {
        SDL_Log("SDL_CreateRenderer: %s", SDL_GetError());
        SDL_Quit();
        tvg::Initializer::term(tvg::CanvasEngine::Sw);
        return EXIT_FAILURE;
    }

    // Query actual window size — the WM may have adjusted it after creation.
    SDL_GetWindowSize(window, &W, &H);

    SDL_Texture* tex = SDL_CreateTexture(renderer,
                                         SDL_PIXELFORMAT_ARGB8888,
                                         SDL_TEXTUREACCESS_STREAMING, W, H);
    if (!tex) {
        SDL_Log("SDL_CreateTexture: %s", SDL_GetError());
        SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        tvg::Initializer::term(tvg::CanvasEngine::Sw);
        return EXIT_FAILURE;
    }

    registerNodes();

    const int kTBarH = (int)TransportBar::kH;

    // Render-target texture for the trail/persistence effect.
    SDL_Texture* trailTex = SDL_CreateTexture(renderer,
                                              SDL_PIXELFORMAT_ARGB8888,
                                              SDL_TEXTUREACCESS_TARGET, W, H - kTBarH);
    if (trailTex) {
        SDL_SetRenderTarget(renderer, trailTex);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        SDL_SetRenderTarget(renderer, nullptr);
    }
    NodeCanvas nc(W, H - kTBarH);

    PendingFile pendingFile;

    TransportBar tbar(nc, W,
        [&]{ openSaveDialog(window, pendingFile); },
        [&]{ openLoadDialog(window, pendingFile, false); },
        [&]{ openLoadDialog(window, pendingFile, true);  });

    Palette palette(H - kTBarH, nc);
    nc.setOverlay([&palette](tvg::Scene& s){ palette.draw(s); });

    // Transport bar renders into its own 1-px-per-unit scene above the canvas.
    SDL_Texture* tbarTex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                              SDL_TEXTUREACCESS_STREAMING,
                                              W, kTBarH);

    bool   running  = true;
    SDL_Event ev;
    Uint64 lastTick  = SDL_GetTicksNS();
    double accumulator = 0.0;
    static constexpr double kFixedStep = 0.001; // 1ms logic tick

    while (running) {
        Uint64 now = SDL_GetTicksNS();
        double dt  = (now - lastTick) * 1e-9;
        lastTick   = now;
        if (dt > 0.1) dt = 0.1; // clamp runaway frames

        while (SDL_PollEvent(&ev)) {
            switch (ev.type) {
                case SDL_EVENT_QUIT:
                    running = false;
                    break;

                case SDL_EVENT_WINDOW_RESIZED:
                    W = ev.window.data1;
                    H = ev.window.data2;
                    SDL_DestroyTexture(tex);
                    tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                            SDL_TEXTUREACCESS_STREAMING, W, H - kTBarH);
                    SDL_DestroyTexture(tbarTex);
                    tbarTex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                                SDL_TEXTUREACCESS_STREAMING, W, kTBarH);
                    SDL_DestroyTexture(trailTex);
                    trailTex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                                 SDL_TEXTUREACCESS_TARGET, W, H - kTBarH);
                    if (trailTex) {
                        SDL_SetRenderTarget(renderer, trailTex);
                        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
                        SDL_RenderClear(renderer);
                        SDL_SetRenderTarget(renderer, nullptr);
                    }
                    nc.resize(W, H - kTBarH);
                    palette.resize(H - kTBarH);
                    tbar.resize(W);
                    break;

                case SDL_EVENT_KEY_DOWN:
                    if (ev.key.key == SDLK_ESCAPE) running = false;
                    if (ev.key.key == SDLK_DELETE || ev.key.key == SDLK_BACKSPACE)
                        nc.deleteSelected();
                    if (ev.key.key == SDLK_S && (ev.key.mod & SDL_KMOD_CTRL))
                        openSaveDialog(window, pendingFile);
                    if (ev.key.key == SDLK_O && (ev.key.mod & SDL_KMOD_CTRL)) {
                        bool additive = (ev.key.mod & SDL_KMOD_SHIFT) != 0;
                        openLoadDialog(window, pendingFile, additive);
                    }
                    if (ev.key.key == SDLK_D && (ev.key.mod & SDL_KMOD_CTRL))
                        if (auto* sel = nc.selectedNode()) duplicateNode(nc, sel);
                    if (ev.key.key == SDLK_F11) {
                        bool fs = (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
                        SDL_SetWindowFullscreen(window, !fs);
                    }
                    break;

                case SDL_EVENT_MOUSE_BUTTON_DOWN: {
                    float mx = ev.button.x, my = ev.button.y;
                    if (tbar.onMouseDown(mx, my)) break;
                    float cy = my - kTBarH;
                    if (!palette.onMouseDown(mx, cy))
                        nc.onMouseDown(mx, cy, ev.button.button);
                    break;
                }

                case SDL_EVENT_MOUSE_BUTTON_UP:
                    nc.onMouseUp(ev.button.x, ev.button.y - kTBarH, ev.button.button);
                    break;

                case SDL_EVENT_WINDOW_MOUSE_LEAVE:
                    palette.onMouseLeave();
                    break;

                case SDL_EVENT_MOUSE_MOTION:
                    palette.onMouseMove(ev.motion.x, ev.motion.y - kTBarH);
                    nc.onMouseMove(ev.motion.x, ev.motion.y - kTBarH,
                                   ev.motion.xrel, ev.motion.yrel);
                    break;

                case SDL_EVENT_MOUSE_WHEEL:
                    if (!palette.contains(ev.wheel.mouse_x, ev.wheel.mouse_y - kTBarH))
                        nc.onMouseWheel(ev.wheel.mouse_x, ev.wheel.mouse_y - kTBarH, ev.wheel.y);
                    break;
            }
        }

        // Check for a completed file dialog
        {
            std::lock_guard<std::mutex> lk(pendingFile.mtx);
            if (pendingFile.ready && !pendingFile.path.empty()) {
                if (pendingFile.isSave)        graphSave(nc, pendingFile.path);
                else if (pendingFile.additive) graphLoadAdditive(nc, pendingFile.path);
                else                           graphLoad(nc, pendingFile.path);

                // Show filename in window title bar
                std::string fname = pendingFile.path;
                auto slash = fname.find_last_of("/\\");
                if (slash != std::string::npos) fname = fname.substr(slash + 1);
                SDL_SetWindowTitle(window,
                    ("AVVPL — " + fname).c_str());
            }
            pendingFile.ready = false;
        }

        // Only advance the simulation clock while playing; pausing/stopping
        // must not let time pile up and fire as a burst when play resumes.
        if (nc.transport() == NodeCanvas::Transport::Playing) {
            accumulator += dt;
            while (accumulator >= kFixedStep) {
                nc.tick((float)kFixedStep);
                accumulator -= kFixedStep;
            }
        } else {
            accumulator = 0.0;
        }

        nc.render();

        // Render transport bar into its own SW buffer
        {
            std::vector<uint32_t> tbarBuf(W * kTBarH, 0);
            auto tbarCanvas = tvg::SwCanvas::gen();
            tbarCanvas->target(tbarBuf.data(), W, W, kTBarH, tvg::SwCanvas::ARGB8888S);
            auto scene = tvg::Scene::gen();
            tbar.draw(*scene);
            tbarCanvas->push(std::move(scene));
            tbarCanvas->draw();
            tbarCanvas->sync();
            SDL_UpdateTexture(tbarTex, nullptr, tbarBuf.data(), W * sizeof(uint32_t));
        }

        SDL_FRect tbarRect   = { 0, 0,            (float)W, (float)kTBarH        };
        SDL_FRect canvasRect = { 0, (float)kTBarH, (float)W, (float)(H - kTBarH) };

        SDL_UpdateTexture(tex, nullptr, nc.pixels(), nc.canvasW() * sizeof(uint32_t));

        float trailDecay = NodeCanvas::getTrailDecay();
        float colorR = 1.f, colorG = 1.f, colorB = 1.f;
        colorModFromFX(NodeCanvas::getColorHue(),
                       NodeCanvas::getColorSaturation(),
                       NodeCanvas::getColorBrightness(),
                       colorR, colorG, colorB);
        float rotation = NodeCanvas::getRotationFX();

        SDL_SetTextureColorModFloat(tex, colorR, colorG, colorB);

        if (trailDecay > 0.001f && trailTex) {
            // Exponential persistence: the 0.98 setting retains 98% per 1/60 s.
            float frameRetention = std::pow(trailDecay, dt * 60.f);
            SDL_SetRenderTarget(renderer, trailTex);
            SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
            uint8_t srcAlpha = (uint8_t)((1.f - frameRetention) * 255.f);
            SDL_SetTextureAlphaMod(tex, srcAlpha);
            SDL_RenderTexture(renderer, tex, nullptr, nullptr);
            SDL_SetRenderTarget(renderer, nullptr);

            SDL_SetTextureBlendMode(trailTex, SDL_BLENDMODE_NONE);
            SDL_SetTextureAlphaMod(trailTex, 255);
            SDL_SetTextureColorModFloat(trailTex, colorR, colorG, colorB);
            SDL_RenderClear(renderer);
            SDL_RenderTexture(renderer, tbarTex, nullptr, &tbarRect);
            if (std::fabs(rotation) > 0.001f)
                SDL_RenderTextureRotated(renderer, trailTex, nullptr, &canvasRect,
                                         rotation, nullptr, SDL_FLIP_NONE);
            else
                SDL_RenderTexture(renderer, trailTex, nullptr, &canvasRect);
        } else {
            SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_NONE);
            SDL_SetTextureAlphaMod(tex, 255);
            SDL_RenderClear(renderer);
            SDL_RenderTexture(renderer, tbarTex, nullptr, &tbarRect);
            if (std::fabs(rotation) > 0.001f)
                SDL_RenderTextureRotated(renderer, tex, nullptr, &canvasRect,
                                         rotation, nullptr, SDL_FLIP_NONE);
            else
                SDL_RenderTexture(renderer, tex, nullptr, &canvasRect);
        }

        SDL_RenderPresent(renderer);
    }

    SDL_DestroyTexture(trailTex);
    SDL_DestroyTexture(tbarTex);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    tvg::Initializer::term(tvg::CanvasEngine::Sw);
    return EXIT_SUCCESS;
}

static void colorModFromFX(float hue, float saturation, float brightness,
                           float& r, float& g, float& b) {
    r = g = b = 1.f;
    hue = std::fmod(hue, 360.f);
    if (hue < 0.f) hue += 360.f;

    saturation = std::clamp(saturation, 0.f, 2.f);
    if (hue > 0.001f && saturation > 0.f) {
        float c = 1.f;
        float x = c * (1.f - std::fabs(std::fmod(hue / 60.f, 2.f) - 1.f));
        float hr = 1.f, hg = 1.f, hb = 1.f;
        if (hue < 60.f)       { hr=c; hg=x; hb=0.f; }
        else if (hue < 120.f) { hr=x; hg=c; hb=0.f; }
        else if (hue < 180.f) { hr=0.f; hg=c; hb=x; }
        else if (hue < 240.f) { hr=0.f; hg=x; hb=c; }
        else if (hue < 300.f) { hr=x; hg=0.f; hb=c; }
        else                  { hr=c; hg=0.f; hb=x; }

        float amount = std::clamp(saturation, 0.f, 1.f);
        r = 1.f - (1.f - hr) * amount;
        g = 1.f - (1.f - hg) * amount;
        b = 1.f - (1.f - hb) * amount;
    }

    brightness = std::clamp(brightness, 0.f, 2.f);
    r = std::clamp(r * brightness, 0.f, 2.f);
    g = std::clamp(g * brightness, 0.f, 2.f);
    b = std::clamp(b * brightness, 0.f, 2.f);
}
