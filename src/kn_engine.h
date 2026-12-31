// kn_engine.h - the Knotz looper: a loop that is a list of pieces of one long, write-only history.
//
// The history is a ring of 16-bit stereo frames (80 s or more). Nothing is ever edited in place: every new sound (a
// take, an overdub pass, a decayed copy) is written after the last one, and the loop is a list of {start, length} pieces
// of that ring. An edit changes the list only, so Undo is exact: it puts the old list back. The write head steps over
// the pieces of the loop that is playing, so that loop can never be damaged; an undo level whose audio is about to be
// overwritten is dropped instead (lost()).
//
// Sound comes out of "readers": each follows one position, and whenever that position jumps (a splice, the loop seam,
// Undo, Mute, Restart ...) it cross-fades over 10 ms from what it was about to play (made from what was just heard) to
// the new place. A jump during a fade takes the running fade with it, so a fade is bridged, never cut.
//
// MIT, (c) 2026 GreasyCratez.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace kn {

enum Fn { None, Rec, Dub, Rep, Ins, Mul, Paste };
constexpr int kLevels = 32, kPieces = 1024, kMaxFade = 2048, kZero = 10, kTab = 512;
constexpr double kMaxLoopS = 40.0, kHistoryS = 80.0;

struct Piece { uint32_t start, len; };
struct List
{
    int count = 0;
    uint32_t len = 0;
    Piece p[kPieces];
    void clear() { count = 0; len = 0; }
    void copy(const List& o) { count = o.count; len = o.len; if (count) std::memcpy(p, o.p, size_t(count) * sizeof(Piece)); }
};

struct Settings
{
    float out = 1, dryLoop = .5f, decay = 1, headMix = 0;
    float pitch = 0, glideMs = 0, drift = 0, feed = 0;
    int stutter = 0;                       // 0 = the whole loop, then 1/2 dotted, 1/2, 1/2 triplet, 1/4 dotted ... 1/64 triplet
    bool reverse = false;
    float lowCut = 0, highCut = 1;         // 0 = off, 1 = off
    int quant = 0, scroll = 0, scrollDiv = 4;
    bool engage = true, autoRec = false;
    float shuffle = 0, slip = 0, stuck = 0, gaps = 0, lies = 0, fray = 0, drag = 0;
};

struct Clock
{
    double bpm = 120, ppq = 0;
    bool playing = false;
};

inline double stutterPart(int i)
{
    if (i <= 0) return 1.0;
    const int d = 2 << ((i - 1) / 3);
    static const double k[3] = {1.5, 1.0, 2.0 / 3.0};
    return k[(i - 1) % 3] / double(d);
}

class Engine
{
public:
    // ---- set-up ----------------------------------------------------------------------------------------------------
    void prepare(double rate)
    {
        rate_ = rate;
        uint32_t cap = 1024;
        while (double(cap) < rate * kHistoryS) cap <<= 1;
        cap_ = cap; mask_ = cap - 1;
        mem_.assign(size_t(cap) * 2, 0);
        mark_.assign(size_t(cap) / 32, 0);
        fade_ = std::min(kMaxFade, std::max(8, int(rate * .01)));
        win_.resize(size_t(fade_));
        for (int i = 0; i < fade_; ++i) win_[size_t(i)] = float(.5 - .5 * std::cos(3.14159265358979 * (i + 1) / (fade_ + 1)));
        mirror_ = std::min(Reader::kBack - 1, std::min(fade_, std::max(4, int(rate * .003))));
        lists_.assign(size_t(kLevels + 3), List());
        cur_ = &lists_[kLevels]; build_ = &lists_[kLevels + 1]; view_ = &lists_[kLevels + 2];
        preLen_ = std::min(kMaxFade, fade_ + 16);
        pre_.assign(size_t(preLen_) * 2, 0.f);
        sinc_.resize(size_t(kZero * kTab + 2));
        const double beta = 8.0;
        auto bessel = [](double x) { double s = 1, t = 1; for (int k = 1; k < 30; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
        for (int i = 0; i <= kZero * kTab; ++i)
        {
            const double x = double(i) / kTab, u = x / kZero;
            const double s = i == 0 ? 1.0 : std::sin(3.14159265358979 * x) / (3.14159265358979 * x);
            sinc_[size_t(i)] = float(s * bessel(beta * std::sqrt(std::max(0.0, 1 - u * u))) / bessel(beta));
        }
        sinc_[size_t(kZero * kTab + 1)] = 0.f;
        for (int i = 1; i < kZero; ++i) sinc_[size_t(i * kTab)] = 0.f;
        clearAll();
        head_ = 0; dry_.reset(); fx_.reset(); preAt_ = 0;
        gDry_ = -1; gDecay_ = -1; hpMix_ = lpMix_ = gFeed_ = 0;
    }

    // ---- commands (from the panel; acted on at the next sample, or the next grid line) ----------------------------
    void want(int f) { want_ = f; }
    int wanted() const { return want_; }
    int running() const { return run_; }
    void setMute(bool m) { wantMute_ = m; }
    bool muteWanted() const { return wantMute_; }
    bool muted() const { return mute_; }
    void restart() { restart_ = true; }
    bool restartWaiting() const { return restart_; }
    void undo() { doUndo_ = true; }
    void clear() { doClear_ = true; }
    void keep() { doKeep_ = true; }
    void quiet()                                    // the host stopped us: functions end, the loop stays
    {
        want_ = None;
        if (run_ != None) finish();
        postLeft_ = 0; restart_ = doUndo_ = doKeep_ = false;
        dry_.reset(); fx_.reset();
    }

    // ---- what it holds ---------------------------------------------------------------------------------------------
    uint32_t length() const { return cur_->len; }
    uint32_t position() const { return pos_; }
    int undoLevels() const { return levels_; }
    bool lost() const { return lost_; }
    bool scrolled() const { return scrolled_; }
    int pieces() const { return cur_->count; }
    bool full() const { return full_; }
    size_t bytes() const { return mem_.size() * sizeof(int16_t) + mark_.size() * 4 + lists_.size() * sizeof(List); }
    void copyLoop(std::vector<int16_t>& out) const
    {
        out.clear();
        for (int i = 0; i < cur_->count; ++i)
            for (uint32_t k = 0; k < cur_->p[i].len; ++k)
            {
                const uint32_t a = (cur_->p[i].start + k) & mask_;
                out.push_back(mem_[a * 2]); out.push_back(mem_[a * 2 + 1]);
            }
    }
    bool autoDone = false, adopted = false;         // for the panel: Auto has done its job / a scrolled window was kept

    // ---- audio -----------------------------------------------------------------------------------------------------
    void process(const Settings& s, const Clock& c, const float* inL, const float* inR, float* outL, float* outR, int n)
    {
        const double bpm = c.bpm >= 20 && c.bpm <= 400 ? c.bpm : 120;
        if (bpm != bpm_) { beat0_ += double(n_) * bpm_ / (60 * rate_); n_ = 0; bpm_ = bpm; }
        const double inc = bpm_ / (60 * rate_);
        const float x = s.dryLoop < 0 ? 0 : s.dryLoop > 1 ? 1 : s.dryLoop;
        const float tDry = std::min(1.f, 2.f * (1.f - x)), tLoop = std::pow(x, 1.32f), tMix = s.headMix, tOut = s.out;
        const float tOn = s.engage ? 1.f : 0.f;
        if (gDry_ < 0) { gDry_ = tDry; gLoop_ = tLoop; gMix_ = tMix; gOut_ = tOut; gOn_ = tOn; }
        if (gDecay_ < 0) gDecay_ = s.decay;
        const float step = 1.f / float(fade_);
        const float slow = step / 3.f;                                 // levels take 30 ms: no corner to hear
        auto move = [slow](float& g, float t) { g += g < t ? std::min(slow, t - g) : -std::min(slow, g - t); };
        const bool cuts = s.lowCut > 0 || s.highCut < 1;
        const float hpA = cuts ? coef(20.f * std::pow(25.f, s.lowCut)) : 0.f;
        const float lpA = cuts ? coef(500.f * std::pow(40.f, s.highCut)) : 1.f;
        if (s.scroll == 0) scrollHold_ = false;

        for (int i = 0; i < n; ++i)
        {
            const float l = inL[i], r = inR[i];

            // ---- what the panel asked for --------------------------------------------------------------------------
            if (doClear_) { doClear_ = false; clearAll(); }
            if (doUndo_) { doUndo_ = false; doUndoNow(s); }
            if (doKeep_) { doKeep_ = false; if (scrolled_) adopt(); }
            if (scrolled_ && (s.scroll == 0 || scrollHold_)) leaveScroll();
            if (s.scroll > 0 && !scrollHold_ && cur_->len && run_ == None) enterScroll(s);
            if (scrolled_ && want_ != None) adopt();
            if (s.autoRec && cur_->len == 0 && run_ == None && want_ == None && std::fabs(l) + std::fabs(r) > .02f)
            {
                want_ = Rec; autoLeft_ = uint32_t(std::min(kMaxLoopS * rate_, 4.0 * 60.0 / bpm_ * rate_) + .5);
            }
            const bool idleStart = want_ == Rec && run_ == None && cur_->len == 0;
            if (idleStart && !c.playing) { beat0_ = 0; n_ = 0; }
            if (autoLeft_ || boundary(s.quant, c, i, inc))
            {
                if (restart_) { restart_ = false; pos_ = 0; slipOff_ = 0; }
                mute_ = wantMute_;
                const bool tooShort = (run_ == Rec && cur_->len < minLen()) || (run_ == Mul && build_->len < minLen());
                if (want_ != run_ && !tooShort) { finish(); start(want_); }
            }

            // ---- the two heads -------------------------------------------------------------------------------------
            const List& v = scrolled_ ? *view_ : *cur_;
            const bool heard = v.len && !mute_ && run_ != Rec && run_ != Rep && run_ != Ins;
            if (v.len && pos_ >= v.len) pos_ %= v.len;
            float a[2] = {0, 0}, b[2] = {0, 0};
            double phys = 0;
            if (heard) phys = double(at(v, readPos(s, v.len)));
            dry_.run(*this, heard, phys, 1.0, a);
            move(gMix_, tMix);
            const bool useHead = gMix_ > 0 || tMix > 0 || s.feed > 0 || gFeed_ > 0;
            if (useHead && v.len) headSample(s, v, heard, b);
            else if (useHead) { fx_.run(*this, false, 0, 1.0, b); headLive_ = false; }      // nothing to play: fade out
            else { fx_.reset(); headLive_ = false; b[0] = a[0]; b[1] = a[1]; }

            // ---- writing -------------------------------------------------------------------------------------------
            if (!scrolled_) write(s, l, r, b, cuts, hpA, lpA);
            pre_[size_t(preAt_) * 2] = l; pre_[size_t(preAt_) * 2 + 1] = r;
            if (++preAt_ == preLen_) preAt_ = 0;
            if (scrolled_ && v.len) { if (++pos_ >= v.len) { pos_ = 0; cycle(s); } }
            if (autoLeft_ && run_ == Rec && --autoLeft_ == 0) { want_ = None; finish(); autoDone = true; }
            if (autoLeft_ && run_ != Rec) autoLeft_ = 0;
            ++n_;

            // ---- the mix -------------------------------------------------------------------------------------------
            move(gDry_, tDry); move(gLoop_, tLoop); move(gOn_, tOn); move(gOut_, tOut);
            float wl = a[0] + (b[0] - a[0]) * gMix_, wr = a[1] + (b[1] - a[1]) * gMix_;
            if (s.gaps > 0 || gGap_ < 1.f) gapsSample(s, wl, wr);
            if (s.fray > 0 || s.drag > 0) wear(s, wl, wr);
            const float yl = sum(gDry_ * l, gLoop_ * wl) * gOut_, yr = sum(gDry_ * r, gLoop_ * wr) * gOut_;
            outL[i] = l + (yl - l) * gOn_;
            outR[i] = r + (yr - r) * gOn_;
        }
        if (c.playing) { beat0_ = c.ppq + n * inc; n_ = 0; }
    }

private:
    // ---- readers ---------------------------------------------------------------------------------------------------
    struct Reader
    {
        static constexpr int kBack = 256;
        double prev = 0;
        bool live = false;
        int k = kMaxFade, at = 0;
        float past[kBack][2] = {}, snap[kBack][2] = {};
        void reset() { live = false; k = kMaxFade; std::memset(past, 0, sizeof past); }
        // What it would have gone on to play is made from what was just heard (its mirror image through the last
        // sample, dying over 3 ms), so the fade never depends on the tape and a jump during a fade takes it along.
        void run(Engine& e, bool have, double target, double s, float* out)
        {
            const int N = e.fade_, D = e.mirror_;
            bool jump = live != have;
            if (live && have)
            {
                double d = target - (prev + s);
                d -= double(e.cap_) * std::floor(d / double(e.cap_) + .5);
                jump = std::fabs(d) > .75 || e.crosses(prev, target);
            }
            if (jump)
            {
                for (int j = 0; j < D; ++j) { const int i = (at - 1 - j) & (kBack - 1); snap[j][0] = past[i][0]; snap[j][1] = past[i][1]; }
                k = 0;
            }
            float v[2] = {0, 0};
            if (have) e.read(target, s, v);
            if (k < N)
            {
                const float w = e.win_[size_t(k)];
                const int j = k + 1;
                const float u = float(j) / float(D), g = 1.f - u * u * (3.f - 2.f * u);
                for (int c = 0; c < 2; ++c)
                {
                    const float t = snap[0][c] + (j < D ? (snap[0][c] - snap[j][c]) * g : 0.f);
                    v[c] = std::max(-1.f, std::min(1.f, t)) * (1.f - w) + v[c] * w;
                }
                ++k;
            }
            out[0] = v[0]; out[1] = v[1];
            past[at][0] = v[0]; past[at][1] = v[1];
            at = (at + 1) & (kBack - 1);
            live = have; prev = target;
        }
    };

    bool marked(uint32_t i) const { return (mark_[i >> 5] >> (i & 31)) & 1u; }
    // Did the step from one place of the tape to the next run over the start of another writing session?
    bool crosses(double a, double b) const
    {
        uint32_t i = uint32_t(int64_t(std::min(a, b))), j = uint32_t(int64_t(std::max(a, b)));
        if (j - i > 8) return false;                       // round the end of the ring
        for (uint32_t k = i + 1; k <= j; ++k) if (marked(k & mask_)) return true;
        return false;
    }

    // One frame at a fractional place of the ring; read faster than recorded, it is low-passed below the new Nyquist.
    void read(double p, double s, float* out) const
    {
        const double fl = std::floor(p);
        const float fr = float(p - fl);
        const double sp = std::fabs(s);
        const uint32_t i0 = uint32_t(int64_t(fl)) & mask_;
        if (fr == 0.f && sp <= 1.0)
        {
            out[0] = float(mem_[i0 * 2]) * (1.f / 32767.f); out[1] = float(mem_[i0 * 2 + 1]) * (1.f / 32767.f);
            return;
        }
        const float cut = sp > 1.0001 ? float(.86 / sp) : 1.f;
        const float reach = float(kZero) / cut;
        const int from = int(std::ceil(fr - reach)), to = int(std::floor(fr + reach));
        const float scale = cut * float(kTab);
        // The kernel may not look into another writing session: beyond the splice the tape is something else, so it sees
        // the sound mirrored through the last frame instead.
        int lo = from, hi = to;
        for (int k = 0; k >= lo; --k) if (marked(uint32_t(int64_t(i0) + k) & mask_)) { lo = k; break; }
        for (int k = 1; k <= hi; ++k) if (marked(uint32_t(int64_t(i0) + k) & mask_)) { hi = k - 1; break; }
        if (hi < lo) hi = lo;
        float l = 0, r = 0;
        for (int k = from; k <= to; ++k)
        {
            const float t = std::fabs(float(k) - fr) * scale;
            const int j = int(t);
            if (j >= kZero * kTab) continue;
            const float h = sinc_[size_t(j)] + (sinc_[size_t(j + 1)] - sinc_[size_t(j)]) * (t - float(j));
            const int e = k < lo ? lo : k > hi ? hi : k;
            const uint32_t a = uint32_t(int64_t(i0) + e) & mask_;
            if (e == k) { l += h * float(mem_[a * 2]); r += h * float(mem_[a * 2 + 1]); }
            else
            {
                const int m = std::min(hi, std::max(lo, 2 * e - k));
                const uint32_t b = uint32_t(int64_t(i0) + m) & mask_;
                auto in = [](int x) { return float(x < -32767 ? -32767 : x > 32767 ? 32767 : x); };
                l += h * in(2 * mem_[a * 2] - mem_[b * 2]); r += h * in(2 * mem_[a * 2 + 1] - mem_[b * 2 + 1]);
            }
        }
        out[0] = l * cut * (1.f / 32767.f); out[1] = r * cut * (1.f / 32767.f);
    }

    // ---- lists -----------------------------------------------------------------------------------------------------
    int find(const List& v, uint32_t pos, uint32_t& base) const
    {
        int i = 0;
        uint32_t b = 0;
        if (hintList_ == &v && hint_ < v.count && hintBase_ <= pos) { i = hint_; b = hintBase_; }
        while (i < v.count && pos >= b + v.p[i].len) { b += v.p[i].len; ++i; }
        base = b;
        if (i < v.count) { hintList_ = &v; hint_ = i; hintBase_ = b; }
        return i;
    }
    uint32_t at(const List& v, uint32_t pos) const
    {
        uint32_t b;
        const int i = find(v, pos, b);
        return (v.p[i].start + (pos - b)) & mask_;
    }
    bool joins(const Piece& a, const Piece& b) const { return ((a.start + a.len) & mask_) == b.start; }
    static void open(List& v, int i, int n)
    {
        std::memmove(v.p + i + n, v.p + i, size_t(v.count - i) * sizeof(Piece));
        v.count += n;
    }
    static void shut(List& v, int i)
    {
        std::memmove(v.p + i, v.p + i + 1, size_t(v.count - i - 1) * sizeof(Piece));
        --v.count;
    }
    // A new frame at phys goes in before position pos.
    bool insert(List& v, uint32_t pos, uint32_t phys)
    {
        if (v.count + 2 > kPieces) return false;
        uint32_t b = 0;
        int i = pos >= v.len ? v.count : find(v, pos, b);
        const uint32_t off = i < v.count ? pos - b : 0;
        const Piece one{phys, 1};
        hintList_ = nullptr;
        if (off == 0)
        {
            if (i > 0 && joins(v.p[i - 1], one)) ++v.p[i - 1].len;
            else { open(v, i, 1); v.p[i] = one; }
        }
        else
        {
            const Piece old = v.p[i];
            open(v, i + 1, 2);
            v.p[i].len = off; v.p[i + 1] = one; v.p[i + 2] = {(old.start + off) & mask_, old.len - off};
        }
        ++v.len;
        return true;
    }
    // The frame at pos is now the one at phys.
    bool put(List& v, uint32_t pos, uint32_t phys)
    {
        if (v.count + 3 > kPieces) return false;
        uint32_t b;
        int i = find(v, pos, b);
        uint32_t off = pos - b;
        const Piece one{phys, 1};
        if (off == 0 && i > 0 && joins(v.p[i - 1], one))
        {
            ++v.p[i - 1].len;
            v.p[i].start = (v.p[i].start + 1) & mask_;
            if (--v.p[i].len == 0)
            {
                shut(v, i);
                if (i < v.count && joins(v.p[i - 1], v.p[i])) { v.p[i - 1].len += v.p[i].len; shut(v, i); }
            }
            hintList_ = &v; hint_ = i - 1; hintBase_ = b + 1 - v.p[i - 1].len;      // the piece that now holds pos
            if (hintBase_ > pos) hintList_ = nullptr;
            return true;
        }
        const Piece old = v.p[i];
        const uint32_t right = old.len - off - 1;
        hintList_ = nullptr;
        if (off) { v.p[i].len = off; open(v, i + 1, 1); ++i; v.p[i] = one; }
        else v.p[i] = one;
        if (right) { open(v, i + 1, 1); v.p[i + 1] = {(old.start + off + 1) & mask_, right}; }
        else if (i + 1 < v.count && joins(v.p[i], v.p[i + 1])) { v.p[i].len += v.p[i + 1].len; shut(v, i + 1); }
        return true;
    }
    // Stutter-paste: the c frames before pos (round the seam) are put in again at pos.
    bool paste(uint32_t c)
    {
        const uint32_t L = cur_->len;
        if (!c || !L) return true;
        List& t = *build_;
        t.clear();
        uint32_t from = (pos_ + L - c) % L, left = c;
        while (left)
        {
            uint32_t b;
            const int i = find(*cur_, from, b);
            const uint32_t take = std::min(left, b + cur_->p[i].len - from);
            if (t.count >= kPieces) { full_ = true; return false; }
            t.p[t.count++] = {(cur_->p[i].start + (from - b)) & mask_, take};
            left -= take; from = (from + take) % L;
        }
        if (cur_->count + t.count + 1 > kPieces) { full_ = true; return false; }
        uint32_t b = 0;
        int i = pos_ >= L ? cur_->count : find(*cur_, pos_, b);
        const uint32_t off = i < cur_->count ? pos_ - b : 0;
        hintList_ = nullptr;
        if (off)
        {
            const Piece old = cur_->p[i];
            open(*cur_, i + 1, 1);
            cur_->p[i].len = off; cur_->p[i + 1] = {(old.start + off) & mask_, old.len - off};
            ++i;
        }
        open(*cur_, i, t.count);
        std::memcpy(cur_->p + i, t.p, size_t(t.count) * sizeof(Piece));
        cur_->len += c;
        t.clear();
        return true;
    }

    // ---- the write head --------------------------------------------------------------------------------------------
    uint32_t grab()
    {
        if (!free_)
        {
            const List* keep[2] = {cur_, build_};
            for (bool again = true; again;)
            {
                again = false;
                for (const List* v : keep)
                    for (int i = 0; i < v->count; ++i)
                    {
                        const uint32_t d = (head_ - v->p[i].start) & mask_;
                        if (d < v->p[i].len) { written_ += v->p[i].len - d; head_ = (v->p[i].start + v->p[i].len) & mask_; again = true; fresh_ = true; }
                    }
            }
            uint32_t run = 256;
            for (const List* v : keep)
                for (int i = 0; i < v->count; ++i)
                {
                    const uint32_t d = (v->p[i].start - head_) & mask_;
                    if (d < run) run = d;
                }
            free_ = std::max<uint32_t>(1, run);
            drop(head_, free_);
        }
        --free_;
        const uint32_t a = head_;
        if (fresh_) mark_[a >> 5] |= 1u << (a & 31); else mark_[a >> 5] &= ~(1u << (a & 31));
        fresh_ = false;
        head_ = (head_ + 1) & mask_;
        ++written_;
        return a;
    }
    void drop(uint32_t from, uint32_t n)        // undo levels that use what is about to be written, and all older ones
    {
        for (int k = levels_ - 1; k >= 0; --k)
        {
            const List& v = lists_[size_t((base_ + k) % kLevels)];
            for (int i = 0; i < v.count; ++i)
                if (((v.p[i].start - from) & mask_) < n || ((from - v.p[i].start) & mask_) < v.p[i].len)
                {
                    base_ = (base_ + k + 1) % kLevels; levels_ -= k + 1; lost_ = true;
                    return;
                }
        }
    }
    void store(uint32_t a, int l, int r) { mem_[a * 2] = limit(l); mem_[a * 2 + 1] = limit(r); }
    static int16_t limit(int v)
    {
        if (v > 29490) v = 29490 + int(3277.f * std::tanh(float(v - 29490) / 3277.f));
        else if (v < -29490) v = -29490 - int(3277.f * std::tanh(float(-v - 29490) / 3277.f));
        return int16_t(v);
    }
    // Dry plus loop, bent over before it passes full scale. Either one alone comes through untouched.
    static float sum(float d, float w)
    {
        const float s = d + w, m = std::fabs(s), t = std::max(.9f, std::max(std::fabs(d), std::fabs(w)));
        if (m <= t) return s;
        const float h = 1.f - t, y = h > 1e-4f ? t + h * std::tanh((m - t) / h) : t;
        return s < 0 ? -y : y;
    }
    static int fix(float x) { return int(std::lrintf((x < -1 ? -1 : x > 1 ? 1 : x) * 32767.f)); }

    // What the loop frame at phys becomes on this pass.
    void passed(uint32_t phys, const float* fx, int& l, int& r)
    {
        const float g = gDecay_;
        if (hpMix_ <= 0 && lpMix_ <= 0 && gFeed_ <= 0) { l = int(float(mem_[phys * 2]) * g); r = int(float(mem_[phys * 2 + 1]) * g); return; }
        float v[2] = {float(mem_[phys * 2]), float(mem_[phys * 2 + 1])};
        for (int c = 0; c < 2; ++c)
        {
            if (gFeed_ > 0) v[c] += (fx[c] * 32767.f - v[c]) * gFeed_;
            if (hpMix_ > 0) { hp_[c] += hpA_ * (v[c] - hp_[c]) + 1e-18f; v[c] -= hp_[c] * hpMix_; }
            else hp_[c] = 0;
            if (lpMix_ > 0) { lp1_[c] += lpA_ * (v[c] - lp1_[c]) + 1e-18f; lp2_[c] += lpA_ * (lp1_[c] - lp2_[c]) + 1e-18f; v[c] += (lp2_[c] - v[c]) * lpMix_; }
            else lp1_[c] = lp2_[c] = v[c];
            v[c] = std::max(-60000.f, std::min(60000.f, v[c] * g));
        }
        l = int(v[0]); r = int(v[1]);
    }
    float coef(float hz) const { return 1.f - std::exp(-6.2831853f * std::min(hz, float(rate_) * .45f) / float(rate_)); }

    void write(const Settings& s, float inL, float inR, const float* fx, bool cuts, float hpA, float lpA)
    {
        const uint32_t L = cur_->len;
        const float step = 1.f / float(fade_);
        auto ramp = [step](float& g, float t) { g += g < t ? std::min(step, t - g) : -std::min(step, g - t); };
        ramp(gDecay_, s.decay); ramp(hpMix_, s.lowCut > 0 ? 1.f : 0.f); ramp(lpMix_, s.highCut < 1 ? 1.f : 0.f); ramp(gFeed_, s.feed);
        // a filter's corner glides to its new place (the last setting stays while it fades out)
        if (s.lowCut > 0) hpA_ = hpMix_ > step ? hpA_ + (hpA - hpA_) * step : hpA;
        if (s.highCut < 1) lpA_ = lpMix_ > step ? lpA_ + (lpA - lpA_) * step : lpA;
        const bool rewrites = gDecay_ < 1 || s.decay < 1 || hpMix_ > 0 || lpMix_ > 0 || cuts || gFeed_ > 0 || s.feed > 0;
        if (run_ == Rec || run_ == Ins)
        {
            session(run_);
            const uint32_t w = grab();
            const uint32_t where = run_ == Rec ? L : at_ + taken_;
            store(w, fix(inL), fix(inR));
            if (!insert(*cur_, where, w)) { full_ = true; want_ = None; finish(); return; }
            ++taken_;
            if (cur_->len >= maxLen()) { want_ = None; finish(); }
            return;
        }
        const bool writes = L && (run_ == Mul || run_ == Dub || run_ == Rep || rewrites);
        if (!writes) { post(inL, inR); session_ = -1; }
        if (!L) return;
        if (writes)
        {
            postLeft_ = 0;
            session(run_);
            const uint32_t p = at(*cur_, pos_);
            if (run_ != Rep)                            // what is copied forward keeps its splices marked
            {
                if (p != ((lastSrc_ + 1) & mask_) || marked(p)) fresh_ = true;
                lastSrc_ = p;
            }
            int l = 0, r = 0;
            if (run_ != Rep) passed(p, fx, l, r);
            if (run_ == Mul || run_ == Dub || run_ == Rep) { l += fix(inL); r += fix(inR); }
            const uint32_t w = grab();
            store(w, l, r);
            if (run_ == Mul) { if (!insert(*build_, build_->len, w)) { full_ = true; want_ = None; } }
            else if (!put(*cur_, pos_, w)) full_ = true;
        }
        if (run_ == Paste) ++taken_;
        if (++pos_ >= cur_->len) { pos_ = 0; cycle(s); }
        if (run_ == Mul && (build_->len >= maxLen() || full_)) { want_ = None; finish(); }
    }
    void session(int what) { if (what != session_) { session_ = what; fresh_ = true; } }
    // After a take, 10 ms more are written past its end, so a head reading at another speed has its continuation.
    void post(float inL, float inR)
    {
        if (!postLeft_) return;
        --postLeft_;
        int l = fix(inL), r = fix(inR);
        const List* v = postFrom_;
        if (v && v->len)
        {
            postPos_ %= v->len;
            const uint32_t p = at(*v, postPos_++);
            l += mem_[p * 2]; r += mem_[p * 2 + 1];
        }
        const uint32_t w = grab();
        store(w, l, r);
    }

    // ---- functions -------------------------------------------------------------------------------------------------
    uint32_t minLen() const { return uint32_t(rate_ / 20); }
    uint32_t maxLen() const { return uint32_t(rate_ * kMaxLoopS); }
    bool boundary(int quant, const Clock& c, int i, double inc) const
    {
        if (quant == 0) return true;
        const double g = quant == 1 ? .25 : 4.0;
        const double b0 = c.playing ? c.ppq : beat0_;
        const long long n = c.playing ? i : n_;
        // the sample nearest the grid line; the odd .4999 keeps a line that falls half way from being missed between blocks
        const long long k = std::llround((b0 + double(n) * inc) / g);
        return (long long)std::floor((double(k) * g - b0) / inc + .4999) == n;
    }
    void push()
    {
        if (levels_ == kLevels) { base_ = (base_ + 1) % kLevels; --levels_; }
        lists_[size_t((base_ + levels_) % kLevels)].copy(*cur_);
        ++levels_;
    }
    List* top() { return levels_ ? &lists_[size_t((base_ + levels_ - 1) % kLevels)] : nullptr; }
    void preRoll()                              // what led up to the take, for a head that runs backwards into it
    {
        fresh_ = true;
        for (int k = 0; k < preLen_; ++k)
        {
            const int j = (preAt_ + k) % preLen_;
            const uint32_t w = grab();
            store(w, fix(pre_[size_t(j) * 2]), fix(pre_[size_t(j) * 2 + 1]));
        }
    }
    void start(int f)
    {
        if (f == None) return;
        if (f != Rec && !cur_->len) { want_ = None; return; }
        push();
        run_ = f; taken_ = 0; postLeft_ = 0; session_ = -1;
        if (f == Rec) { cur_->clear(); hintList_ = nullptr; free_ = 0; pos_ = 0; preRoll(); }
        if (f == Ins) { at_ = pos_; preRoll(); }
        if (f == Mul) build_->clear();
    }
    void finish()
    {
        postFrom_ = nullptr; postPos_ = 0;
        if (run_ == Rec) { pos_ = 0; postLeft_ = uint32_t(preLen_); }
        else if (run_ == Ins) { pos_ = cur_->len ? (at_ + taken_) % cur_->len : 0; postLeft_ = uint32_t(preLen_); }
        else if (run_ == Dub || run_ == Rep) { postFrom_ = run_ == Dub ? cur_ : nullptr; postPos_ = pos_; postLeft_ = uint32_t(preLen_); }
        else if (run_ == Mul)
        {
            postFrom_ = top(); postPos_ = pos_; postLeft_ = uint32_t(preLen_);
            cur_->copy(*build_); build_->clear(); hintList_ = nullptr; free_ = 0; pos_ = 0;
        }
        else if (run_ == Paste)
        {
            const uint32_t L = cur_->len;
            paste(std::min(std::min(taken_, L), maxLen() > L ? maxLen() - L : 0));
            free_ = 0;
        }
        run_ = None;
    }
    void doUndoNow(const Settings& s)
    {
        want_ = None;
        if (run_ != None) { run_ = None; build_->clear(); }
        leaveScroll();
        int back = 1;
        if (s.lies > 0 && rnd() < s.lies) back = 2 + int(rnd() * 3.f);
        bool any = false;
        while (back-- > 0 && levels_)
        {
            cur_->copy(*top());
            --levels_;
            any = true;
        }
        if (any) { pos_ = cur_->len ? pos_ % cur_->len : 0; hintList_ = nullptr; free_ = 0; postLeft_ = 0; full_ = false; }
    }
    void clearAll()
    {
        if (!lists_.empty()) { cur_->clear(); build_->clear(); view_->clear(); }
        levels_ = 0; base_ = 0; run_ = want_ = None; mute_ = wantMute_ = false; restart_ = false; doUndo_ = doKeep_ = false;
        pos_ = 0; postLeft_ = 0; written_ = 0; free_ = 0; lost_ = false; full_ = false; scrolled_ = false; autoLeft_ = 0;
        slipOff_ = 0; hintList_ = nullptr;
        hp_[0] = hp_[1] = lp1_[0] = lp1_[1] = lp2_[0] = lp2_[1] = 0;
    }

    // ---- scroll ----------------------------------------------------------------------------------------------------
    void enterScroll(const Settings& s)
    {
        const uint32_t L = cur_->len;
        if (!scrolled_) { anchor_ = head_; anchorWritten_ = std::min<uint64_t>(written_, cap_ - 4096); postLeft_ = 0; }
        const uint32_t part = std::max<uint32_t>(1, L / uint32_t(std::max(1, s.scrollDiv)));
        const uint64_t room = anchorWritten_ > L ? anchorWritten_ - L : 0;
        const uint32_t k = uint32_t(std::min<uint64_t>(uint64_t(s.scroll), room / part));
        const uint32_t from = (anchor_ - k * part - L) & mask_;
        if (anchorWritten_ < L) return;
        if (!scrolled_ || view_->p[0].start != from || view_->len != L) { view_->count = 1; view_->len = L; view_->p[0] = {from, L}; hintList_ = nullptr; }
        scrolled_ = true;
    }
    void leaveScroll() { if (scrolled_) { scrolled_ = false; view_->clear(); hintList_ = nullptr; } }
    void adopt()
    {
        push();
        cur_->copy(*view_);
        leaveScroll();
        free_ = 0; scrollHold_ = true; adopted = true;
    }

    // ---- heads and bends -------------------------------------------------------------------------------------------
    float rnd() { seed_ = seed_ * 1664525u + 1013904223u; return float(seed_ >> 8) * (1.f / 16777216.f); }
    void cycle(const Settings& s)               // the main head came round
    {
        for (int k = 0; k < 8; ++k) shuf_[k] = rnd() < s.shuffle ? 1 + int(rnd() * 7.f) : 0;
        if (s.slip > 0 && rnd() < s.slip) slipOff_ += cur_->len / 16 * uint32_t(1 + int(rnd() * 3.f));
    }
    uint32_t readPos(const Settings& s, uint32_t L)
    {
        uint32_t p = pos_;
        if (s.shuffle > 0 && L >= 8) p = uint32_t((uint64_t(p) + uint64_t(shuf_[std::min<uint32_t>(7, p / (L / 8))]) * (L / 8)) % L);
        if (s.slip > 0)
        {
            if (rnd() < s.slip * 2.5f / float(rate_)) slipOff_ += uint32_t(rate_ * (.03f + .2f * rnd()));
            p = (p + L - slipOff_ % L) % L;
        }
        return p;
    }
    void headSample(const Settings& s, const List& v, bool heard, float* out)
    {
        const uint32_t L = v.len;
        const float want = s.pitch;
        if (!headLive_) { pitch_ = want; glideLeft_ = 0; pitchTo_ = want; }
        if (want != pitchTo_)
        {
            pitchTo_ = want;
            glideLeft_ = std::max(fade_, int(s.glideMs * .001f * float(rate_)));
            glideStep_ = (want - pitch_) / float(glideLeft_);
        }
        if (glideLeft_ > 0) { pitch_ += glideStep_; if (--glideLeft_ == 0) pitch_ = pitchTo_; ratioFor_ = 1e9f; }
        if (pitch_ != ratioFor_) { ratioFor_ = pitch_; ratio_ = std::pow(2.0, double(pitch_) / 12.0); }

        const bool neutral = s.stutter == 0 && s.drift == 0 && !s.reverse && pitch_ == 0 && s.stuck <= 0;
        double part = stutterPart(s.stutter);
        double win = std::max(64.0, std::floor(double(L) * part));
        if (s.stuck > 0) win = std::max(64.0, std::min(win, rate_ * (.4 - .37 * s.stuck)));
        if (win > L) win = L;
        double h;
        if (neutral) { winStart_ = 0; phase_ = pos_ + 1.0; h = pos_; headWin_ = win; }
        else
        {
            if (!headLive_ || win != headWin_)
            {
                headWin_ = win;
                winStart_ = std::floor(double(pos_) / win) * win;
                phase_ = double(pos_) - winStart_;
                if (s.reverse) phase_ = win - 1 - phase_;
            }
            h = winStart_ + (s.reverse ? win - 1 - phase_ : phase_);
            h = std::fmod(h, double(L));
            if (h < 0) h += L;
        }
        double phys = 0;
        if (heard)
        {
            const uint32_t i = std::min(uint32_t(h), L - 1);
            phys = double(at(v, i)) + (h - double(i));
        }
        fx_.run(*this, heard, phys, neutral ? 1.0 : (s.reverse ? -ratio_ : ratio_), out);
        headLive_ = true;
        if (!neutral)
        {
            phase_ += ratio_;
            while (phase_ >= win)
            {
                phase_ -= win;
                winStart_ = std::fmod(winStart_ + double(s.drift) * win, double(L));
                if (winStart_ < 0) winStart_ += L;
            }
        }
    }
    void gapsSample(const Settings& s, float& l, float& r)      // a hole at each of the eight knots of the loop
    {
        const uint32_t L = cur_->len;
        float t = 1.f;
        if (s.gaps > 0 && L >= 8) { const uint32_t e = pos_ % (L / 8); if (e < uint32_t(s.gaps * float(rate_) * .09f)) t = 0.f; }
        gGap_ += (t - gGap_) * coef(160.f);
        if (t == 1.f && gGap_ > .9999f) gGap_ = 1.f;
        l *= gGap_; r *= gGap_;
    }
    void wear(const Settings& s, float& l, float& r)
    {
        if (s.drag > 0)
        {
            if (--holdLeft_ <= 0) { holdLeft_ = 1 + int(s.drag * 14.f * (.6f + .4f * rnd())); hold_[0] = l; hold_[1] = r; }
            l = hold_[0]; r = hold_[1];
        }
        if (s.fray > 0)
        {
            const float q = std::pow(2.f, 11.f - 8.f * s.fray);
            l = std::floor(l * q + .5f) / q; r = std::floor(r * q + .5f) / q;
        }
    }

    double rate_ = 44100, bpm_ = 120, beat0_ = 0, ratio_ = 1, phase_ = 0, winStart_ = 0, headWin_ = 0;
    long long n_ = 0;
    uint32_t cap_ = 0, mask_ = 0, head_ = 0, free_ = 0, pos_ = 0, at_ = 0, taken_ = 0, postLeft_ = 0, postPos_ = 0, autoLeft_ = 0, slipOff_ = 0,
             anchor_ = 0, seed_ = 12345;
    uint64_t written_ = 0, anchorWritten_ = 0;
    int fade_ = 441, preLen_ = 457, preAt_ = 0, levels_ = 0, base_ = 0, run_ = None, want_ = None, glideLeft_ = 0, holdLeft_ = 0;
    int shuf_[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    int mirror_ = 128, session_ = -1;
    bool fresh_ = false;
    uint32_t lastSrc_ = 0;
    float gDecay_ = -1, gFeed_ = 0, hpMix_ = 0, lpMix_ = 0, hpA_ = 0, lpA_ = 1;
    bool mute_ = false, wantMute_ = false, restart_ = false, doUndo_ = false, doClear_ = false, doKeep_ = false, lost_ = false,
         full_ = false, scrolled_ = false, scrollHold_ = false, headLive_ = false;
    float pitch_ = 0, pitchTo_ = 0, glideStep_ = 0, ratioFor_ = 1e9f, gDry_ = -1, gLoop_ = 0, gMix_ = 0, gOut_ = 1, gOn_ = 1, gGap_ = 1;
    float hp_[2] = {0, 0}, lp1_[2] = {0, 0}, lp2_[2] = {0, 0}, hold_[2] = {0, 0};
    std::vector<int16_t> mem_;
    std::vector<uint32_t> mark_;
    std::vector<float> win_, sinc_, pre_;
    std::vector<List> lists_;
    List* cur_ = nullptr;
    List* build_ = nullptr;
    List* view_ = nullptr;
    const List* postFrom_ = nullptr;
    mutable const List* hintList_ = nullptr;
    mutable int hint_ = 0;
    mutable uint32_t hintBase_ = 0;
    Reader dry_, fx_;
};

}  // namespace kn
