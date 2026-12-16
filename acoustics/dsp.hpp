#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

namespace acoustics {

struct Settings {
    bool restore=false, clarity=false, depth=false, balance=false, eq=false, replay=false;
    float frequency=1000, q=1, gain=0, replayDb=0;
};

class Processor {
    enum class Kind { high, band, peak };
    struct Filter {
        double b0=1, b1=0, b2=0, a1=0, a2=0;
        double z1[2]{}, z2[2]{};

        void setup(Kind kind, double rate, double hz, double q, double db=0) {
            const double w = 2 * std::numbers::pi * std::min(hz/rate, .46);
            const double c = std::cos(w), alpha = std::sin(w)/(2*q);
            const double A = std::pow(10., db/40);
            const double scale = 1/(1+alpha/A);
            a1 = -2*c*scale;
            a2 = (1-alpha/A)*scale;
            switch (kind) {
            case Kind::peak:
                b0 = (1+alpha*A)*scale;
                b1 = a1;
                b2 = (1-alpha*A)*scale;
                break;
            case Kind::band:
                b0 = alpha*scale;
                b1 = 0;
                b2 = -b0;
                break;
            case Kind::high:
                b0 = b2 = (1+c)*.5*scale;
                b1 = -2*b0;
                break;
            }
        }
        double run(int ch, double x) {
            const double y = b0*x + z1[ch];
            z1[ch] = b1*x - a1*y + z2[ch];
            z2[ch] = b2*x - a2*y;
            return y;
        }
    };

    Settings s;
    Filter bass, presence, equalizer, source[2], detector[4], synthesis[4];
    double replayGain, fast, slow, slew;
    double level=0, trim=1, midPower=0, airPower=0, instant=0, mix=0;
    int hold=0, guard;

    static double unit(double x) { return std::clamp(x, 0., 1.); }
    static double cascade(Filter (&stages)[4], int ch, double x) {
        for (auto& f : stages) x = f.run(ch,x);
        return x;
    }

    void extend(double (&v)[2], double power) {
        // Compare existing upper treble to the band supplying new harmonics.
        // Both ears share the gate to preserve the stereo image.
        double mid[2], mp=0, hp=0;
        for (int ch=0; ch<2; ++ch) {
            mid[ch] = source[1].run(ch,source[0].run(ch,v[ch]));
            const double h = cascade(detector,ch,v[ch]);
            mp += mid[ch]*mid[ch];
            hp += h*h;
        }
        instant += fast*(power-instant);
        midPower += slow*(mp-midPower);
        airPower += slow*(hp-airPower);
        if (instant > 4*level + 1e-10 || instant < 1e-10 || hp > .04*midPower)
            hold = guard;
        if (hold>0) --hold;
        const double target = hold ? 0 : unit(1-airPower/(.001*midPower+1e-18))
                                          * unit((midPower-1e-9)*1e7);
        mix += (target<mix ? fast : slow)*(target-mix);
        for (int ch=0; ch<2; ++ch) {
            // Bounded odd waveshaping followed by steep high-pass filtering.
            const double x = mid[ch], x2 = x*x;
            const double harmonic = x*x2/(x2+midPower+1e-10);
            const double air = cascade(synthesis,ch,harmonic);
            if (!hold) v[ch] += .28*mix*air;
        }
    }

public:
    Processor(int processingRate, Settings settings) : s(settings) {
        const double rate = std::max(8000,processingRate);
        s.restore = s.restore && rate>=44100;
        fast = -std::expm1(-1/(rate*.002));
        slow = -std::expm1(-1/(rate*.045));
        slew = -std::expm1(-1/(rate*.65));
        guard = int(rate*.06);
        replayGain = s.replay ? std::pow(10.,std::clamp(s.replayDb,-60.f,30.f)/20.) : 1;
        equalizer.setup(Kind::peak,rate,std::max(10.f,s.frequency),
                        std::clamp(s.q,.1f,20.f),std::clamp(s.gain,-24.f,24.f));
        bass.setup(Kind::peak,rate,75,.55,4.5);
        presence.setup(Kind::peak,rate,3600,.7,2.2);
        for (auto& f : source) f.setup(Kind::band,rate,6300,1.6);
        for (int i=0; i<4; ++i) {
            // Eighth-order Butterworth section Qs, low Q first.
            const double q = .5/std::cos((2*i+1)*std::numbers::pi/16);
            detector[i].setup(Kind::high,rate,15500,q);
            synthesis[i].setup(Kind::high,rate,15500,q);
        }
    }

    void process(float* interleavedStereo, int frames) {
        if (!(s.restore || s.clarity || s.depth || s.balance || s.eq || s.replay)) return;
        for (int i=0; i<frames; ++i, interleavedStereo+=2) {
            double v[2]{interleavedStereo[0],interleavedStereo[1]};
            if (s.restore || s.balance) {
                const double power = .5*(v[0]*v[0]+v[1]*v[1]);
                level += slow*(power-level);
                if (s.restore) extend(v,power);
                if (s.balance) {
                    // Slow, partial correction toward -18 dB RMS, frozen in pauses.
                    if (level>1e-7) {
                        const double target = std::clamp(std::sqrt(std::sqrt(.01585/level)),.63,1.58);
                        trim += slew*(target-trim);
                    }
                }
            }
            for (int ch=0; ch<2; ++ch) {
                double& x = v[ch];
                if (s.clarity) x = presence.run(ch,x);
                if (s.depth) x = bass.run(ch,x);
                if (s.eq) x = equalizer.run(ch,x);
                x *= trim*replayGain;
            }
            double scale = 1;
            if (s.depth) {
                const double peak = std::max(std::abs(v[0]),std::abs(v[1]));
                if (peak>.9) scale = (1-.1/(1+10*(peak-.9)))/peak;
            }
            for (int ch=0; ch<2; ++ch) interleavedStereo[ch] = float(scale*v[ch]);
        }
    }
};

} // namespace acoustics
