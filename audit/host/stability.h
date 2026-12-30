#pragma once

namespace checks
{
// Run the actual Release module, including smoothing, resampling and the first block.
// Exercise both sides of the old square-root boundary at several frequencies.
inline void shelfSweep(Host& host, int rate, int order, int type)
{
    Fixture t(host, rate, 257);
    t.os(order);
    int n = 0;
    double peak = 0;
    auto pump = [&](int blocks) {
        while (blocks-- > 0) {
            process(t, t.block);
            for (int i = 0; i < t.block; ++i, ++n) {
                t.buf.setSample(0, i, float(.01 * sin(tau * 997 * n / rate)));
                t.buf.setSample(1, i, float(.01 * cos(tau * 251 * n / rate)));
            }
            runBlock(t);
            for (int ch = 0; ch < 2; ++ch)
                peak = max(peak, double(t.buf.getMagnitude(ch, 0, t.block)));
        }
    };
    for (double sign : {1., -1.}) {
        for (double hz : {20., 1000., 20000.}) {
            const double gain = sign * (type == 7 ? 24 : 12);
            const double a = pow(10., 12./40);
            const double edge = (a + 1/a) / (a + 1/a - 2);
            t.band(type, hz, gain, .707);
            pump(rate / (40*t.block) + 1);
            for (int i = -10; i <= 10; ++i) {
                t.band(type, hz, gain, edge * (1 + .005*i));
                pump(2);
            }
            t.band(type, hz, 30*sign, 40);
            pump(rate / (40*t.block) + 1);
            t.band(type, hz, 0, .025);
            pump(rate / (40*t.block) + 1);
        }
    }
    require(peak > .001 && peak < 10, "unexpected sweep peak: " + to_string(peak));
    // Check recovery against a flat instance with identical resampling phase.
    Fixture flat(host, rate, t.block);
    flat.os(order);
    t.set("Band 12 On", 0);
    for (int b = 0; b < 12; ++b) {
        process(flat, t.block);
        for (int i = 0; i < t.block; ++i)
            flat.buf.setSample(0, i, float(.01 * sin(tau * 997 * (n+i) / rate)));
        pump(1);
        runBlock(flat);
    }
    for (int i = 0; i < t.block; ++i)
        require(abs(flat.buf.getSample(0,i) - t.buf.getSample(0,i)) < 1e-6f,
                "failed to recover after bypass");
}

inline void shelves(Host& host)
{
    for (int rate : {44100, 48000, 96000, 192000})
        for (int order = 0; order <= 4; ++order)
            for (int type : {3, 4, 7}) {
                shelfSweep(host, rate, order, type);
                cout << "PASS shelf " << rate << " " << (1<<order) << "x type=" << type << endl;
            }
}

// Compare a reused instance against an independent instance with the same saved state.
// Odd block lengths also expose any stale coefficient-update phase on reprepare.
inline void recallBands(Host& host, int rate, int order, int block)
{
    Fixture reused(host, rate, block);
    for (int k = 1; k <= 24; ++k)
        reused.band(0, 1000, .5, 1, 1, k);
    process(reused, block);
    runBlock(reused);
    for (int mode : {0, 1, 2, 3}) {
        Fixture saved(host, rate, block);
        saved.os(order);
        for (int k = 1; k <= 24; ++k) {
            saved.band(0, 1000, .5, 1, 1, k);
            const bool enabled = mode == 3 || (mode != 0 && k % 2 == mode - 1);
            saved.set("Band " + String(k) + " On", enabled ? 1.f : 0.f);
        }
        process(saved, block);
        runBlock(saved);
        MemoryBlock state;
        saved.fx->getStateInformation(state);
        Fixture fresh(host, rate, block);
        for (Fixture* instance : {&reused, &fresh}) {
            instance->fx->releaseResources();
            instance->fx->setStateInformation(state.getData(), int(state.getSize()));
            instance->prepare();
        }
        // Allow 40 ms of settling before measuring 20 full periods.
        // Keep the block count odd to vary the starting phase on reuse.
        const int window = rate / 50;
        const int blocks = ((3*window + block - 1) / block) | 1;
        double error = 0, power = 0;
        for (int b = 0; b < blocks; ++b) {
            for (Fixture* instance : {&reused, &fresh}) {
                process(*instance, block);
                for (int i = 0; i < block; ++i)
                    instance->buf.setSample(0, i, float(.1*sin(tau*1000*(b*block+i)/rate)));
                runBlock(*instance);
            }
            for (int i = 0; i < block; ++i) {
                const double y = reused.buf.getSample(0, i);
                error = max(error, abs(y - fresh.buf.getSample(0, i)));
                if (b*block + i >= blocks*block - window) power += y*y;
            }
        }
        require(error < .000001, "recall mismatch, mode=" + to_string(mode)
                + ", max difference=" + to_string(error));
        const double target = mode == 0 ? 0 : (mode == 3 ? 12 : 6);
        const double measured = 10*log10(2*power/(window*.01));
        require(abs(measured - target) < .01, "wrong recalled gain: " + to_string(measured)
                + ", expected " + to_string(target) + ", sr=" + to_string(rate)
                + " block=" + to_string(block) + " order=" + to_string(order));
    }
}

inline void recallMatrix(Host& host)
{
    for (int rate : {44100, 48000, 96000, 192000})
        for (int order = 0; order <= 4; ++order)
            for (int block : {257, 1024}) {
                recallBands(host, rate, order, block);
                cout << "PASS recall " << rate << " " << (1<<order) << "x " << block << endl;
            }
}

// Render valid v1 settings with phase and transients intact for a sample-wise null test.
// Each binary is loaded by a separate process to avoid collisions between identical CIDs.
inline void renderLegacy(Host& host, const char* path)
{
    ofstream out(path, ios::binary);
    for (int rate : {44100, 48000, 96000, 192000})
        for (int order = 0; order <= 4; ++order)
            for (int scene = 0; scene < 10; ++scene) {
                Fixture t(host, rate, 257);
                // Exercise unmarked v1 state and its resave via os() in both binaries.
                if (scene >= 4) loadOriginal(t, 0);
                t.os(order);
                if (scene == 4) {
                    t.band(0, 900, 3, 1.5, 1, 3);
                    t.band(1, 65, 0, .707, 0, 4);
                    t.set("Saturation On", 1);
                    t.set("Saturation Drive", .4f);
                    t.set("Saturation Character", .3f);
                    t.set("Saturation Mix", .6f);
                }
                if (scene >= 5 && scene <= 8)
                    t.band(scene < 7 ? 1 : 2, 1000, 0, .707, scene % 2 ? 0 : 2);
                if (scene == 9) {
                    t.band(0, 300, 6, .9);
                    t.set("Saturation On", 1);
                    t.set("Saturation Drive", .75f);
                    t.set("Saturation Character", 1);
                    t.set("Saturation Pre-EQ", 1);
                }
                for (int b = 0; b < 48; ++b) {
                    if (scene < 3)
                        t.band(scene == 2 ? 7 : scene + 3, 600 + 40*b,
                               (scene == 1 ? -12 : 12), 4);
                    else if (scene == 3)
                        t.band(3, 130, 18, .707);
                    else if (scene == 4)
                        t.band(4, 10000, -4, 2);
                    else if (scene == 9 && b == 24)
                        t.set("Saturation Pre-EQ", 0);
                    process(t, t.block);
                    for (int i = 0; i < t.block; ++i) {
                        const int n = b*t.block + i;
                        t.buf.setSample(0, i, float(.08*sin(tau*1103*n/rate) + (n%499==0 ? .1 : 0)));
                        t.buf.setSample(1, i, float(.03*cos(tau*101*n/rate) + .04*sin(tau*14983*n/rate)));
                    }
                    runBlock(t);
                    for (int ch = 0; ch < 2; ++ch)
                        out.write(reinterpret_cast<const char*>(t.buf.getReadPointer(ch)),
                                  t.block * sizeof(float));
                }
            }
    out.close();
    require(out.good(), "could not write test render");
    cout << "Rendered 200 scenes" << endl;
}
// End-to-end VST3 with a resaved modern state. Check both channels independently
// using whole periods after a second of settling, including a partial final block.
inline void dcMatrix(Host& host)
{
    for (int sr : {44100, 48000, 96000, 192000})
    for (int os = 0; os <= 4; ++os)
    for (int pre : {0, 1}) {
        Fixture t(host, sr, 1024);
        t.set("Saturation On", 1);
        t.set("Saturation Drive", .5f);
        t.set("Saturation Character", pre ? .35f : 1.f);
        t.set("Saturation Pre-EQ", float(pre));
        t.set("Saturation Mix", pre ? .5f : 1.f);
        t.band(0, 1000, 3, 1);
        t.os(os);
        double mean[2]{}, energy[2]{};
        const int window = sr/5;
        for (int n = 0; n < sr+window; n += t.block) {
            const int size = min(t.block, sr+window-n);
            process(t, size);
            for (int i = 0; i < size; ++i) {
                t.buf.setSample(0, i, float(.5*sin(tau*1000*(n+i)/sr)));
                t.buf.setSample(1, i, float(.25*sin(tau*20*(n+i)/sr)));
            }
            runBlock(t);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = max(0, sr-n); i < size; ++i) {
                    const double y = t.buf.getSample(ch, i);
                    mean[ch] += y/window;
                    energy[ch] += y*y/window;
                }
        }
        for (int ch = 0; ch < 2; ++ch) {
            require(abs(mean[ch]) < .000001, "residual DC: " + to_string(mean[ch]));
            require(energy[ch] > .005 && energy[ch] < .25, "incorrect SAT energy");
        }
        cout << "PASS dc " << sr << " " << (1<<os) << "x " << (pre ? "PRE " : "POST ")
             << setprecision(11) << mean[0] << " " << mean[1] << endl;
    }
}
} // namespace checks
