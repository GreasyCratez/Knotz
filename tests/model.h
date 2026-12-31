// model.h - a slow looper that does what kn_engine.h should do, written with plain vectors: no ring, no pieces, no fades.
// Written before the engine's edit functions. MIT, (c) 2026 GreasyCratez.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <deque>
#include <vector>

struct Model
{
    enum Fn { None, Rec, Dub, Rep, Ins, Mul, Paste };
    struct S { int16_t l, r; uint32_t serial; };                    // serial: consecutive for consecutive writes
    using Loop = std::vector<S>;

    double rate = 4000;
    Loop loop, ins, mul;
    std::deque<Loop> undo;
    int run = None, want = None, quant = 0;
    float gNow = -1;
    int sig = -1;
    uint32_t lastSrc = 0;
    bool mute = false, wantMute = false, restart = false, doUndo = false, doClear = false, playing = false, wrote = false;
    size_t pos = 0, at = 0, count = 0;
    double bpm = 120, beat0 = 0, decay = 1;
    long long n = 0;
    uint32_t serial = 10;

    size_t minLen() const { return size_t(rate / 20); }
    size_t maxLen() const { return size_t(rate * 40); }
    void setBpm(double b) { if (b == bpm) return; beat0 += double(n) * bpm / (60 * rate); n = 0; bpm = b; }

    bool boundary() const
    {
        if (quant == 0) return true;
        const double g = quant == 1 ? .25 : 4.0, inc = bpm / (60 * rate);
        const long long k = std::llround((beat0 + double(n) * inc) / g);
        return (long long)std::floor((double(k) * g - beat0) / inc + .4999) == n;
    }
    void push() { if (undo.size() == 32) undo.pop_front(); undo.push_back(loop); }
    void finish()
    {
        if (run == Rec) pos = 0;
        else if (run == Ins) { loop.insert(loop.begin() + long(at), ins.begin(), ins.end()); pos = loop.empty() ? 0 : (at + ins.size()) % loop.size(); ins.clear(); }
        else if (run == Mul) { loop = mul; mul.clear(); pos = 0; }
        else if (run == Paste)
        {
            const size_t L = loop.size();
            size_t c = std::min(std::min(count, L), maxLen() - L);
            Loop piece;
            for (size_t i = 0; i < c; ++i) piece.push_back(loop[(pos + L - c + i) % L]);
            loop.insert(loop.begin() + long(pos), piece.begin(), piece.end());
        }
        run = None;
    }
    void start(int f)
    {
        if (f != None && f != Rec && loop.empty()) { want = None; return; }
        if (f == None) return;
        push();
        run = f; sig = -1;
        if (f == Rec) { loop.clear(); pos = 0; }
        if (f == Ins) { ins.clear(); at = pos; }
        if (f == Mul) mul.clear();
        count = 0;
    }
    S value(float inL, float inR, const S* old) const
    {
        const float g = gNow;
        // over 29490 (-0.9 dB) a soft ceiling rounds the sum off, so piling up never wraps
        auto soft = [](int v) {
            const int a = std::abs(v);
            if (a > 29490) { const int w = 29490 + int(3277.f * std::tanh(float(a - 29490) / 3277.f)); v = v > 0 ? w : -w; }
            return int16_t(v);
        };
        const int l = (old ? int(float(old->l) * g) : 0) + int(std::lrintf(inL * 32767.f));
        const int r = (old ? int(float(old->r) * g) : 0) + int(std::lrintf(inR * 32767.f));
        return {soft(l), soft(r), 0};
    }
    // One sample. Returns true when a loop sample is heard, and puts it in out.
    bool step(float inL, float inR, S& out)
    {
        if (doClear) { doClear = false; loop.clear(); undo.clear(); ins.clear(); mul.clear(); run = want = None; mute = wantMute = false; pos = 0; }
        if (doUndo)
        {
            doUndo = false;
            want = None;
            if (run != None) { run = None; ins.clear(); mul.clear(); }
            if (!undo.empty()) { loop = undo.back(); undo.pop_back(); pos = loop.empty() ? 0 : pos % loop.size(); }
        }
        const bool idleStart = want == Rec && run == None && loop.empty();
        if (idleStart && !playing) { beat0 = 0; n = 0; }                          // nothing playing: the grid starts here
        if (boundary())
        {
            if (restart) { restart = false; pos = 0; }
            mute = wantMute;
            const bool tooShort = (run == Rec && loop.size() < minLen()) || (run == Mul && mul.size() < minLen());
            if (want != run && !tooShort) { finish(); start(want); }
        }
        const bool heard = !loop.empty() && !mute && run != Rec && run != Rep && run != Ins;
        if (heard) out = loop[pos];
        const size_t L = loop.size();
        {
            const float to = float(decay), step = 1.f / float(std::max(8, int(rate * .01)));
            if (gNow < 0) gNow = to;
            gNow += gNow < to ? std::min(step, to - gNow) : -std::min(step, gNow - to);
        }
        const bool writes = run == Rec || run == Ins || (L && (run == Mul || run == Dub || run == Rep || decay < 1 || gNow < 1));
        const int now = writes ? run : -1;
        if (now != sig) serial += 1000;
        sig = now;
        if (writes && run != Rec && run != Ins && run != Rep && L)
        {
            if (loop[pos].serial != lastSrc + 1) serial += 1000;
            lastSrc = loop[pos].serial;
        }
        if (run == Rec) { S s = value(inL, inR, nullptr); s.serial = serial++; loop.push_back(s); if (loop.size() >= maxLen()) { want = None; finish(); } }
        else if (run == Ins) { S s = value(inL, inR, nullptr); s.serial = serial++; ins.push_back(s); if (loop.size() + ins.size() >= maxLen()) { want = None; finish(); } }
        else if (L)
        {
            if (run == Mul) { S s = value(inL, inR, &loop[pos]); s.serial = serial++; mul.push_back(s); }
            else if (run == Dub) { S s = value(inL, inR, &loop[pos]); s.serial = serial++; loop[pos] = s; }
            else if (run == Rep) { S s = value(inL, inR, nullptr); s.serial = serial++; loop[pos] = s; }
            else if (decay < 1 || gNow < 1) { S s = value(0, 0, &loop[pos]); s.serial = serial++; loop[pos] = s; }
            if (run == Paste) ++count;
            pos = (pos + 1) % L;
            if (run == Mul && mul.size() >= maxLen()) { want = None; finish(); }
        }
        ++n;
        return heard;
    }
};
