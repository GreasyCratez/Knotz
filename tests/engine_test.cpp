// engine_test.cpp - Knotz's engine against the slow looper in model.h, then splices, grid, head, levels, cost.
#include "kn_engine.h"
#include "model.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL: "); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static uint32_t rs = 1;
static uint32_t ru() { rs = rs * 1664525u + 1013904223u; return rs >> 8; }
static int ri(int n) { return int(ru() % uint32_t(n)); }
static float rf() { return float(ru()) / 16777216.f; }

// ---------------------------------------------------------------------------------------------------------------------
struct Pair
{
    kn::Engine e;
    Model m;
    kn::Settings s;
    kn::Clock c;
    double rate, ppq = 0;
    int calm = 0, lastHeard = 0;
    uint32_t lastSerial = 0;
    long long compared = 0, wrong = 0, contentWrong = 0;
    float worst = 0;
    Pair(double r) : rate(r) { e.prepare(r); m.rate = r; s.dryLoop = 1; }
    void block(int n)
    {
        std::vector<float> l((size_t)n), r((size_t)n), ol((size_t)n), orr((size_t)n);
        for (int i = 0; i < n; ++i) { l[(size_t)i] = (rf() - .5f) * .1f; r[(size_t)i] = (rf() - .5f) * .1f; }
        m.setBpm(c.bpm); m.playing = c.playing; m.quant = s.quant; m.decay = s.decay;
        if (c.playing) { c.ppq = ppq; m.beat0 = ppq; m.n = 0; }
        e.process(s, c, l.data(), r.data(), ol.data(), orr.data(), n);
        const int fade = int(rate * .01) + 2;
        for (int i = 0; i < n; ++i)
        {
            Model::S v{0, 0, 0};
            const bool heard = m.step(l[(size_t)i], r[(size_t)i], v);
            if (heard != (lastHeard != 0) || (heard && v.serial != lastSerial + 1)) calm = 0; else ++calm;
            lastHeard = heard; lastSerial = v.serial;
            if (calm > fade)
            {
                const float wl = heard ? v.l / 32767.f : 0.f, wr = heard ? v.r / 32767.f : 0.f;
                const float d = std::max(std::fabs(ol[(size_t)i] - wl), std::fabs(orr[(size_t)i] - wr));
                ++compared; worst = std::max(worst, d);
                if (d > 2e-6f) { ++wrong; if (getenv("KZ_RUN") && wrong < 16) std::printf("  diff at %lld: got %g want %g calm %d pos %zu len %zu run %d serial %u\n", compared, ol[(size_t)i], wl, calm, m.pos, m.loop.size(), m.run, v.serial); }
            }
        }
        ppq += n * c.bpm / (60 * rate);
        if (c.playing) { m.beat0 = ppq; m.n = 0; }
    }
    bool sameContent()
    {
        std::vector<int16_t> got;
        e.copyLoop(got);
        if (got.size() != m.loop.size() * 2) return false;
        for (size_t i = 0; i < m.loop.size(); ++i) if (got[2 * i] != m.loop[i].l || got[2 * i + 1] != m.loop[i].r) return false;
        return true;
    }
    void trimUndo() { while ((int)m.undo.size() > e.undoLevels()) m.undo.pop_front(); }
    void command()
    {
        const int k = ri(100);
        if (k < 55) { const int f = ri(7); e.want(f); m.want = f; }
        else if (k < 62) { const bool on = ri(2) != 0; e.setMute(on); m.wantMute = on; }
        else if (k < 68) { e.restart(); m.restart = true; }
        else if (k < 86) { e.undo(); m.doUndo = true; }
        else if (k < 88) { e.clear(); m.doClear = true; }
        else if (k < 93) s.quant = ri(3);
        else if (k < 96) { static const double b[4] = {80, 160, 120, 97}; c.bpm = b[ri(4)]; }
        else if (k < 98) s.decay = ri(3) ? 1.f : .7f;
        else { e.want(0); m.want = 0; }
    }
};

static void randomRuns()
{
    const int runs = 5000;
    long long compared = 0, wrong = 0, badContent = 0, levels = 0;
    float worst = 0;
    int firstBad = -1;
    for (int q = 0; q < runs; ++q)
    {
        rs = 77u + uint32_t(q) * 2654435761u;
        Pair p(4000);
        static const double b[4] = {80, 160, 120, 97};
        p.c.bpm = b[ri(4)]; p.c.playing = ri(4) == 0; p.ppq = ri(64) * .37;
        p.s.quant = ri(3) == 0 ? 1 + ri(2) : 0;
        p.s.autoRec = false;
        p.e.want(1); p.m.want = 1;
        for (int left = 200 + ri(2500); left > 0;) { const int n = std::min(left, 1 + ri(512)); p.block(n); left -= n; }
        const int ops = 8 + ri(30);
        bool bad = false;
        for (int k = 0; k < ops && !bad; ++k)
        {
            p.command();
            if (getenv("KZ_RUN") && q == atoi(getenv("KZ_RUN"))) std::printf("op %d: want %d run %d/%d len %u/%zu pos %u/%zu quant %d bpm %g playing %d wrong %lld pieces %d levels %d\n", k, p.m.want, p.e.running(), p.m.run, p.e.length(), p.m.loop.size(), p.e.position(), p.m.pos, p.s.quant, p.c.bpm, p.c.playing, p.wrong, p.e.pieces(), p.e.undoLevels());
            for (int left = 1 + ri(ri(5) ? 900 : 9000); left > 0;) { const int n = std::min(left, 1 + ri(512)); p.block(n); left -= n; }
            p.trimUndo();
            if (p.m.run != Model::Ins && !p.sameContent()) bad = true;
            CHECK(!p.e.full(), "run %d: the piece list filled up", q);
            CHECK(p.e.undoLevels() == (int)p.m.undo.size(), "run %d: %d undo levels, model %d", q, p.e.undoLevels(), (int)p.m.undo.size());
            if (p.e.undoLevels() != (int)p.m.undo.size()) bad = true;
        }
        compared += p.compared; wrong += p.wrong; worst = std::max(worst, p.worst); levels += p.e.undoLevels();
        if (bad || p.wrong) { if (firstBad < 0) firstBad = q; if (bad) ++badContent; }
        if (badContent > 3) break;
    }
    CHECK(badContent == 0, "%lld runs whose loop differs from the model (first run %d)", badContent, firstBad);
    CHECK(wrong == 0, "%lld output samples differ from the model, worst %g (first run %d)", wrong, double(worst), firstBad);
    CHECK(compared > 10000000, "only %lld samples compared", compared);
    std::printf("model: %d random runs, %lld output samples compared away from fades, %lld wrong, %lld undo levels held\n", runs, compared, wrong, levels);
}

// The history wraps many times: the playing loop is never harmed, and undo levels vanish when their audio goes.
static void wrapRun()
{
    for (int q = 0; q < 3; ++q)
    {
        rs = 9000u + uint32_t(q);
        Pair p(4000);
        p.e.want(1); p.m.want = 1; p.block(512); for (int k = 0; k < 60; ++k) p.block(500);
        p.e.want(0); p.m.want = 0; p.block(100);
        bool bad = false, everLost = false;
        for (int k = 0; k < 700 && !bad; ++k)
        {
            const int c = ri(10);
            const int f = c < 4 ? 2 : c < 5 ? 3 : c < 6 ? 6 : c < 7 ? 0 : c < 8 ? 4 : -1;
            if (f >= 0) { p.e.want(f); p.m.want = f; }
            else if (c < 9) { p.e.undo(); p.m.doUndo = true; }
            else p.s.decay = ri(2) ? 1.f : .9f;
            if (k % 90 == 45 && !p.e.length()) { p.e.want(1); p.m.want = 1; p.s.quant = 0; for (int j = 0; j < 40; ++j) p.block(500); p.e.want(0); p.m.want = 0; p.block(64); }
            if (k % 90 == 45) { p.e.want(2); p.m.want = 2; p.s.quant = 0; for (int j = 0; j < 2400; ++j) p.block(500); }   // far longer than the history
            if (p.e.length() > 100000) { p.e.clear(); p.m.doClear = true; p.block(1); p.e.want(1); p.m.want = 1; for (int j = 0; j < 30; ++j) p.block(500); }
            for (int j = 1 + ri(12); j > 0; --j) p.block(1 + ri(512));
            if (p.e.lost()) everLost = true;
            p.trimUndo();
            if (p.m.run != Model::Ins && !p.sameContent()) bad = true;
        }
        CHECK(!bad, "wrap run %d: the loop differs from the model", q);
        CHECK(everLost, "wrap run %d: no undo level was ever given up", q);
    }
    // old audio under a small edit: a long loop, then only a piece of it rewritten for far longer than the history
    Pair p(4000);
    p.e.want(1); p.m.want = 1; for (int k = 0; k < 160; ++k) p.block(500);
    p.e.want(0); p.m.want = 0; p.block(1);
    for (int k = 0; k < 1500; ++k) { p.e.want(3); p.m.want = 3; p.block(300); p.e.want(0); p.m.want = 0; p.block(512); p.block(512); p.trimUndo(); }
    CHECK(p.sameContent(), "a long loop edited for %d s was harmed", 1500 * 1324 / 4000);
    std::printf("wrap: history gone round, loop intact, undo levels given up as expected (%d left)\n", p.e.undoLevels());
}

// ---------------------------------------------------------------------------------------------------------------------
// Audio-rate tests at 44.1 kHz.
struct Rig
{
    kn::Engine e;
    kn::Settings s;
    kn::Clock c;
    double rate = 44100, ppq = 0, t = 0;
    std::vector<float> outL;
    Rig() { e.prepare(rate); }
    template <class F> void run(long long n, F sig, int block = 256)
    {
        std::vector<float> l((size_t)block), r((size_t)block), a((size_t)block), b((size_t)block);
        while (n > 0)
        {
            const int m = int(std::min<long long>(n, block));
            for (int i = 0; i < m; ++i) { l[(size_t)i] = r[(size_t)i] = sig((long long)t); t += 1; }
            if (c.playing) c.ppq = ppq;
            e.process(s, c, l.data(), r.data(), a.data(), b.data(), m);
            ppq += m * c.bpm / (60 * rate);
            outL.insert(outL.end(), a.begin(), a.begin() + m);
            n -= m;
        }
    }
};

static void barEdges()
{
    for (int playing = 0; playing < 2; ++playing)
        for (int bpm : {80, 120, 160})
        {
            const long long bar = (long long)(44100 * 240 / bpm);
            Rig g;
            g.c.bpm = bpm; g.c.playing = playing != 0; g.ppq = 1.3; g.s.quant = 2;
            auto sig = [](long long i) { return float(.2 * std::sin(i * .03)); };
            g.run(1000, sig);
            g.e.want(kn::Rec); g.run(bar * 5 / 2, sig);
            g.e.want(kn::None); g.run(bar, sig);
            CHECK(g.e.length() % bar == 0 && g.e.length() >= bar, "%d bpm %s: record %u, bar %lld", bpm, playing ? "playing" : "stopped", g.e.length(), bar);
            const uint32_t L = g.e.length();
            g.e.want(kn::Ins); g.run(bar * 3 / 2, sig); g.e.want(kn::None); g.run(bar, sig);
            CHECK(g.e.length() == L + uint32_t(bar) || g.e.length() == L + uint32_t(2 * bar), "%d bpm insert %u + %lld -> %u", bpm, L, bar, g.e.length());
            g.e.want(kn::Mul); g.run(bar * 7 / 2, sig, 333); g.e.want(kn::None); g.run(bar, sig);
            CHECK(g.e.length() % bar == 0, "%d bpm multiply -> %u", bpm, g.e.length());
            std::printf("grid: %d bpm, transport %s: record %u, after insert and multiply %u samples (bar %lld)\n", bpm, playing ? "on" : "off", L, g.e.length(), bar);
        }
}

// ---- clicks: the handbook's second-difference test ------------------------------------------------------------------
static int clicks(const std::vector<float>& x, size_t from, float* worst, size_t* where)
{
    std::vector<float> d(x.size(), 0.f), w;
    for (size_t i = 2; i < x.size(); ++i) d[i] = std::fabs(x[i] - 2 * x[i - 1] + x[i - 2]);
    int n = 0; *worst = 0;
    for (size_t i = std::max<size_t>(from, 222); i + 222 < x.size(); ++i)
    {
        if (d[i] <= .0006f) continue;
        // a lone step stands out from its neighbours too: a curve that carries on as hard for several samples is not one
        float beside = 0;
        for (size_t k = i - 12; k <= i + 12; ++k) if (k + 2 < i || k > i + 2) beside = std::max(beside, d[k]);
        if (d[i] <= 1.3f * beside) continue;
        w.assign(d.begin() + long(i - 220), d.begin() + long(i + 220));
        std::nth_element(w.begin(), w.begin() + 220, w.end());
        const float q = d[i] / std::max(w[220], 2e-5f);
        if (q > 6.f) { ++n; if (q > *worst) { *worst = q; *where = i; } i += 440; }
    }
    return n;
}

static void clickRuns()
{
    const char* names[] = {"record/overdub", "replace/insert", "multiply/paste", "undo/mute/restart/clear", "head", "scroll/keep", "decay/cuts/feed", "shuffle/slip", "soft starts"};
    int total = 0;
    for (int scene = 0; scene < 9; ++scene)
        for (int freq : {110, 220, 887})
        {
            if (getenv("KZ_ONE") && (atoi(getenv("KZ_ONE")) != scene * 1000 + freq)) continue;
            rs = 40u + uint32_t(scene * 17 + freq);
            Rig g;
            g.s.dryLoop = 1.f;              // the loop alone: dry against loop would cancel and make any splice look large
            const double w = 6.283185307 * freq / 44100;
            long long t0 = 0;
            float env = 1.f;                 // scene 8: the playing stops and starts again, fades of 5 to 300 ms
            auto sig = [&](long long i) {
                if (scene == 8) env = i - t0 < 2000 ? std::max(0.f, env - 1.f / 441.f) : std::min(1.f, env + 1.f / float(220 + (t0 % 13000)));
                return float(.1 * env * std::sin(double(i) * w)); };
            g.run(2000, sig);
            g.e.want(kn::Rec); g.run(30011, sig); g.e.want(kn::None); g.run(20000, sig);
            for (int k = 0; k < 40; ++k)
            {
                if (k % 8 == 7)             // a fresh take, before layer upon layer drives the loop into its ceiling
                { g.e.clear(); g.run(600, sig); g.e.want(kn::Rec); g.run(20011 + ri(9000), sig); g.e.want(kn::None); g.run(3000, sig); }
                if (scene == 0) g.e.want(ri(2) ? (ri(2) ? kn::Dub : kn::Rec) : kn::None);
                if (scene == 1) g.e.want(ri(2) ? (ri(2) ? kn::Rep : kn::Ins) : kn::None);
                if (scene == 2) g.e.want(ri(2) ? (ri(2) ? kn::Mul : kn::Paste) : kn::None);
                if (scene == 3) { const int c = ri(10); if (c < 3) g.e.undo(); else if (c < 5) g.e.setMute(ri(2) != 0); else if (c < 7) g.e.restart(); else if (c < 8) { g.e.clear(); } else g.e.want(ri(7)); }
                if (scene == 4)
                {
                    g.s.headMix = ri(4) ? 1.f : .5f; g.s.pitch = float(ri(3) ? ri(25) - 12 : 0); g.s.stutter = ri(3) ? 0 : ri(16);
                    g.s.reverse = ri(4) == 0; g.s.drift = ri(3) ? 0.f : (rf() - .5f); g.s.glideMs = ri(2) ? 0.f : 300.f;
                }
                if (scene == 5) { if (ri(5) == 0) g.e.want(kn::Dub); else g.e.want(kn::None); g.s.scroll = ri(2) ? ri(12) : 0; if (g.s.scroll && ri(4) == 0) g.e.keep(); }
                if (scene == 6) { g.s.decay = ri(2) ? 1.f : .5f + .5f * rf(); g.s.lowCut = ri(2) ? 0.f : rf(); g.s.highCut = ri(2) ? 1.f : rf(); g.s.feed = ri(2) ? 0.f : rf(); g.s.headMix = rf(); g.s.pitch = ri(2) ? 7.f : 0.f;
                                  g.s.dryLoop = .5f + .5f * rf(); g.s.engage = ri(5) != 0; g.s.out = ri(2) ? 1.f : .7f; }
                if (scene == 7) { g.s.shuffle = 1; g.s.slip = 1; if (ri(6) == 0) g.e.restart(); }
                if (scene == 8) { t0 = (long long)g.t; g.e.want(ri(3) ? ri(7) : kn::None); }
                g.run(1500 + ri(9000), sig, 64 + ri(448));
            }
            float worst; size_t where = 0;
            const int n = clicks(g.outL, 1000, &worst, &where);
            total += n;
            if (n && getenv("KZ_DUMP")) { std::printf("    around %zu:", where); for (size_t i = where - 6; i < where + 6; ++i) std::printf(" %.5f", g.outL[i]); std::printf("\n"); }
            if (n) std::printf("  clicks: %s at %d Hz: %d, worst %.1f at %zu\n", names[scene], freq, n, double(worst), where);
        }
    CHECK(total == 0, "%d clicks", total);
    std::printf("clicks: 9 scenes x 3 sines, %d lone steps\n", total);
}

static double rmsOf(const std::vector<float>& x, size_t a, size_t b) { double e = 0; for (size_t i = a; i < b; ++i) e += double(x[i]) * x[i]; return std::sqrt(e / double(b - a)); }
static double tone(const std::vector<float>& x, size_t a, size_t n, double hz)
{
    double re = 0, im = 0, ww = 0;
    for (size_t i = 0; i < n; ++i) { const double h = .5 - .5 * std::cos(6.283185307 * double(i) / double(n - 1)), p = 6.283185307 * hz * double(i) / 44100; re += h * x[a + i] * std::cos(p); im += h * x[a + i] * std::sin(p); ww += h; }
    return 2 * std::sqrt(re * re + im * im) / ww;
}
static double db(double r) { return 20 * std::log10(r + 1e-12); }

static void head()
{
    // loop of one sine, head only: above the new Nyquist it must be gone, below it must survive
    struct T { double in; int st; double out; };
    const T gone[] = {{13000, 12, 18100}, {15000, 12, 14100}, {19000, 12, 6100}, {8000, 24, 12100}, {11000, 24, 100}, {6000, 24, 20100}, {17000, 7, 18627}};
    const T kept[] = {{5000, 12, 10000}, {2000, 24, 8000}, {4000, -12, 2000}, {1000, 7, 1498.3}, {8000, -24, 2000}};
    double worstAlias = -200, worstKept = 0;
    for (const T& q : gone)
    {
        Rig g; g.s.dryLoop = 1;
        auto sig = [&](long long i) { return float(.5 * std::sin(6.283185307 * q.in * double(i) / 44100)); };
        g.run(100, sig); g.e.want(kn::Rec); g.run(88200, sig); g.e.want(kn::None); g.run(100, sig);
        g.s.headMix = 1; g.s.pitch = float(q.st); g.run(44100, sig);
        const size_t a = g.outL.size() - 16384;
        double v = db(rmsOf(g.outL, a, a + 16384) / (.5 / std::sqrt(2.0)));
        if (q.in == 6000 || q.in == 17000) v = db(tone(g.outL, a, 16384, q.out) / .5);    // part of it folds; look there
        worstAlias = std::max(worstAlias, v);
        std::printf("  head %+d st, %.0f Hz (above Nyquist after): %.1f dB\n", q.st, q.in, v);
    }
    for (const T& q : kept)
    {
        Rig g; g.s.dryLoop = 1;
        auto sig = [&](long long i) { return float(.5 * std::sin(6.283185307 * q.in * double(i) / 44100)); };
        g.run(100, sig); g.e.want(kn::Rec); g.run(88200, sig); g.e.want(kn::None); g.run(100, sig);
        g.s.headMix = 1; g.s.pitch = float(q.st); g.run(44100, sig);
        const double v = db(tone(g.outL, g.outL.size() - 16384, 16384, q.out) / .5);
        worstKept = std::max(worstKept, std::fabs(v));
        std::printf("  head %+d st, %.0f Hz -> %.0f Hz: %.2f dB\n", q.st, q.in, q.out, v);
    }
    CHECK(worstAlias < -50, "alias %.1f dB", worstAlias);
    CHECK(worstKept < 1.5, "pitched tone off by %.2f dB", worstKept);
}

// A drum loop: loop only is as loud as the input, loop plus playing at noon at most +1 dB, mute is silent.
static void levels()
{
    auto drums = [](long long i) {
        const int step = 11025; const long long k = i / step; const double a = double(i % step) / 44100; const int b = int(k % 8);
        double y = 0; uint32_t z = uint32_t(i) * 2654435761u; const double nz = double(int32_t(z ^ (z >> 13) * 1274126177u)) / 2147483648.0;
        if (b == 0 || b == 3 || b == 4) y += .5 * std::sin(6.283185307 * (50 * a + 2.8 * (1 - std::exp(-a * 32)))) * std::exp(-a * 11);
        if (b == 2 || b == 6) y += .3 * nz * std::exp(-a * 20);
        y += .05 * nz * std::exp(-a * 60);
        return float(y); };
    struct M { const char* name; float mix, headMix, pitch; int stutter; bool other; double limit; };
    const M modes[] = {{"loop only", 1, 0, 0, 0, false, 1.0}, {"loop only, head +12", 1, .5f, 12, 0, false, 1.0}, {"loop only, head 1/16", 1, 1, 0, 11, false, 1.0},
                       {"noon, new playing over the loop", .5f, 0, 0, 0, true, 1.0}, {"noon, head mixed", .5f, .5f, -12, 4, true, 1.0}};
    for (const M& md : modes)
    {
        Rig g;
        g.run(100, drums); g.e.want(kn::Rec); g.run(88200, drums); g.e.want(kn::None);
        g.s.dryLoop = md.mix; g.s.headMix = md.headMix; g.s.pitch = md.pitch; g.s.stutter = md.stutter;
        g.run(44100, drums);
        const long long at = (long long)g.t;
        const size_t a = g.outL.size();
        // "new playing": the same drums 3 steps later, so it does not simply double the loop
        // "new playing": a bass line, something else than what is in the loop
        auto bass = [](long long i) { static const double f[4] = {55, 82.41, 65.41, 98}; const int st = 11025; const double a = double(i % st) / 44100;
                                      return float(.2 * std::sin(6.283185307 * f[(i / st) % 4] * a) * std::exp(-a * 3) * std::min(1.0, a * 300)); };
        auto play = [&](long long i) { return md.other ? bass(i) : drums(i); };
        g.run(176400, play);
        std::vector<float> in; for (long long i = at; i < at + 176400; ++i) in.push_back(play(i));
        double d = db(rmsOf(g.outL, a, g.outL.size()) / rmsOf(in, 0, in.size()));
        if (md.stutter > 8)                         // a repeated sixteenth is as loud as the hit it caught: compare peaks
        {
            float po = 0, pi = 0; for (size_t i = a; i < g.outL.size(); ++i) po = std::max(po, std::fabs(g.outL[i])); for (float v : in) pi = std::max(pi, std::fabs(v));
            std::printf("  (%s: rms %+.2f dB; peaks below)\n", md.name, d); d = db(po / pi);
        }
        std::printf("  level, %s: %+.2f dB\n", md.name, d);
        CHECK(d <= md.limit && d > -8, "%s: %+.2f dB", md.name, d);
    }
    Rig g; g.s.dryLoop = 1;
    g.run(100, drums); g.e.want(kn::Rec); g.run(44100, drums); g.e.want(kn::None); g.run(4410, drums);
    CHECK(rmsOf(g.outL, g.outL.size() - 2000, g.outL.size()) > .001 || rmsOf(g.outL, g.outL.size() - 4410, g.outL.size()) > .001, "the loop does not sound");
    g.e.setMute(true); g.run(22050, drums);
    CHECK(rmsOf(g.outL, g.outL.size() - 11025, g.outL.size()) == 0, "mute is not silent");
    g.e.setMute(false); g.run(44100, drums);
    CHECK(rmsOf(g.outL, g.outL.size() - 22050, g.outL.size()) > .01, "the loop did not come back");
}

static void misc()
{
    auto sig = [](long long i) { return float(.3 * std::sin(i * .031) * std::sin(i * .00011)); };
    // Undo returns the identical loop after every function, 32 deep
    Rig g;
    g.e.want(kn::Rec); g.run(20000, sig); g.e.want(kn::None); g.run(100, sig);
    std::vector<std::vector<int16_t>> was;
    for (int k = 0; k < 32; ++k)
    {
        std::vector<int16_t> v; g.e.copyLoop(v); was.push_back(v);
        g.e.want(1 + 1 + k % 5); g.run(3000, sig); g.e.want(kn::None); g.run(700, sig);
    }
    CHECK(g.e.undoLevels() == 32, "undo levels %d", g.e.undoLevels());
    int same = 0;
    for (int k = 31; k >= 0; --k) { g.e.undo(); g.run(64, sig); std::vector<int16_t> v; g.e.copyLoop(v); same += v == was[(size_t)k]; }
    CHECK(same == 32, "undo gave the same loop only %d of 32 times", same);
    std::printf("undo: %d of 32 levels identical\n", same);

    // decay at full = the loop never changes; below full it dies; feed stays bounded
    Rig d; d.s.dryLoop = 1;
    d.e.want(kn::Rec); d.run(10000, sig); d.e.want(kn::None); d.run(10, sig);
    std::vector<int16_t> a, b; d.e.copyLoop(a); d.run(100000, sig); d.e.copyLoop(b); CHECK(a == b, "full decay changed the loop");
    d.s.decay = .5f; d.run(200000, sig); d.e.copyLoop(b); int top = 0; for (int16_t v : b) top = std::max(top, std::abs(int(v))); CHECK(top < 4, "decay 50 did not die: %d", top);
    d.s.decay = 1; d.e.want(kn::Dub); d.run(400000, [](long long i) { return float(.9 * std::sin(i * .0628)); }); d.s.feed = 1; d.s.headMix = 1; d.s.pitch = 12; d.run(600000, sig);
    float peak = 0; for (size_t i = d.outL.size() - 200000; i < d.outL.size(); ++i) peak = std::max(peak, std::fabs(d.outL[i]));
    CHECK(peak <= 2.f, "overdub and feed ran to %g", double(peak));

    // the longest loop stops by itself; auto records one bar and stops
    Rig m; m.e.want(kn::Rec); m.run(44100 * 42, sig, 512); CHECK(m.e.length() == 44100 * 40 && m.e.wanted() == 0 && m.e.running() == 0, "max loop %u", m.e.length());
    Rig au; au.s.autoRec = true; au.c.bpm = 120; au.run(5000, [](long long) { return 0.f; }); CHECK(au.e.length() == 0, "auto recorded silence");
    au.run(100000, sig); CHECK(au.e.length() == 88200 && au.e.autoDone && au.e.running() == 0, "auto length %u", au.e.length());
    // scroll steps back and keep adopts; undo brings the loop back
    Rig s; s.s.dryLoop = 1;
    s.e.want(kn::Rec); s.run(8000, [](long long) { return .1f; }); s.e.want(kn::None); s.run(100, sig);
    s.e.want(kn::Rep); s.run(16000, [](long long) { return .2f; }); s.e.want(kn::None); s.run(8000, sig);
    std::vector<int16_t> now; s.e.copyLoop(now);
    s.s.scroll = 8; s.s.scrollDiv = 4; s.run(8000, sig);
    s.e.keep(); s.run(64, sig); std::vector<int16_t> kept; s.e.copyLoop(kept);
    CHECK(s.e.adopted && kept.size() == now.size() && kept != now && kept[1000] == int16_t(std::lrintf(.1f * 32767)), "keep did not adopt the first take (%d)", kept.empty() ? 0 : kept[1000]);
    s.s.scroll = 0; s.e.undo(); s.run(64, sig); s.e.copyLoop(kept); CHECK(kept == now, "undo after keep");
}

static void cost()
{
    double best = 1e9;
    std::vector<float> l(128), r(128), a(128), b(128);
    for (int rep = 0; rep < 5; ++rep)
    {
        kn::Engine e; e.prepare(44100);
        kn::Settings s; kn::Clock c;
        s.headMix = .5f; s.pitch = 24; s.decay = .95f; s.lowCut = .2f; s.highCut = .8f; s.feed = .3f; s.stutter = 17;
        for (int i = 0; i < 128; ++i) l[(size_t)i] = r[(size_t)i] = float(.3 * std::sin(i * .09));
        e.want(kn::Rec); for (int k = 0; k < 700; ++k) e.process(s, c, l.data(), r.data(), a.data(), b.data(), 128);
        e.want(kn::Dub);
        const auto t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < 3450; ++k) { if (k % 100 == 50) { e.want(k % 200 < 100 ? kn::Dub : kn::Ins); } e.process(s, c, l.data(), r.data(), a.data(), b.data(), 128); }
        best = std::min(best, std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / (3450 * 128 / 44100.0));
    }
    kn::Engine e; e.prepare(44100);
    std::printf("cost: worst case %.2f %% of one core (best of 5); memory %.1f MB at 44.1 kHz (pointers: %d bit)\n", best * 100, double(e.bytes()) / 1048576.0, int(sizeof(void*) * 8));
    CHECK(best < .03, "cost %.2f %%", best * 100);
}

int main(int argc, char** argv)
{
    const std::string only = argc > 1 ? argv[1] : "";
    auto want = [&](const char* n) { return only.empty() || only == n; };
    if (want("model")) { randomRuns(); wrapRun(); }
    if (want("grid")) barEdges();
    if (want("click")) clickRuns();
    if (want("head")) head();
    if (want("level")) levels();
    if (want("misc")) misc();
    if (want("cost")) cost();
    std::printf("%s: %d failure(s)\n", fails ? "FAILED" : "PASSED", fails);
    return fails ? 1 : 0;
}
