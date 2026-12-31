// Knotz - a looper you can cut and splice while it runs. The sound is made in kn_engine.h; this file is the front panel:
// parameters, the function buttons, the second head's three stored settings, programs and the status words.
//
// input -> (+ the loop, on a rewriting pass: Feed, cuts, Decay) -> history -> loop = a list of pieces of it
// loop -> main head and second head -> Head Mix -> Dry / Loop -> Output
//
// Every function button is a toggle: on = running or waiting for the grid. One runs at a time. Loops are not saved with
// the project. MIT, (c) 2026 GreasyCratez.
#include "mpc_plugin.h"
#include "gc_preset_report.h"
#include "kn_engine.h"

#include <atomic>
#include <cstdio>
#include <initializer_list>
#include <utility>

namespace {
// Order and ids are permanent once released.
enum P { pLevel, pDryLoop, pDecay, pHeadMix, pPitch, pStutter, pLowCut, pHighCut,
         pRecord, pOverdub, pReplace, pInsert, pMultiply, pPaste, pUndo, pMute, pRestart, pClear,
         pQuant, pScroll, pScrollDiv, pKeep, pGlide, pReverse, pDrift, pFeed, pSlot, pAuto, pOn,
         pStatus, pUndos, pTime,
         pSlots, bShuffle = pSlots + 15, bSlip, bStuck, bGaps, bLies, bFray, bDrag, bBend, kCount };
// What each of the three stored head settings holds, and the panel control that shows it.
enum F { fPitch, fReverse, fStutter, fDrift, fFeed, kFields };
const int kFace[kFields] = {pPitch, pReverse, pStutter, pDrift, pFeed};
inline int slotParam(int slot, int f) { return pSlots + slot * kFields + f; }

enum St { sEmpty, sPlay, sMuted, sRec, sDub, sRep, sIns, sMul, sPaste, sScroll,
          sWaitRec, sWaitDub, sWaitRep, sWaitIns, sWaitMul, sWaitPaste, sWaitStop, sWaitMute, sWaitRestart, sFull, sCount };
}

class Knotz : public mpc::Plugin
{
    static mpc::PluginInfo infoForHost()
    {
        mpc::PluginInfo i;
        i.name = "Knotz"; i.vendor = "GreasyCratez";
        i.uniqueId = MPC_FOURCC('K', 'n', 'o', 'z');
        i.version = 1000; i.isInstrument = false;
        i.numInputs = i.numOutputs = 2; i.tailSamples = 44100 * 40;
        return i;
    }

public:
    kn::Engine engine;                     // public: the tests look at what it did

    Knotz() : mpc::Plugin(infoForHost())
    {
        const std::vector<std::string> stutters = {"Loop",
            "1/2 dot", "1/2", "1/2 trip", "1/4 dot", "1/4", "1/4 trip", "1/8 dot", "1/8", "1/8 trip",
            "1/16 dot", "1/16", "1/16 trip", "1/32 dot", "1/32", "1/32 trip", "1/64 dot", "1/64", "1/64 trip"};
        addParam(mpc::floatParam("level", "Output", -24, 12, 0, "", 1));             // harmless when the host nudges it
        addParam(mpc::intParam("dryloop", "Dry / Loop", 0, 100, 50, ""));
        addParam(mpc::intParam("decay", "Decay", 0, 100, 100, ""));
        addParam(mpc::intParam("headmix", "Head Mix", 0, 100, 0, ""));
        addParam(mpc::intParam("pitch", "Head Pitch", -24, 24, 0, ""));
        addParam(mpc::choiceParam("stutter", "Stutter", stutters, 0));
        addParam(mpc::intParam("lowcut", "Low Cut", 0, 100, 0, ""));
        addParam(mpc::intParam("highcut", "High Cut", 0, 100, 100, ""));
        addParam(mpc::boolParam("record", "Record", false));
        addParam(mpc::boolParam("overdub", "Overdub", false));
        addParam(mpc::boolParam("replace", "Replace", false));
        addParam(mpc::boolParam("insert", "Insert", false));
        addParam(mpc::boolParam("multiply", "Multiply", false));
        addParam(mpc::boolParam("paste", "Stutter Paste", false));
        addParam(mpc::boolParam("undo", "Undo", false));
        addParam(mpc::boolParam("mute", "Mute", false));
        addParam(mpc::boolParam("restart", "Restart", false));
        addParam(mpc::boolParam("clear", "Clear", false));
        addParam(mpc::choiceParam("quant", "Quantise", {"Off", "Step", "Bar"}, 0));
        addParam(mpc::intParam("scroll", "Scroll", 0, 32, 0, ""));
        addParam(mpc::choiceParam("scrolldiv", "Scroll Step", {"Whole", "Half", "Quarter", "Eighth", "16th"}, 2));
        addParam(mpc::boolParam("keep", "Keep", false));
        addParam(mpc::intParam("glide", "Glide", 0, 100, 0, ""));
        addParam(mpc::boolParam("reverse", "Reverse", false));
        addParam(mpc::intParam("drift", "Drift", -100, 100, 0, ""));
        addParam(mpc::intParam("feed", "Feed", 0, 100, 0, ""));
        addParam(mpc::choiceParam("slot", "Head", {"A", "B", "C"}, 0));
        addParam(mpc::boolParam("auto", "Auto", true));
        addParam(mpc::boolParam("on", "Engage", true));
        auto shown = [this](mpc::Param p) { p.automatable = false; addParam(p); };   // words the looper writes, not controls
        shown(mpc::choiceParam("status", "Status", {"EMPTY", "PLAYING", "MUTED", "RECORDING", "OVERDUBBING", "REPLACING", "INSERTING",
            "MULTIPLYING", "PASTING", "SCROLLED BACK", "WAIT: RECORD", "WAIT: OVERDUB", "WAIT: REPLACE", "WAIT: INSERT", "WAIT: MULTIPLY",
            "WAIT: PASTE", "WAIT: STOP", "WAIT: MUTE", "WAIT: RESTART", "ROPE FULL"}, 0));
        shown(mpc::intParam("undos", "Undo Left", 0, 65, 0, ""));                    // 33 and up: older levels were lost
        shown(mpc::floatParam("time", "Loop Time", 0, 40, 0, "", 1));
        static const char* const kIds[kFields] = {"pitch", "reverse", "stutter", "drift", "feed"};
        static const char* const kNames[kFields] = {"Pitch", "Reverse", "Stutter", "Drift", "Feed"};
        for (int k = 0; k < 3; k++)
        {
            char id[16], name[20];
            for (int f = 0; f < kFields; f++)
            {
                std::snprintf(id, sizeof id, "%c_%s", 'a' + k, kIds[f]);
                std::snprintf(name, sizeof name, "%c %s", 'A' + k, kNames[f]);
                if (f == fPitch) addParam(mpc::intParam(id, name, -24, 24, 0, ""));
                else if (f == fReverse) addParam(mpc::boolParam(id, name, false));
                else if (f == fStutter) addParam(mpc::choiceParam(id, name, stutters, 0));
                else if (f == fDrift) addParam(mpc::intParam(id, name, -100, 100, 0, ""));
                else addParam(mpc::intParam(id, name, 0, 100, 0, ""));
            }
        }
        static const char* const kBentId[7] = {"b_shuffle", "b_slip", "b_stuck", "b_gaps", "b_lies", "b_fray", "b_drag"};
        static const char* const kBent[7] = {"Shuffle", "Slip", "Stuck", "Gaps", "Lies", "Fray", "Drag"};
        for (int k = 0; k < 7; k++) addParam(mpc::intParam(kBentId[k], kBent[k], 0, 100, 0, ""));
        addParam(mpc::boolParam("b_bend", "Bend", false));
        programs();
        setProgram(0);                       // the loaded state is Init
        dirty_.store(0);
    }

    void prepare(double rate, int) override
    {
        const double r = rate > 0 ? rate : 44100;
        if (r != rate_) { rate_ = r; engine.prepare(r); resync_.store(true, std::memory_order_release); }   // same rate: the loop stays
    }
    void reset() override { engine.quiet(); resync_.store(true, std::memory_order_release); }

    // Keeps the chosen stored setting and the panel controls equal. Called from whichever thread set a value: stores only.
    void parameterChanged(int i, float) override
    {
        if (i == pSlot) { for (int f = 0; f < kFields; f++) mirror(slotParam(getInt(pSlot), f), kFace[f]); return; }
        if (i >= pSlots && i < bShuffle)
        {
            const int k = (i - pSlots) / kFields, f = (i - pSlots) % kFields;
            if (k == getInt(pSlot)) mirror(i, kFace[f]);
            return;
        }
        for (int f = 0; f < kFields; f++)
            if (i == kFace[f]) { mirror(i, slotParam(getInt(pSlot), f)); return; }
    }

    static float lowHz(float x) { return 20.f * std::pow(25.f, x); }
    static float highHz(float x) { return 500.f * std::pow(40.f, x); }
    static float glideMs(float x) { return 6000.f * x * x; }

    bool formatValue(int i, float v, std::string& out) override
    {
        char s[32];
        const int n = int(std::floor(v + .5f));
        int f = -1;
        if (i >= pSlots && i < bShuffle) f = (i - pSlots) % kFields;
        for (int k = 0; k < kFields; k++) if (i == kFace[k]) f = k;
        if (i == pLevel) std::snprintf(s, sizeof s, v > .04f ? "+%.1f dB" : v < -.04f ? "%.1f dB" : "0.0 dB", double(v));
        else if (i == pDryLoop)
        {
            if (n == 50) std::snprintf(s, sizeof s, "Both");
            else if (n >= 100) std::snprintf(s, sizeof s, "Loop only");
            else if (n <= 0) std::snprintf(s, sizeof s, "Dry only");
            else std::snprintf(s, sizeof s, n < 50 ? "Dry +%d" : "Loop +%d", std::abs(n - 50) * 2);
        }
        else if (i == pDecay) { if (n >= 100) std::snprintf(s, sizeof s, "Forever"); else if (n <= 0) std::snprintf(s, sizeof s, "One pass"); else std::snprintf(s, sizeof s, "%d %%", n); }
        else if (i == pLowCut) { if (n == 0) std::snprintf(s, sizeof s, "Off"); else std::snprintf(s, sizeof s, "%.0f Hz", double(lowHz(v * .01f))); }
        else if (i == pHighCut)
        {
            if (n >= 100) std::snprintf(s, sizeof s, "Off");
            else if (highHz(v * .01f) < 1000) std::snprintf(s, sizeof s, "%.0f Hz", double(highHz(v * .01f)));
            else std::snprintf(s, sizeof s, "%.1f kHz", double(highHz(v * .01f)) * .001);
        }
        else if (f == fPitch) std::snprintf(s, sizeof s, n ? "%+d st" : "0 st", n);
        else if (f == fDrift) { if (n == 0) std::snprintf(s, sizeof s, "Still"); else std::snprintf(s, sizeof s, "%+d %%", n); }
        else if (f == fFeed) { if (n == 0) std::snprintf(s, sizeof s, "Off"); else std::snprintf(s, sizeof s, "%d %%", n); }
        else if (i == pGlide)
        {
            const float ms = glideMs(v * .01f);
            if (ms < 10) std::snprintf(s, sizeof s, "Off"); else if (ms < 1000) std::snprintf(s, sizeof s, "%.0f ms", double(ms)); else std::snprintf(s, sizeof s, "%.1f s", double(ms) * .001);
        }
        else if (i == pScroll) { if (n == 0) std::snprintf(s, sizeof s, "Now"); else std::snprintf(s, sizeof s, "%d back", n); }
        else if (i == pHeadMix) std::snprintf(s, sizeof s, "%d %%", n);
        else if (i == pUndos) { if (n > 32) std::snprintf(s, sizeof s, "%d, OLD GONE", n - 33); else std::snprintf(s, sizeof s, "%d", n); }
        else if (i == pTime) std::snprintf(s, sizeof s, "%.1f s", double(v));
        else if (i >= bShuffle && i < bBend) std::snprintf(s, sizeof s, "%d %%", n);
        else return false;
        out = s;
        return true;
    }

    void process(mpc::ProcessContext& ctx) override
    {
        const int n = ctx.numFrames;
        if (n <= 0 || ctx.numOutputs < 1 || !ctx.outputs) return;
        float v[kCount];
        for (int i = 0; i < kCount; i++) v[i] = get(i);

        kn::Settings s;
        s.out = std::pow(10.f, v[pLevel] * .05f);
        s.dryLoop = v[pDryLoop] * .01f; s.decay = v[pDecay] * .01f; s.headMix = v[pHeadMix] * .01f;
        s.pitch = std::floor(v[pPitch] + .5f); s.glideMs = glideMs(v[pGlide] * .01f); s.drift = v[pDrift] * .01f; s.feed = v[pFeed] * .01f;
        s.stutter = int(v[pStutter] + .5f); s.reverse = v[pReverse] > .5f;
        s.lowCut = v[pLowCut] * .01f; s.highCut = v[pHighCut] * .01f;
        s.quant = int(v[pQuant] + .5f);
        static const int kDiv[5] = {1, 2, 4, 8, 16};
        s.scroll = int(v[pScroll] + .5f); s.scrollDiv = kDiv[int(v[pScrollDiv] + .5f) % 5];
        s.engage = v[pOn] > .5f; s.autoRec = v[pAuto] > .5f;
        if (v[bBend] > .5f)
        {
            s.shuffle = v[bShuffle] * .01f; s.slip = v[bSlip] * .01f; s.stuck = v[bStuck] * .01f; s.gaps = v[bGaps] * .01f;
            s.lies = v[bLies] * .01f; s.fray = v[bFray] * .01f; s.drag = v[bDrag] * .01f;
        }

        // Buttons act when their value changes. A loaded project never starts a function: its values are only looked at.
        const bool fresh = resync_.exchange(false, std::memory_order_acq_rel);
        if (fresh)                                      // a load or a pick: nothing of ours to tell the MPC
        {
            engine.setMute(v[pMute] > .5f);             // muting is only a level
            dirty_.store(0, std::memory_order_release);
        }
        else
        {
            for (int f = kn::Rec; f <= kn::Paste; f++)
            {
                const int i = pRecord + f - 1;
                const bool on = v[i] > .5f;
                if (on == held_[i]) continue;
                pressed_ = true;
                if (on) engine.want(f);
                else if (engine.wanted() == f) engine.want(kn::None);
            }
            if ((v[pMute] > .5f) != held_[pMute]) engine.setMute(v[pMute] > .5f);
            if ((v[pUndo] > .5f) != held_[pUndo]) engine.undo();
            if ((v[pRestart] > .5f) != held_[pRestart]) engine.restart();
            if ((v[pClear] > .5f) != held_[pClear]) engine.clear();
            if ((v[pKeep] > .5f) != held_[pKeep]) engine.keep();
        }
        for (int i = pRecord; i <= pKeep; i++) held_[i] = v[i] > .5f;

        kn::Clock c;
        if (ctx.transport.valid && ctx.transport.tempoValid) c.bpm = ctx.transport.bpm;
        c.playing = ctx.transport.valid && ctx.transport.playing && ctx.transport.ppqValid;
        c.ppq = ctx.transport.ppqPos;

        // In-place buffers are fine: every frame is read before it is written.
        const float* in[2] = {nullptr, nullptr};
        for (int ch = 0; ch < 2; ch++) if (ctx.inputs && ctx.numInputs > 0) in[ch] = ctx.inputs[std::min(ch, ctx.numInputs - 1)];
        float zero[64], spare[64], inL[64], inR[64];
        std::fill(zero, zero + 64, 0.f);
        for (int at = 0; at < n;)
        {
            const int m = std::min(n - at, 64);
            for (int k = 0; k < m; k++)          // a sound that is not a number must not get into the history
            {
                const float l = in[0] ? in[0][at + k] : 0.f, r = in[1] ? in[1][at + k] : 0.f;
                inL[k] = std::fabs(l) < 100.f ? l : 0.f; inR[k] = std::fabs(r) < 100.f ? r : 0.f;
            }
            kn::Clock step = c;
            step.ppq = c.ppq + at * c.bpm / (60 * rate_);
            engine.process(s, step, inL, inR, ctx.outputs[0] + at, ctx.numOutputs > 1 && ctx.outputs[1] ? ctx.outputs[1] + at : spare, m);
            at += m;
        }
        report(n);
    }

private:
    // ---- the two views of a head setting -----------------------------------------------------------------------------
    void mirror(int from, int to)
    {
        const float x = getNormalised(from);
        if (getNormalised(to) == x) return;
        mark(to);
        setNormalised(to, x);                  // calls parameterChanged(to), which finds nothing left to do
    }
    void mark(int i) { dirty_.fetch_or(uint64_t(1) << i, std::memory_order_release); }
    void put(int i, float plain)
    {
        if (get(i) == plain) return;
        set(i, plain);
        mark(i);
    }
    int status() const
    {
        const int want = engine.wanted(), run = engine.running();
        if (engine.full()) return sFull;
        if (want != run) return want == kn::None ? sWaitStop : sWaitRec + want - 1;
        if (engine.muteWanted() != engine.muted()) return sWaitMute;
        if (engine.restartWaiting()) return sWaitRestart;
        if (run != kn::None) return sRec + run - 1;
        if (engine.scrolled()) return sScroll;
        if (!engine.length()) return sEmpty;
        return engine.muted() ? sMuted : sPlay;
    }
    // Audio thread: move the buttons and words the looper itself changed, and tell the MPC, a few a block.
    void report(int frames)
    {
        // The buttons follow when the looper changes its mind (another function, a full rope, a clear).
        const int want = engine.wanted();
        if (want != wantSeen_ || pressed_)                // a press the looper turned down pops back
        {
            wantSeen_ = want;
            for (int f = kn::Rec; f <= kn::Paste; f++)
            {
                const int i = pRecord + f - 1;
                const bool on = want == f;
                if (on != held_[i]) { put(i, on ? 1.f : 0.f); held_[i] = on; }
            }
        }
        pressed_ = false;
        if (engine.muteWanted() != muteSeen_)
        {
            muteSeen_ = engine.muteWanted();
            if (muteSeen_ != held_[pMute]) { held_[pMute] = muteSeen_; put(pMute, muteSeen_ ? 1.f : 0.f); }
        }
        if (engine.autoDone) { engine.autoDone = false; put(pAuto, 0.f); }
        if (engine.adopted) { engine.adopted = false; put(pScroll, 0.f); }
        since_ += frames;
        const int st = status();
        if (st != shown_ || since_ > int(rate_ / 10))
        {
            shown_ = st; since_ = 0;
            put(pStatus, float(st));
            put(pUndos, float(engine.undoLevels() + (engine.lost() ? 33 : 0)));
            const float t = std::floor(float(engine.length() / rate_) * 10.f + .5f) / 10.f;
            if (std::fabs(get(pTime) - t) > .05f) put(pTime, t);
        }
        uint64_t d = dirty_.load(std::memory_order_acquire);
        for (int sent = 0; d && sent < 8; ++sent)
        {
            const int i = __builtin_ctzll(d);
            dirty_.fetch_and(~(uint64_t(1) << i), std::memory_order_acq_rel);
            d &= d - 1;
            notifyHostParameterChanged(i);
        }
    }

    // ---- programs -----------------------------------------------------------------------------------------------------
    struct Head { int pitch, reverse, stutter, drift, feed; };
    using Set = std::initializer_list<std::pair<int, float>>;
    void prog(const char* name, Set set, Head a = {0, 0, 0, 0, 0}, Head b = {12, 0, 0, 0, 0}, Head c = {-12, 1, 0, 0, 0})
    {
        std::vector<float> v((size_t)kCount, 0.f);
        for (int i = 0; i < kCount; i++) v[(size_t)i] = param(i).def;
        v[pAuto] = 0;
        for (auto& p : set) v[(size_t)p.first] = p.second;
        const Head* h[3] = {&a, &b, &c};
        for (int k = 0; k < 3; k++)
        {
            const float q[kFields] = {float(h[k]->pitch), float(h[k]->reverse), float(h[k]->stutter), float(h[k]->drift), float(h[k]->feed)};
            for (int f = 0; f < kFields; f++) v[(size_t)slotParam(k, f)] = q[f];
        }
        for (int f = 0; f < kFields; f++) v[(size_t)kFace[f]] = v[(size_t)slotParam(int(v[pSlot]), f)];
        addProgram(name, v);
    }
    void programs()
    {
        // Init: loops one bar of the first thing it hears, then Auto switches itself off.
        prog("Init", {{pAuto, 1}, {pDryLoop, 22}});   // the loop sits under the playing: a loop of the same bar adds to it
        prog("Clean Rope", {{pQuant, 2}});
        prog("Step Splicer", {{pQuant, 1}});
        prog("Free Hand", {{pDryLoop, 50}});
        prog("Slow Unravel", {{pDecay, 85}, {pHighCut, 80}, {pQuant, 2}});
        prog("Delay Line", {{pDecay, 60}, {pDryLoop, 40}, {pHighCut, 72}, {pLowCut, 18}});
        prog("Darker Every Lap", {{pDecay, 92}, {pHighCut, 55}});
        prog("Thinner Every Lap", {{pDecay, 92}, {pLowCut, 55}});
        prog("Octave Shadow", {{pHeadMix, 40}, {pGlide, 12}, {pQuant, 2}}, {12, 0, 0, 0, 0}, {7, 0, 0, 0, 0}, {-12, 0, 0, 0, 0});
        prog("Half Speed Knot", {{pHeadMix, 55}, {pGlide, 25}}, {-12, 0, 0, 0, 0}, {-24, 0, 0, 0, 0}, {12, 0, 5, 0, 0});
        prog("Backwards Twine", {{pHeadMix, 50}}, {0, 1, 0, 0, 0}, {12, 1, 0, 0, 0}, {-12, 1, 0, 0, 0});
        prog("Eighth Stitch", {{pHeadMix, 100}, {pQuant, 2}}, {0, 0, 8, 0, 0}, {0, 0, 11, 0, 0}, {0, 0, 5, 0, 0});
        prog("Sixteenth Stitch", {{pHeadMix, 75}, {pQuant, 1}}, {0, 0, 11, 6, 0}, {12, 0, 11, -6, 0}, {0, 1, 14, 3, 0});
        prog("Walking Stitch", {{pHeadMix, 80}}, {0, 0, 8, 25, 0}, {0, 0, 11, -12, 0}, {7, 0, 5, 50, 0});
        prog("Crawling Window", {{pHeadMix, 60}}, {0, 0, 5, 6, 0}, {-12, 0, 2, 12, 0}, {0, 1, 8, -25, 0});
        prog("Fibre Buzz", {{pHeadMix, 55}, {pGlide, 40}}, {0, 0, 17, 2, 0}, {12, 0, 17, 0, 0}, {0, 0, 14, -3, 0});
        prog("Triplet Hitch", {{pHeadMix, 70}, {pQuant, 2}}, {0, 0, 9, 0, 0}, {0, 0, 12, 33, 0}, {5, 0, 6, 0, 0});
        prog("Dotted Hitch", {{pHeadMix, 65}, {pQuant, 2}}, {0, 0, 7, 0, 0}, {-5, 0, 10, 0, 0}, {12, 0, 4, 0, 0});
        prog("Rising Coil", {{pHeadMix, 50}, {pDecay, 88}, {pHighCut, 82}}, {12, 0, 0, 0, 45}, {7, 0, 0, 0, 35}, {5, 0, 5, 0, 40});
        prog("Sinking Coil", {{pHeadMix, 45}, {pDecay, 90}}, {-12, 0, 0, 0, 40}, {-5, 0, 0, 0, 35}, {-7, 1, 0, 0, 30});
        prog("Self Braid", {{pHeadMix, 35}, {pDecay, 94}}, {0, 1, 5, 12, 50}, {7, 0, 8, -12, 40}, {0, 0, 2, 25, 55});
        prog("Far Side", {{pDryLoop, 62}, {pHeadMix, 100}, {pGlide, 55}}, {7, 0, 0, 0, 0}, {-7, 0, 0, 0, 0}, {19, 0, 0, 0, 0});
        prog("History Walk", {{pScrollDiv, 2}, {pQuant, 2}});
        prog("Fine Scroll", {{pScrollDiv, 4}, {pQuant, 1}, {pDecay, 96}});
        prog("Loop Forward", {{pDryLoop, 64}});
        prog("Under The Playing", {{pDryLoop, 30}, {pDecay, 95}, {pHighCut, 70}});
        prog("Bent: Dealt Rope", {{bBend, 1}, {bShuffle, 80}, {pQuant, 2}});
        prog("Bent: Slipping Drum", {{bBend, 1}, {bSlip, 75}, {bDrag, 30}});
        prog("Bent: Frayed Splice", {{bBend, 1}, {bGaps, 60}, {bFray, 65}});
        prog("Bent: Stuck Fast", {{bBend, 1}, {bStuck, 70}, {pHeadMix, 65}, {bLies, 80}});
    }

    double rate_ = 0;
    std::atomic<uint64_t> dirty_{0};
    std::atomic<bool> resync_{true};
    bool held_[pKeep + 1] = {};
    int wantSeen_ = 0;
    bool muteSeen_ = false, pressed_ = false;
    int shown_ = -1, since_ = 0;
};
static_assert(kCount <= 64, "the report mask has 64 bits");
#ifndef KNOTZ_NO_ENTRY
GC_PLUGIN_ENTRY(Knotz)
#endif
