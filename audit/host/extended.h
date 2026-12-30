#pragma once

// Included after the test host and Fixture in probe.cpp. Never links to the product.
#include <fstream>
#include <filesystem>

namespace checks
{
using namespace std::filesystem;

void require(bool ok, const string& message)
{
    if (!ok) throw runtime_error(message);
}

void process(Fixture& t, int size)
{
    t.buf.setSize(2, size, false, false, true);
    t.buf.clear();
}

void runBlock(Fixture& t)
{
    t.fx->processBlock(t.buf, t.midi);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < t.buf.getNumSamples(); ++i)
            require(isfinite(t.buf.getSample(ch, i)), "non-finite sample");
}

void setScene(Fixture& t, int scene)
{
    if (scene == 0) t.band(0, 1000, 6, 1);
    if (scene == 1) t.band(1, 1000, 0, .707, 0); // Legacy 6 dB/oct
    if (scene == 2) {
        t.os(2);
        t.band(0, 16000, 12, 1);
    }
    if (scene == 3) {
        t.band(0, 1000, 6, .707);
        t.set("Saturation On", 1);
        t.set("Saturation Drive", .5);
        t.set("Saturation Pre-EQ", 1);
    }
}

void loadOriginal(Fixture& t, int scene)
{
    const auto name = "tests/reference/v1-scene-" + to_string(scene) + ".bin";
    ifstream in(name, ios::binary);
    require(in.good(), "missing " + name);
    const string state((istreambuf_iterator<char>(in)), {});
    require(!state.empty(), "empty state");
    t.fx->setStateInformation(state.data(), static_cast<int>(state.size()));
}

void recall(Host& host, int scene)
{
    Fixture t(host);
    loadOriginal(t, scene);
    const double hz[] = {1000, 250, 10000, 1000};
    const double gain[] = {6, -36.4379654, 5.9648675, 1.0211071};
    const double peak = scene == 3 ? .5 : .1;
    double energy = 0;
    for (int b = 0; b < 40; ++b) {
        process(t, t.block);
        for (int i = 0; i < t.block; ++i)
            t.buf.setSample(0, i, float(peak * sin(tau * hz[scene] * (b*t.block+i) / t.sr)));
        runBlock(t);
        if (b >= 20)
            for (int i = 0; i < t.block; ++i) {
                const double y = t.buf.getSample(0, i);
                energy += y*y;
            }
    }
    const double db = 10*log10(2*energy / (20*t.block*peak*peak));
    require(abs(db - gain[scene]) < .02, "old state changed sound: " + to_string(db));
}

void variableBlocks(Host& host, int rate, int order)
{
    Fixture t(host, rate, 1024);
    t.os(order);
    // Compare identical stereo waveforms of opposite sign. Then test one silent side.
    int n = 0;
    for (int step = 0; step < 3; ++step) {
        for (int size : {1, 2, 7, 16, 31, 64, 127, 256, 511, 1024, 3, 257}) {
            process(t, size);
            for (int i = 0; i < size; ++i, ++n) {
                float x = float(.2 * sin(tau * 997 * n / rate));
                t.buf.setSample(0, i, x);
                t.buf.setSample(1, i, -x);
            }
            runBlock(t);
            for (int i = 0; i < size; ++i) {
                const float y = t.buf.getSample(0, i);
                require(abs(y + t.buf.getSample(1, i)) < 2e-6, "channel mismatch");
                if (order == 0)
                    require(abs(y - .2*sin(tau*997*(n-size+i)/rate)) < 2e-6, "flat mismatch");
            }
        }
        require(t.buf.getMagnitude(0, 0, 257) > .15f, "unexpected silence");
    }
    for (int b = 0; b < 5; ++b) {
        process(t, 1024);
        t.buf.setSample(0, 0, .2f);
        runBlock(t);
    }
    require(t.buf.getMagnitude(0, 0, 1024) > .01f, "missing impulse");
    require(t.buf.getMagnitude(1, 0, 1024) < 1e-6f, "crosstalk");
}

void automate(Host& host, int rate, int type)
{
    Fixture t(host, rate, 257);
    double maxPeak = 0;
    for (int b = 0; b < 120; ++b) {
        const double f = 80 * pow(160., (b % 40) / 39.);
        const double q = .25 + .7 * (b % 10) / 9.;
        t.band(type, f, 6*sin(.1*b), q, (b/15)%8);
        process(t, 257);
        for (int i = 0; i < 257; ++i)
            t.buf.setSample(0, i, float(.02*sin(tau*880*(257*b+i)/rate)));
        runBlock(t);
        maxPeak = max(maxPeak, double(t.buf.getMagnitude(0, 0, 257)));
        require(t.buf.getMagnitude(1, 0, 257) < 1e-6f, "leak to silent channel");
    }
    require(maxPeak > .0001 && maxPeak < 1., "unexpected peak " + to_string(maxPeak));
}

void bandGain(Host& host, int k)
{
    Fixture t(host);
    t.set("Band 12 On", 0);
    t.band(0, 1000, -6, .707, 1, k);
    t.set("Output Gain", .5625f); // +3 dB
    for (int b = 0; b < 32; ++b) {
        process(t, t.block);
        for (int i = 0; i < t.block; ++i)
            t.buf.setSample(1, i, float(.1*sin(tau*1000*i/t.sr)));
        runBlock(t);
    }
    const double db = 20*log10(t.buf.getMagnitude(1, 0, t.block) / .1);
    require(abs(db + 3) < .01, "wrong combined gain");
    require(t.buf.getMagnitude(0, 0, t.block) < 1e-6f, "leak to left");
}

void switchModes(Host& host, int rate)
{
    Fixture t(host, rate, 128);
    for (int k = 1; k <= 24; ++k)
        t.band(0, 30*pow(1.3, k-1), (k%2 ? 1 : -1), 1, 1, k);
    for (int order : {0, 4, 2, 1, 3, 0}) {
        t.os(order);
        t.set("Saturation On", 1);
        for (int b = 0; b < 48; ++b) {
            t.set("Saturation Pre-EQ", float(b%2));
            t.set("Saturation Character", float(b)/47);
            t.set("Saturation Drive", 1.f-float(b)/47);
            t.set("Saturation Mix", float(b)/47);
            process(t, t.block);
            for (int i = 0; i < t.block; ++i)
                t.buf.setSample(0, i, float(.1*sin(tau*880*(b*t.block+i)/rate)));
            runBlock(t);
            require(t.buf.getMagnitude(0, 0, t.block) < .6f, "level spike");
        }
        require(t.buf.getMagnitude(0, 0, t.block) > .001f, "signal lost");
    }
}
} // namespace checks

// Only used once on the verified original, in an empty staging directory.
int captureStates(Host& host)
{
    for (int i = 0; i < 4; ++i) {
        Fixture t(host);
        checks::setScene(t, i);
        checks::process(t, t.block);
        checks::runBlock(t);
        MemoryBlock state;
        t.fx->getStateInformation(state);
        const auto name = "v1-scene-" + to_string(i) + ".bin";
        checks::require(!std::filesystem::exists(name), "refusing to overwrite state");
        ofstream out(name, ios::binary);
        out.write(static_cast<const char*>(state.getData()), state.getSize());
        out.close();
        checks::require(out.good(), "state write failed");
    }
    return 0;
}

int runExtended(Host& host)
{
    int failures = 0;
    auto test = [&](const string& name, auto run) {
        try {
            run();
            cout << "PASS " << name << endl;
        } catch (const exception& e) {
            ++failures;
            cout << "FAIL " << name << " " << e.what() << endl;
        }
    };
    for (int scene = 0; scene < 4; ++scene)
        test("recall-v1-" + to_string(scene), [&]{ checks::recall(host, scene); });
    for (int k = 1; k <= 24; ++k)
        test("band-" + to_string(k), [&]{ checks::bandGain(host, k); });
    for (int sr : {44100, 48000, 96000, 192000}) {
        const string prefix = to_string(sr) + "-";
        for (int os = 0; os <= 4; ++os)
            test(prefix+"blocks-"+to_string(1<<os)+"x", [&]{ checks::variableBlocks(host, sr, os); });
        for (int type = 0; type < 8; ++type)
            test(prefix+"automation-"+to_string(type), [&]{ checks::automate(host, sr, type); });
        test(prefix+"switch-modes", [&]{ checks::switchModes(host, sr); });
    }
    return failures == 0 ? 0 : 1;
}
