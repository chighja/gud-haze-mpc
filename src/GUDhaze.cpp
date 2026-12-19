// GUDhaze - BIG1990 modulation multi-effect for the Akai MPC.
// Chain: Phaser -> Flanger -> Chorus / Ensemble -> Vibrato -> Tremolo -> Output.
//   Chorus   : BBD chorus with modes I / II / I+II and a toggle-able 3-phase Ensemble voicing
//   Vibrato  : Boss VB-2W style (Rate, Depth, Rise Time, Level, Standard / Waza voicing)
//   Phaser   : EHX Small Stone style (4 stage, Color feedback switch; 6 and 8 stage options)
//   Flanger  : through-zero-ish jet flanger with bipolar feedback
//   Tremolo  : sine / triangle / square / opto, stereo phase (auto-pan), tempo sync
// SPDX-License-Identifier: MIT
#include "mpc_plugin.h"
#include "dsp/tempo.h"
#include "gud_common.h"

using namespace gud;
using namespace mpc::dsp;

class GUDhaze : public mpc::Plugin
{
public:
    enum Params
    {
        kChOn, kChType, kChRate, kChDepth, kChMix, kChGrit, kEns, kEnsSpeed, kEnsDepth,
        kVbOn, kVbRate, kVbDepth, kVbRise, kVbMode, kVbLevel,
        kPhOn, kPhRate, kPhDepth, kPhColor, kPhStages, kPhMix,
        kFlOn, kFlRate, kFlDepth, kFlManual, kFlFb, kFlMix, kFlShape,
        kTrOn, kTrRate, kTrDepth, kTrShape, kTrPhase, kTrSync, kTrDiv,
        kOut,
        kNumParams
    };

    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo i;
        i.name = "GUDhaze";
        i.vendor = "BIG1990";
        i.uniqueId = MPC_FOURCC('B', 'G', 'h', 'z');   // == "uid" in plugin.json
        i.version = 1000;
        i.isInstrument = false;
        i.numInputs = 2;
        i.numOutputs = 2;
        i.tailSamples = 88200;
        return i;
    }

    GUDhaze() : mpc::Plugin(makeInfo())
    {
        using namespace mpc;
        // CHORUS
        addParam(boolParam  ("chon",   "Chorus On",    true));
        addParam(choiceParam("chtype", "Chorus Type",  {"I", "II", "I+II"}, 0));
        addParam(floatParam ("chrate", "Chorus Rate",  0.0f, 100.0f, 50.0f, "%", 0));
        addParam(floatParam ("chdep",  "Chorus Depth", 0.0f, 100.0f, 50.0f, "%", 0));
        addParam(floatParam ("chmix",  "Chorus Mix",   0.0f, 100.0f, 50.0f, "%", 0));
        addParam(floatParam ("chgrit", "BBD Grit",     0.0f, 100.0f, 30.0f, "%", 0));
        addParam(boolParam  ("ens",    "Ensemble",     false));
        addParam(floatParam ("ensspd", "Ens Speed",    0.0f, 100.0f, 50.0f, "%", 0));
        addParam(floatParam ("ensdep", "Ens Depth",    0.0f, 100.0f, 50.0f, "%", 0));
        // VIBRATO (VB-2W)
        addParam(boolParam  ("vbon",   "Vibrato On",   false));
        addParam(logParam   ("vbrate", "Vib Rate",     0.5f, 12.0f, 5.5f, "Hz", 2));
        addParam(floatParam ("vbdep",  "Vib Depth",    0.0f, 100.0f, 50.0f, "%", 0));
        addParam(logParam   ("vbrise", "Rise Time",    5.0f, 3000.0f, 350.0f, "ms", 0));
        addParam(choiceParam("vbmode", "Vib Mode",     {"Standard", "Waza"}, 0));
        addParam(floatParam ("vblvl",  "Vib Level",    -12.0f, 12.0f, 0.0f, "dB", 1));
        // PHASER (Small Stone)
        addParam(boolParam  ("phon",   "Phaser On",    false));
        addParam(logParam   ("phrate", "Phase Rate",   0.05f, 10.0f, 0.4f, "Hz", 2));
        addParam(floatParam ("phdep",  "Phase Depth",  0.0f, 100.0f, 70.0f, "%", 0));
        addParam(boolParam  ("phcol",  "Phase Color",  true));
        addParam(choiceParam("phstg",  "Phase Stages", {"4", "6", "8"}, 0));
        addParam(floatParam ("phmix",  "Phase Mix",    0.0f, 100.0f, 50.0f, "%", 0));
        // FLANGER
        addParam(boolParam  ("flon",   "Flanger On",   false));
        addParam(logParam   ("flrate", "Flange Rate",  0.05f, 10.0f, 0.25f, "Hz", 2));
        addParam(floatParam ("fldep",  "Flange Depth", 0.0f, 100.0f, 70.0f, "%", 0));
        addParam(floatParam ("flman",  "Flange Manual",0.0f, 100.0f, 40.0f, "%", 0));
        addParam(floatParam ("flfb",   "Flange FB",   -100.0f, 100.0f, 45.0f, "%", 0));
        addParam(floatParam ("flmix",  "Flange Mix",   0.0f, 100.0f, 50.0f, "%", 0));
        addParam(choiceParam("flshp",  "Flange Shape", {"Sine", "Triangle"}, 0));
        // TREMOLO
        addParam(boolParam  ("tron",   "Tremolo On",   false));
        addParam(logParam   ("trrate", "Trem Rate",    0.1f, 20.0f, 4.0f, "Hz", 2));
        addParam(floatParam ("trdep",  "Trem Depth",   0.0f, 100.0f, 60.0f, "%", 0));
        addParam(choiceParam("trshp",  "Trem Shape",   {"Sine", "Tri", "Square", "Opto"}, 0));
        addParam(floatParam ("trpha",  "Trem Stereo",  0.0f, 100.0f, 0.0f, "%", 0));
        addParam(boolParam  ("trsync", "Trem Sync",    false));
        addParam(choiceParam("trdiv",  "Trem Div",     divisionNames(), kDivisionEighth));
        // OUTPUT
        addParam(floatParam ("out",    "Output",       -24.0f, 12.0f, 0.0f, "dB", 1));
        if (numParams() != kNumParams) mpc::log("GUDhaze: parameter count mismatch");

        auto program = [this](const char* name, std::initializer_list<std::pair<int, float>> o)
        {
            std::vector<float> v((size_t)numParams());
            for (int i = 0; i < numParams(); ++i) v[(size_t)i] = param(i).def;
            for (const auto& p : o) v[(size_t)p.first] = p.second;
            addProgram(name, std::move(v));
        };
        program("Chorus I",          {{kChType, 0}});
        program("Chorus II",        {{kChType, 1}});
        program("Chorus I+II",      {{kChType, 2}, {kChMix, 55}});
        program("String Ensemble", {{kEns, 1}, {kChMix, 60}, {kChGrit, 35}});
        program("Waza Vibrato",    {{kChOn, 0}, {kVbOn, 1}, {kVbMode, 1}, {kVbDepth, 60}, {kVbRise, 500}});
        program("Rise Vibrato",    {{kChOn, 0}, {kVbOn, 1}, {kVbDepth, 70}, {kVbRate, 4.5f}, {kVbRise, 1200}});
        program("Small Stone",     {{kChOn, 0}, {kPhOn, 1}, {kPhRate, 0.45f}, {kPhColor, 1}});
        program("Slow Phase 8",    {{kChOn, 0}, {kPhOn, 1}, {kPhStages, 2}, {kPhRate, 0.12f}, {kPhDepth, 90}, {kPhColor, 1}});
        program("Jet Flanger",     {{kChOn, 0}, {kFlOn, 1}, {kFlRate, 0.15f}, {kFlDepth, 85}, {kFlFb, 70}, {kFlManual, 35}});
        program("Through Zero",    {{kChOn, 0}, {kFlOn, 1}, {kFlRate, 0.3f}, {kFlFb, -65}, {kFlManual, 20}});
        program("Opto Tremolo",    {{kChOn, 0}, {kTrOn, 1}, {kTrShape, 3}, {kTrRate, 4.5f}, {kTrDepth, 55}});
        program("Auto Pan",        {{kChOn, 0}, {kTrOn, 1}, {kTrShape, 1}, {kTrPhase, 100}, {kTrRate, 1.2f}, {kTrDepth, 90}});
        program("Lush Everything", {{kChOn, 1}, {kEns, 1}, {kChMix, 45}, {kPhOn, 1}, {kPhMix, 35}, {kPhRate, 0.2f}, {kTrOn, 1}, {kTrDepth, 20}, {kTrRate, 0.6f}});
        program("Seasick",         {{kChOn, 0}, {kVbOn, 1}, {kVbRate, 1.1f}, {kVbDepth, 90}, {kVbRise, 5}, {kFlOn, 1}, {kFlRate, 0.08f}, {kFlMix, 35}});
    }

    void prepare(double sampleRate, int) override
    {
        sr_ = (float)sampleRate;
        chorus_.prepare(sr_); vib_.prepare(sr_); ph_.prepare(sr_); fl_.prepare(sr_); tr_.prepare(sr_);
        outG_.time(20.0f, sr_); outG_.snap(dbToGain(get(kOut)));
        reset();
    }
    void reset() override { chorus_.reset(); vib_.reset(); ph_.reset(); fl_.reset(); tr_.reset(); outG_.snap(dbToGain(get(kOut))); }

    // output level trim so this plugin sits level with the rest of the BIG1990 set (+3.8 dB)

    float levelTrim() const override { return 1.54882f; }

    void process(mpc::ProcessContext& ctx) override
    {
        const float* inL = ctx.inputs[0];
        const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : ctx.inputs[0];
        float* outL = ctx.outputs[0];
        float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : ctx.outputs[0];
        // block parameters
        ph_.block(*this); fl_.block(*this); chorus_.block(*this); vib_.block(*this);
        tr_.block(*this, ctx.transport.bpm);
        outG_.t = dbToGain(get(kOut));
        for (int i = 0; i < ctx.numFrames; ++i)
        {
            float l = inL[i], r = inR[i];
            ph_.run(l, r); fl_.run(l, r); chorus_.run(l, r); vib_.run(l, r); tr_.run(l, r);
            const float g = outG_.next();
            outL[i] = limit(sanitize(l * g));
            if (outR != outL) outR[i] = limit(sanitize(r * g));
        }
    }

private:
    float sr_ = 44100.0f;
    Sm outG_;
    // transparent below 0.9, a soft ceiling at 1.0 above
    static float limit(float x) { const float a = std::fabs(x); if (a <= 0.9f) return x; return (x < 0.0f ? -1.0f : 1.0f) * (0.9f + 0.1f * std::tanh((a - 0.9f) * 10.0f)); }

    // fade for module bypass: returns true while the module has anything to do
    struct Gate
    {
        Sm s; bool idle = true;
        void prepare(float sr) { s.time(12.0f, sr); s.snap(0.0f); idle = true; }
        // returns true when the module must reset (idle -> on)
        bool update(bool on) { s.t = on ? 1.0f : 0.0f; const bool wake = on && idle; if (on) idle = false; return wake; }
        bool active() { if (!idle && s.t == 0.0f && s.v < 0.0004f) { idle = true; s.v = 0.0f; } return !idle; }
    };

    // ---------------------------------------------------------------- CHORUS / ENSEMBLE
    struct Chorus
    {
        float sr = 44100.0f; Gate g; Delay d[2], en; float ph = 0.0f, ph1 = 0.0f, ph2 = 0.0f;
        LP1 pre[3], post[3][2]; Rng rng; Sm depth, mixS;
        int type = 0; float rateMul = 1.0f, depthMul = 1.0f, mix = 0.5f, grit = 0.3f, ensSpd = 1.0f, ensDep = 1.0f; bool ens = false, on = false;
        void prepare(float s) { sr = s; g.prepare(s); d[0].prepare((int)(0.02f * s)); d[1].prepare((int)(0.02f * s)); en.prepare((int)(0.03f * s)); depth.time(40.0f, s); mixS.time(15.0f, s); reset(); }
        void reset() { d[0].reset(); d[1].reset(); en.reset(); for (auto& f : pre) f.reset(); for (auto& a : post) for (auto& f : a) f.reset(); }
        void block(GUDhaze& p)
        {
            on = p.getBool(kChOn); type = p.getInt(kChType); ens = p.getBool(kEns);
            rateMul = std::pow(2.0f, (p.get(kChRate) - 50.0f) / 50.0f * 1.2f); depthMul = p.get(kChDepth) / 50.0f;
            mix = p.get(kChMix) * 0.01f; grit = p.get(kChGrit) * 0.01f;
            ensSpd = 0.5f + p.get(kEnsSpeed) * 0.015f; ensDep = p.get(kEnsDepth) / 50.0f;
            if (g.update(on)) { reset(); ph = 0.0f; }
            const float fc = lerpf(12500.0f, 5200.0f, grit);
            for (auto& f : pre) f.set(fc, sr);
            for (auto& a : post) for (auto& f : a) f.set(fc * 0.92f, sr);
            mixS.t = mix;
        }
        void run(float& l, float& r)
        {
            const float gv = g.s.next(); if (!g.active()) return;
            static const float hz[3] = {0.513f, 0.863f, 9.75f}, dms[3] = {1.45f, 1.75f, 0.38f};
            const float dryL = l, dryR = r; const float mx = mixS.next();
            float wl, wr; const float nz = rng.bi() * 0.0012f * grit * grit;
            if (!ens)
            {
                ph += hz[type] * rateMul / sr; if (ph >= 1.0f) ph -= 1.0f;
                depth.t = dms[type] * depthMul; const float dm = depth.next();
                const float tri0 = ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph;
                const float tri1 = -tri0;
                const float dl = (3.4f + tri0 * dm) * sr * 0.001f, dr = (3.4f + tri1 * dm) * sr * 0.001f;
                const float wL = d[0].read(dl), wR = d[1].read(dr);
                d[0].write(pre[0].run(l)); d[1].write(pre[1].run(r));
                wl = post[0][0].run(post[0][1].run(sat(wL * (1.0f + grit * 0.7f)) / (1.0f + grit * 0.7f))) + nz;
                wr = post[1][0].run(post[1][1].run(sat(wR * (1.0f + grit * 0.7f)) / (1.0f + grit * 0.7f))) - nz;
            }
            else
            {
                ph1 += 0.55f * ensSpd / sr; if (ph1 >= 1.0f) ph1 -= 1.0f;
                ph2 += 6.3f * ensSpd / sr; if (ph2 >= 1.0f) ph2 -= 1.0f;
                float t[3];
                for (int k = 0; k < 3; ++k)
                {
                    const float o = (float)k / 3.0f;
                    const float dd = (6.2f + 2.4f * ensDep * fastSin01(wrap01(ph1 + o)) + 0.32f * ensDep * fastSin01(wrap01(ph2 + o))) * sr * 0.001f;
                    t[k] = en.read(dd);
                }
                en.write(pre[2].run(0.5f * (l + r)));
                wl = (0.85f * t[0] + 0.55f * t[1] + 0.2f * t[2]) * 0.72f; wr = (0.2f * t[0] + 0.55f * t[1] + 0.85f * t[2]) * 0.72f;
                wl = post[0][0].run(post[0][1].run(sat(wl * (1.0f + grit * 0.6f)) / (1.0f + grit * 0.6f))) + nz;
                wr = post[1][0].run(post[1][1].run(sat(wr * (1.0f + grit * 0.6f)) / (1.0f + grit * 0.6f))) - nz;
            }
            const float mk = 1.0f + 1.2f * mx * (1.0f - mx);   // the 50/50 blend of two delayed copies loses ~3 dB
            const float yl = (dryL * (1.0f - mx) + wl * mx) * mk, yr = (dryR * (1.0f - mx) + wr * mx) * mk;
            l = dryL + (yl - dryL) * gv; r = dryR + (yr - dryR) * gv;
        }
    } chorus_;

    // ---------------------------------------------------------------- VIBRATO
    struct Vibrato
    {
        float sr = 44100.0f; Gate g; Delay d[2]; float ph = 0.0f, env = 0.0f, rise = 1.0f; bool quiet = true; int quietCnt = 0;
        LP1 tone[2][2]; Sm depth, lvl; float rate = 5.5f, riseInc = 0.01f; int mode = 0; bool on = false;
        void prepare(float s) { sr = s; g.prepare(s); d[0].prepare((int)(0.02f * s)); d[1].prepare((int)(0.02f * s)); depth.time(30.0f, s); lvl.time(20.0f, s); reset(); }
        void reset() { d[0].reset(); d[1].reset(); for (auto& a : tone) for (auto& f : a) f.reset(); env = 0.0f; rise = 1.0f; quiet = true; quietCnt = 0; ph = 0.0f; }
        void block(GUDhaze& p)
        {
            on = p.getBool(kVbOn); mode = p.getInt(kVbMode); rate = p.get(kVbRate);
            depth.t = 3.0f * std::pow(p.get(kVbDepth) * 0.01f, 1.6f); lvl.t = dbToGain(p.get(kVbLevel));
            riseInc = 1.0f / std::max(1.0f, p.get(kVbRise) * 0.001f * sr);
            if (g.update(on)) { reset(); }
            for (auto& a : tone) for (auto& f : a) f.set(6200.0f, sr);
        }
        void run(float& l, float& r)
        {
            const float gv = g.s.next(); if (!g.active()) return;
            const float dryL = l, dryR = r;
            // note-onset detector for the rise time: depth fades in after a pause in playing
            const float a = std::max(std::fabs(l), std::fabs(r));
            env += (a - env) * (a > env ? 0.02f : 0.0003f);
            if (env > 0.012f) { if (quiet) { quiet = false; rise = 0.0f; } quietCnt = 0; }
            else if (env < 0.003f && ++quietCnt > (int)(sr * 0.2f)) { quiet = true; }
            if (rise < 1.0f) rise = std::min(1.0f, rise + riseInc);
            ph += rate / sr; if (ph >= 1.0f) ph -= 1.0f;
            float m = fastSin01(ph);
            if (mode == 1) { const float t = ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph; m = 0.5f * (m + t); }   // Waza: softer, more triangular sweep
            const float dm = depth.next() * (quiet ? 1.0f : rise);
            const float dd = (4.2f + m * dm) * sr * 0.001f;
            float wl = d[0].read(dd), wr = d[1].read(dd);
            d[0].write(l); d[1].write(r);
            if (mode == 1) { wl = sat(tone[0][1].run(tone[0][0].run(wl)) * 1.35f) * 0.78f; wr = sat(tone[1][1].run(tone[1][0].run(wr)) * 1.35f) * 0.78f; }
            const float lv = lvl.next();
            l = dryL + (wl * lv - dryL) * gv; r = dryR + (wr * lv - dryR) * gv;
        }
    } vib_;

    // ---------------------------------------------------------------- PHASER
    struct Phaser
    {
        float sr = 44100.0f; Gate g; float z[2][8]; float fbs[2]; float ph = 0.0f; Sm depth, mixS, fbS;
        float rate = 0.4f; int stages = 4; bool on = false;
        void prepare(float s) { sr = s; g.prepare(s); depth.time(40.0f, s); mixS.time(20.0f, s); fbS.time(30.0f, s); reset(); }
        void reset() { std::memset(z, 0, sizeof(z)); fbs[0] = fbs[1] = 0.0f; ph = 0.0f; }
        void block(GUDhaze& p)
        {
            on = p.getBool(kPhOn); rate = p.get(kPhRate); stages = 4 + 2 * p.getInt(kPhStages);
            depth.t = p.get(kPhDepth) * 0.01f; mixS.t = p.get(kPhMix) * 0.01f; fbS.t = p.getBool(kPhColor) ? 0.62f : 0.0f;
            if (g.update(on)) reset();
        }
        void run(float& l, float& r)
        {
            const float gv = g.s.next(); if (!g.active()) return;
            ph += rate / sr; if (ph >= 1.0f) ph -= 1.0f;
            const float dp = depth.next(), mx = mixS.next(), fb = fbS.next();
            float io[2] = {l, r};
            for (int c = 0; c < 2; ++c)
            {
                const float p = wrap01(ph + 0.25f * (float)c);
                const float tri = p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
                const float m = 0.5f + 0.5f * tri * dp;
                const float fc = 110.0f * std::pow(3400.0f / 110.0f, m);
                const float tn = std::tan(gud::kPi * std::min(fc, sr * 0.4f) / sr);
                const float a = (tn - 1.0f) / (tn + 1.0f);
                float x = io[c] + sat(fbs[c] * 1.2f) * fb;
                for (int s = 0; s < stages; ++s) { const float y = a * x + z[c][s]; z[c][s] = flush(x - a * y); x = y; }
                fbs[c] = x;
                const float y = io[c] * (1.0f - mx) + x * mx;
                io[c] = io[c] + (y - io[c]) * gv;
            }
            l = io[0]; r = io[1];
        }
    } ph_;

    // ---------------------------------------------------------------- FLANGER
    struct Flanger
    {
        float sr = 44100.0f; Gate g; Delay d[2]; float fbs[2]; float ph = 0.0f; LP1 lp[2]; HP1 hp[2]; Sm manual, depth, fbS, mixS;
        float rate = 0.25f; int shape = 0; bool on = false;
        void prepare(float s) { sr = s; g.prepare(s); d[0].prepare((int)(0.02f * s)); d[1].prepare((int)(0.02f * s)); manual.time(60.0f, s); depth.time(40.0f, s); fbS.time(30.0f, s); mixS.time(20.0f, s); reset(); }
        void reset() { d[0].reset(); d[1].reset(); fbs[0] = fbs[1] = 0.0f; for (auto& f : lp) f.reset(); for (auto& f : hp) f.reset(); ph = 0.0f; }
        void block(GUDhaze& p)
        {
            on = p.getBool(kFlOn); rate = p.get(kFlRate); shape = p.getInt(kFlShape);
            manual.t = 0.25f + 7.0f * std::pow(p.get(kFlManual) * 0.01f, 1.6f); depth.t = p.get(kFlDepth) * 0.01f;
            fbS.t = p.get(kFlFb) * 0.0095f; mixS.t = p.get(kFlMix) * 0.01f;
            if (g.update(on)) reset();
            for (auto& f : lp) f.set(9000.0f, sr); for (auto& f : hp) f.set(70.0f, sr);
        }
        void run(float& l, float& r)
        {
            const float gv = g.s.next(); if (!g.active()) return;
            ph += rate / sr; if (ph >= 1.0f) ph -= 1.0f;
            const float base = manual.next(), dp = depth.next(), fb = fbS.next(), mx = mixS.next();
            float io[2] = {l, r};
            for (int c = 0; c < 2; ++c)
            {
                const float p = wrap01(ph + 0.25f * (float)c);
                const float m = shape == 0 ? fastSin01(p) : (p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p);
                const float dms = std::max(0.08f, base * (1.0f + 0.9f * dp * m));
                const float w = d[c].read(dms * sr * 0.001f);
                d[c].write(io[c] + fbs[c]);
                fbs[c] = flush(sat(hp[c].run(lp[c].run(w)) * fb * 1.1f) * 0.9f);
                const float y = io[c] * (1.0f - mx * 0.5f) + w * mx;   // wet always at full level: deep notches at 50 %
                const float y2 = io[c] + (io[c] * (1.0f - mx) + w * mx - io[c]) * 1.0f; (void)y;
                io[c] = io[c] + (y2 - io[c]) * gv;
            }
            l = io[0]; r = io[1];
        }
    } fl_;

    // ---------------------------------------------------------------- TREMOLO
    struct Tremolo
    {
        float sr = 44100.0f; Gate g; float ph = 0.0f; float sq[2]; Sm depth, phase; float rate = 4.0f; int shape = 0; bool on = false;
        void prepare(float s) { sr = s; g.prepare(s); depth.time(25.0f, s); phase.time(40.0f, s); reset(); }
        void reset() { sq[0] = sq[1] = 1.0f; ph = 0.0f; }
        void block(GUDhaze& p, double bpm)
        {
            on = p.getBool(kTrOn); shape = p.getInt(kTrShape);
            rate = p.getBool(kTrSync) ? beatsToHz(divisionBeats(p.getInt(kTrDiv)), bpm) : p.get(kTrRate);
            depth.t = p.get(kTrDepth) * 0.01f; phase.t = p.get(kTrPhase) * 0.01f * 0.5f;
            if (g.update(on)) reset();
        }
        void run(float& l, float& r)
        {
            const float gv = g.s.next(); if (!g.active()) return;
            ph += rate / sr; if (ph >= 1.0f) ph -= 1.0f;
            const float dp = depth.next(), po = phase.next();
            float io[2] = {l, r};
            for (int c = 0; c < 2; ++c)
            {
                const float p = wrap01(ph + po * (float)c);
                float u;   // 0..1, 1 = full level
                if (shape == 0) u = 0.5f + 0.5f * fastSin01(p);
                else if (shape == 1) u = p < 0.5f ? 2.0f * p : 2.0f - 2.0f * p;
                else if (shape == 2) { const float t = p < 0.5f ? 1.0f : 0.0f; sq[c] += (t - sq[c]) * 0.012f; u = sq[c]; }
                else { const float s = 0.5f + 0.5f * fastSin01(p); const float t = s * s * (3.0f - 2.0f * s); sq[c] += (t - sq[c]) * (t > sq[c] ? 0.0018f * 12.0f : 0.0007f * 12.0f); u = sq[c]; }
                const float gain = 1.0f - dp * (1.0f - u);
                io[c] = io[c] + (io[c] * gain - io[c]) * gv;
            }
            l = io[0]; r = io[1];
        }
    } tr_;
};

MPC_PLUGIN_ENTRY(GUDhaze)
