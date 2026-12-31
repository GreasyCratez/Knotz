// demo.cpp - the plugin itself, driven as the MPC drives it: the front-panel checks, then demos into build/demos/.
#define KNOTZ_NO_ENTRY
#include "Knotz.cpp"
#include <cstdint>
#include <cstdlib>

static int failures = 0;
#define CHECK(c, ...) do { if (!(c)) { ++failures; std::printf("FAIL: " __VA_ARGS__); std::printf("\n"); } } while (0)
static const double SR = 44100;

struct Host
{
    Knotz k;
    std::vector<float> out, outR;
    long long t = 0;
    Host() { k.internalSetSampleRate(SR); k.internalSetBlockSize(128); k.internalResume(); }
    template <class F> void run(double seconds, F sig)
    {
        for (long long left = (long long)(seconds * SR + .5); left > 0;)
        {
            const int m = int(std::min<long long>(128, left));
            float l[128], r[128];
            for (int i = 0; i < m; i++) { sig(t, l[i], r[i]); t++; }
            float* io[2] = {l, r};                               // in place, as the MPC does it
            k.internalProcess(io, io, m);
            out.insert(out.end(), l, l + m); outR.insert(outR.end(), r, r + m);
            left -= m;
        }
    }
};
static uint32_t ns = 1;
static float noise() { ns = ns * 1664525u + 1013904223u; return float(int32_t(ns)) / 2147483648.f; }
// sources at 120 bpm
static float drums(long long t)
{
    const double b = std::fmod(t / SR, 2.0), beat = std::fmod(b, .5), e = std::fmod(b, .25);
    float x = 0;
    if (int(b / .5) % 2 == 0) x += float(.8 * std::sin(6.2831853 * (50 * beat + 4 * (1 - std::exp(-beat * 30)))) * std::exp(-beat * 9));
    else x += .45f * noise() * float(std::exp(-beat * 16));
    return x + .16f * noise() * float(std::exp(-e * 60));
}
static float eight08(long long t)
{
    const double s = std::fmod(t / SR, 1.0);
    return float(.7 * std::sin(6.2831853 * (43 * s + 2 * (1 - std::exp(-s * 20)))) * std::exp(-s * 2.2) * std::min(1.0, s * 400));
}
static float chord(long long t)
{
    static const double f[3] = {220, 261.63, 329.63};
    const double s = std::fmod(t / SR, 2.0), env = std::min(1.0, s * 20) * std::exp(-s * .8);
    double x = 0;
    for (double q : f) x += std::sin(6.2831853 * q * t / SR) + .3 * std::sin(6.2831853 * 2 * q * t / SR) + .12 * std::sin(6.2831853 * 3 * q * t / SR);
    return float(.14 * x * env);
}
static float bass(long long t)
{
    static const double f[4] = {55, 65.41, 73.42, 49};
    const int n = int(t / (SR * .5)) % 4;
    const double s = std::fmod(t / SR, .5);
    return float(.5 * (std::sin(6.2831853 * f[n] * s) + .25 * std::sin(6.2831853 * 2 * f[n] * s)) * std::min(1.0, s * 200) * std::exp(-s * 3));
}
static float (*const kSrc[4])(long long) = {drums, eight08, chord, bass};
static const char* const kSrcName[4] = {"drums", "808", "chord", "bass"};

static void wav(const char* path, const std::vector<float>& l, const std::vector<float>& r)
{
    FILE* f = std::fopen(path, "wb");
    if (!f) return;
    const uint32_t n = uint32_t(l.size()), bytes = n * 4, riff = bytes + 36, sr = 44100, br = sr * 4, sixteen = 16;
    const uint16_t pcm = 1, ch = 2, al = 4, bits = 16;
    std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f); std::fwrite(&sixteen, 4, 1, f);
    std::fwrite(&pcm, 2, 1, f); std::fwrite(&ch, 2, 1, f); std::fwrite(&sr, 4, 1, f); std::fwrite(&br, 4, 1, f); std::fwrite(&al, 2, 1, f); std::fwrite(&bits, 2, 1, f);
    std::fwrite("data", 1, 4, f); std::fwrite(&bytes, 4, 1, f);
    for (uint32_t i = 0; i < n; i++)
        for (float v : {l[i], r[i]}) { const int16_t s = int16_t(std::max(-32767.f, std::min(32767.f, v * 32767.f))); std::fwrite(&s, 2, 1, f); }
    std::fclose(f);
}

static void front()
{
    auto src = [](long long t, float& l, float& r) { l = r = drums(t); };
    auto quiet = [](long long, float& l, float& r) { l = r = 0; };
    {
        Host h;                                                 // Init: Auto records one bar and switches itself off
        h.run(.3, src);
        CHECK(h.k.getInt(pStatus) == sRec && h.k.getInt(pRecord) == 1, "Init does not record (status %d)", h.k.getInt(pStatus));
        h.run(2.5, src);
        CHECK(h.k.getInt(pStatus) == sPlay && h.k.getInt(pAuto) == 0 && h.k.getInt(pRecord) == 0, "Auto did not finish (status %d auto %d rec %d)",
              h.k.getInt(pStatus), h.k.getInt(pAuto), h.k.getInt(pRecord));
        CHECK(std::fabs(h.k.get(pTime) - 2.0f) < .06f, "the loop is %.2f s, not one bar", double(h.k.get(pTime)));
        h.k.set(pOverdub, 1); h.run(.3, src);
        CHECK(h.k.getInt(pStatus) == sDub, "overdub status %d", h.k.getInt(pStatus));
        h.k.set(pInsert, 1); h.run(.3, src);
        CHECK(h.k.getInt(pOverdub) == 0 && h.k.getInt(pStatus) == sIns, "starting Insert did not end Overdub");
        h.k.set(pInsert, 0); h.run(.3, src);
        const int levels = h.k.getInt(pUndos);
        CHECK(levels >= 3 && h.k.get(pTime) > 2.2f, "levels %d, length %.1f", levels, double(h.k.get(pTime)));
        h.k.set(pUndo, 1); h.run(.3, src);
        CHECK(h.k.getInt(pUndos) == levels - 1, "undo did not count down");
        h.k.set(pMute, 1); h.run(.3, src);
        CHECK(h.k.getInt(pStatus) == sMuted, "mute status %d", h.k.getInt(pStatus));
        h.k.set(pMute, 0);
        h.k.set(pClear, 1); h.run(.3, quiet);
        CHECK(h.k.getInt(pStatus) == sEmpty && h.k.get(pTime) < .01f, "clear");
        h.k.set(pReplace, 1); h.run(.3, quiet);
        CHECK(h.k.getInt(pReplace) == 0, "Replace on an empty loop stays lit");
        h.k.set(pQuant, 0); h.k.set(pRecord, 1); h.run(1, src); h.k.set(pRecord, 0); h.run(.2, src);
        h.k.set(pQuant, 2); h.run(.2, src); h.k.set(pOverdub, 1); h.run(.02, src);
        CHECK(h.k.getInt(pStatus) == sWaitDub, "a waiting function does not say so (status %d)", h.k.getInt(pStatus));
    }
    {
        Host h;                                                 // a loaded project must not start anything
        h.k.setProgram(1);
        h.run(.1, quiet);
        h.k.set(pRecord, 1);
        const std::vector<uint8_t> saved = h.k.internalSaveState();
        Host g;
        g.k.setProgram(1); g.run(.1, quiet);
        g.k.internalLoadState(saved.data(), saved.size());
        g.run(.5, src);
        CHECK(g.k.getInt(pStatus) == sEmpty && g.k.engine.running() == kn::None, "a loaded project started recording");
    }
    {
        Host h;                                                 // the three head settings
        h.k.setProgram(8);
        CHECK(h.k.getInt(pPitch) == 12, "head A of Octave Shadow is %d", h.k.getInt(pPitch));
        h.k.set(pSlot, 1);
        CHECK(h.k.getInt(pPitch) == 7, "head B is %d", h.k.getInt(pPitch));
        h.k.set(pPitch, 3); h.k.set(pSlot, 0); h.k.set(pSlot, 1);
        CHECK(h.k.getInt(pPitch) == 3 && h.k.getInt(slotParam(1, fPitch)) == 3 && h.k.getInt(slotParam(0, fPitch)) == 12, "a head setting was not stored");
        for (int p = 0; p < h.k.numPrograms(); p++)
        {
            Host g; g.k.setProgram(p); g.run(.1, quiet);
            for (int i = pRecord; i <= pClear; i++) CHECK(g.k.getInt(i) == 0, "program %d has button %d on", p, i);
            CHECK(g.k.getInt(pAuto) == (p == 0), "program %d Auto", p);
        }
        std::printf("front: %d programs checked\n", h.k.numPrograms());
    }
}

static void demos()
{
    static const int progs[] = {1, 8, 10, 11, 14, 18, 26, 27};
    char path[200];
    for (int s = 0; s < 4; s++)
    {
        auto sig = [&](long long t, float& l, float& r) { l = r = kSrc[s](t); };
        long long from = -1;                        // eased down over 50 ms, so the test itself does not click
        auto soft = [&](long long t, float& l, float& r) { if (from < 0) from = t; l = r = float(std::max(.12, 1.0 - .88 * double(t - from) / 2205)) * kSrc[s](t); };
        { Host h; h.k.set(pOn, 0); h.run(8, sig); std::snprintf(path, sizeof path, "build/demos/%s_dry.wav", kSrcName[s]); wav(path, h.out, h.outR); }
        for (int p : progs)
        {
            from = -1;
            Host h;
            h.k.setProgram(p); h.run(.01, sig); h.k.set(pQuant, 0);
            h.k.set(pDryLoop, 50);
            h.k.set(pRecord, 1); h.run(2, sig); h.k.set(pRecord, 0); h.run(2, sig);
            h.run(4, soft);                                      // loud, then quiet playing over the loop
            float peak = 0; for (float v : h.out) peak = std::max(peak, std::fabs(v));
            CHECK(peak < 1.0f, "%s program %d peaks at %.2f", kSrcName[s], p, double(peak));
            std::snprintf(path, sizeof path, "build/demos/%s_%02d.wav", kSrcName[s], p); wav(path, h.out, h.outR);
        }
    }
    std::printf("demos written\n");
}

int main()
{
    front();
    demos();
    std::printf("%s: %d failure(s)\n", failures ? "FAILED" : "PASSED", failures);
    return failures ? 1 : 0;
}
