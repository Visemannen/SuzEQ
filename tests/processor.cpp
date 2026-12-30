#include <complex>
#include <iomanip>
#include "PluginProcessor.h"
#include "PresetManager.h"
#include "PluginEditor.h"
#include "ui/BandEditing.h"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <cmath>
#include <thread>

using Processor = SuzEQAudioProcessor;
using Buffer = juce::AudioBuffer<float>;

void require(bool ok, const char* message)
{
    if (!ok) throw std::runtime_error(message);
}

void set(Processor& p, const char* id, float value)
{
    auto* param = p.getAPVTS().getParameter(id);
    require(param != nullptr, "missing parameter");
    param->setValueNotifyingHost(param->convertTo0to1(value));
}

void setup(Processor& p, int order, int block)
{
    set(p, "b11_gain", 6);
    set(p, "b11_type", 3);
    set(p, "sat_on", 1);
    set(p, "sat_drive", 12);
    p.setOversamplingOrder(order);
    p.prepareToPlay(48000, block);
}

void blocks(int order, int capacity)
{
    Processor small, large;
    constexpr int n = 2053;
    setup(small, order, capacity);
    setup(large, order, n);
    juce::MidiBuffer midi;
    Buffer empty(2, 0);
    small.processBlock(empty, midi);
    for (int repeat = 0; repeat < 2; ++repeat)
    {
        Buffer a(2, n);
        for (int i = 0; i < n; ++i)
        {
            a.setSample(0, i, float(.1 * std::sin(i * .05)));
            a.setSample(1, i, float(.02 * std::cos(i * .18)));
        }
        Buffer b(a);
        large.processBlock(a, midi);
        small.processBlock(b, midi);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
                require(std::abs(a.getSample(ch, i) - b.getSample(ch, i)) < 1.e-6f,
                        "oversize block differs from contiguous processing");
    }
}

void mono(int order, bool legacy)
{
    Processor p;
    auto layout = p.getBusesLayout();
    layout.inputBuses.set(0, juce::AudioChannelSet::mono());
    require(p.setBusesLayout(layout), "mono layout declined");
    setup(p, order, 128);
    juce::MemoryBlock state;
    p.getStateInformation(state);
    if (legacy)
    {
        auto xml = Processor::getXmlFromBinary(state.getData(), int(state.getSize()));
        require(xml != nullptr, "missing state");
        xml->removeAttribute("duplicateMono");
        Processor::copyXmlToBinary(*xml, state);
    }
    for (int round = 0; round < 2; ++round)
    {
        p.setStateInformation(state.getData(), int(state.getSize()));
        p.prepareToPlay(48000, 128);
        Buffer audio(2, 128);
        juce::MidiBuffer midi;
        for (int i = 0; i < 128; ++i)
        {
            audio.setSample(0, i, .1f);
            audio.setSample(1, i, -.5f);
        }
        p.processBlock(audio, midi);
        require(audio.getMagnitude(0, 0, 128) > .01f, "silent left");
        for (int i = 0; i < 128; ++i)
            require(audio.getSample(1, i) == (legacy ? 0.f : audio.getSample(0, i)),
                    "wrong mono routing");
        p.getStateInformation(state);
    }
}

void shelfGrid()
{
    using namespace SuzEQ;
    int total = 0;
    auto verify = [&](const BiquadCoeffs& c)
    {
        // Strict stability of the real second-order denominator.
        require(std::isfinite(c.b0) && std::isfinite(c.b1) && std::isfinite(c.b2)
                && std::abs(c.a2) < 1 && 1+c.a1+c.a2 > 0 && 1-c.a1+c.a2 > 0,
                "invalid or unstable shelf coefficients");
        ++total;
    };
    FilterParams p;
    for (int sr : {44100, 48000, 96000, 192000})
        for (int os : {1, 2, 4, 8, 16})
            for (double hz : {20., 60., 1000., 16000., 20000.})
                for (int gain = -60; gain <= 60; ++gain)
                    for (int step = 0; step <= 64; ++step)
                    {
                        p.sampleRate = sr*os;
                        p.freqHz = hz;
                        p.gainDb = gain * .5;
                        p.q = .025 * std::pow(1600., step/64.);
                        for (auto type : {FilterType::LowShelf, FilterType::HighShelf})
                        {
                            p.type = type;
                            verify(computeSingleSectionBiquad(p));
                        }
                        p.type = FilterType::TiltShelf;
                        for (const auto& c : computeTiltShelf(p)) verify(c);
                    }
    std::cout << "PASS " << total << " shelf sections\n";
}

void displayRate()
{
    // Reference gains are taken from the v1 VST3 output in tests/reference/response.txt.
    constexpr double expected[] = {3.1235734, 5.4454439, 5.9648675, 6.0902078, 6.1212577};
    Processor p;
    p.prepareToPlay(48000, 128);
    set(p, "b11_freq", 16000);
    set(p, "b11_gain", 12);
    set(p, "b11_q", 1);
    for (int order = 0; order < 5; ++order)
    {
        p.setOversamplingOrder(order);
        const double hz = 10000;
        double db = 0;
        p.getEQProcessor().getDisplayFrequencyResponse(&hz, &db, 1);
        require(std::abs(db - expected[order]) < .01, "wrong EQ curve at 10 kHz");
    }
}

// Compare real stereo output and the graph against an independent closed form.
// Changing only the tree revision must invalidate cached filters without prepare().
void cutMatrix()
{
    const double pi = juce::MathConstants<double>::pi;
    constexpr int poles[] = {1, 2, 3, 4, 6, 8, 12, 16};
    constexpr int block = 480;
    int cases = 0;
    for (int sr : {44100, 48000, 96000, 192000})
    for (int os = 0; os <= 4; ++os)
    {
        Processor p;
        p.setOversamplingOrder(os);
        p.prepareToPlay(sr, block);
        const double fc = sr/48.;
        set(p, "b11_freq", float(fc));
        Buffer audio(2, block);
        juce::MidiBuffer midi;
        for (int type : {1, 2})
        for (int slope = 0; slope < 8; ++slope)
        {
            set(p, "b11_type", float(type));
            set(p, "b11_slope", float(slope));
            auto modern = p.getAPVTS().copyState();
            auto old = modern.createCopy();
            old.removeProperty("dspRevision", nullptr);
            const double hz[] = {fc, type == 1 ? fc/2 : fc*2};
            for (int pass = 0; pass < 3; ++pass)
            {
                const bool legacy = pass == 1;
                p.getAPVTS().replaceState((legacy ? old : modern).createCopy());
                require(p.getEQProcessor().usesLegacyDSP() == legacy, "wrong DSP mode");
                double graph[2];
                p.getEQProcessor().getDisplayFrequencyResponse(hz, graph, 2);
                for (int b = 0; b < (sr/40)/block + 6; ++b)
                {
                    for (int ch = 0; ch < 2; ++ch)
                        for (int i = 0; i < block; ++i)
                            audio.setSample(ch, i, float(.1*std::sin(2*pi*hz[ch]*i/sr)));
                    p.processBlock(audio, midi);
                }
                for (int ch = 0; ch < 2; ++ch)
                {
                    const double fs = sr*(1<<os);
                    const double w = std::tan(pi*hz[ch]/fs) / std::tan(pi*fc/fs);
                    const double r = type == 1 ? 1/w : w;
                    const double power = legacy && poles[slope] % 2
                        ? (1+r*r)*(1+r*r*r*r) : 1+std::pow(r, 2*poles[slope]);
                    const double target = -10*std::log10(power);
                    const double db = 20*std::log10(audio.getRMSLevel(ch, 0, block)*std::sqrt(2.)/.1);
                    require(std::abs(graph[ch]-target) < .01, "wrong cut graph");
                    require(std::abs(db-target) < .08, "wrong cut audio");
                    ++cases;
                }
            }
        }
    }
    std::cout << "PASS " << cases << " cut response and display checks\n";
}

void saturationChecks()
{
    constexpr double tau = juce::MathConstants<double>::twoPi;
    Processor p;
    set(p, "sat_on", 1);
    set(p, "sat_drive", 12);
    set(p, "sat_char", 1);
    const double drive = std::pow(10., 12./20.);
    // The APVTS 0.1 dB grid rounds nominal unity slightly above 0 dB.
    const double trim = std::pow(10., p.getAPVTS().getRawParameterValue("sat_out")->load()/20.);
    int checks = 0;
    for (int sr : {44100, 48000, 96000, 192000})
    {
        SuzEQ::SaturationProcessor sat;
        sat.prepare(p.getAPVTS(), sr, 257);
        sat.updateFromParams(false);
        double x[257], y[257];
        double re = 0, im = 0, ref = 0;
        // Compare the fundamental against the unfiltered v1 transfer function.
        for (int start = 0; start < 2*sr; start += 257)
        {
            const int n = std::min(257, 2*sr-start);
            for (int i = 0; i < n; ++i)
            {
                x[i] = .5*std::sin(tau*20*(start+i)/sr);
                y[i] = 0;
            }
            sat.processBlock(x, y, n);
            for (int i = 0; i < n; ++i)
            {
                require(y[i] == 0., "DC crosstalk");
                if (start+i < sr) continue;
                const double phase = tau*20*(start+i)/sr;
                const double in = .5*std::sin(phase);
                const double k = in >= 0 ? 1.5*drive : drive;
                ref += trim*std::tanh(k*in)/k * std::sin(phase);
                re += x[i]*std::sin(phase);
                im += x[i]*std::cos(phase);
            }
        }
        const double db = 20*std::log10(std::hypot(re, im)/ref);
        const double degrees = std::atan2(im, re)*360/tau;
        require(std::abs(db + .043214) < .0001 && std::abs(degrees - 5.71059) < .001,
                "unexpected sub-bass gain or phase");
        std::cout << "PASS 20 Hz at " << sr << " Hz: " << db << " dB, " << degrees << " deg\n";

        // Seed DC, reset it via each supported path, test silence after reactivation.
        for (int mode = 0; mode < 5; ++mode)
        {
            std::fill_n(x, 257, .25);
            sat.processBlock(x, y, 257);
            require(x[256] < x[0], "no DC correction");
            if (mode == 0) sat.reset();
            if (mode == 1) sat.setEffectiveRate(sr*2);
            if (mode == 2) sat.updateFromParams(true);
            if (mode == 3)
            {
                set(p, "sat_on", 0);
                sat.updateFromParams(false);
                sat.processBlock(x, y, 257);
                set(p, "sat_on", 1);
            }
            if (mode == 4) sat.prepare(p.getAPVTS(), sr, 257);
            sat.updateFromParams(false);
            x[0] = 0;
            sat.processBlock(x, y, 1);
            require(x[0] == 0, "stale DC after reset");
            ++checks;
        }
        for (int mode = 0; mode < 3; ++mode)
        {
            set(p, "sat_mix", mode == 0 ? 0.f : 1.f);
            set(p, "sat_char", mode == 1 ? 0.f : 1.f);
            sat.prepare(p.getAPVTS(), sr, 257);
            sat.updateFromParams(mode == 2);
            std::fill_n(x, 257, .25);
            sat.processBlock(x, y, 257);
            const double k = mode == 1 ? drive : 1.5*drive;
            const double target = mode == 0 ? .25 : trim*std::tanh(.25*k)/k;
            for (double v : x) require(std::abs(v-target) < 1.e-10, "dry, symmetric or old SAT changed");
            ++checks;
        }
    }
    std::cout << "PASS " << checks << " SAT reset and bypass cases\n";
}

// Run the actual preset serializer in the test output directory, never in Documents.
void presetModes()
{
    Processor p;
    const auto folder = juce::File::getCurrentWorkingDirectory().getChildFile("out/reports/preset-fixtures");
    PresetManager presets(p.getAPVTS(), p.getDefaultAPVTSState(), folder);
    set(p, "b11_type", 2);
    set(p, "b11_freq", 1000);
    set(p, "b11_slope", 0);
    set(p, "sat_on", 1);
    set(p, "sat_drive", 12);
    set(p, "sat_char", 1);
    require(presets.savePreset("Current"), "new preset save failed");
    auto xml = juce::XmlDocument::parse(folder.getChildFile("Current.suzeq"));
    require(xml != nullptr && xml->getChildByName("SuzEQState"), "missing preset payload");
    require(xml->getChildByName("SuzEQState")->getIntAttribute("directStart")==1,"missing start mode");
    xml->getChildByName("SuzEQState")->removeAttribute("directStart");
    require(xml->getChildByName("SuzEQState")->getIntAttribute("satBlend")==1,"missing SAT blend");
    xml->getChildByName("SuzEQState")->removeAttribute("satBlend");
    xml->getChildByName("SuzEQState")->setAttribute("dspRevision",2);
    xml->setAttribute("name","Smooth SAT");
    require(xml->writeTo(folder.getChildFile("Smooth SAT.suzeq")), "revision 2 preset write failed");
    xml->getChildByName("SuzEQState")->setAttribute("dspRevision",1);
    xml->setAttribute("name","Previous");
    require(xml->writeTo(folder.getChildFile("Previous.suzeq")), "previous preset write failed");
    xml->getChildByName("SuzEQState")->removeAttribute("dspRevision");
    xml->setAttribute("name", "Old");
    require(xml->writeTo(folder.getChildFile("Old.suzeq")), "v1 fixture write failed");

    auto checkAudio = [](Processor& proc, bool legacy) {
        proc.prepareToPlay(48000, 480);
        require(proc.getEQProcessor().usesLegacyDSP() == legacy, "preset changed DSP mode");
        double hz = 1000, db = 0;
        proc.getEQProcessor().getDisplayFrequencyResponse(&hz, &db, 1);
        require(std::abs(db + (legacy ? 6.0206 : 3.0103)) < .001, "wrong preset cut");
        Buffer audio(2, 480);
        juce::MidiBuffer midi;
        double mean = 0;
        for (int b = 0; b < 120; ++b)
        {
            audio.clear();
            for (int i = 0; i < 480; ++i)
                audio.setSample(0, i, float(.5*std::sin(juce::MathConstants<double>::twoPi*i/48.)));
            proc.processBlock(audio, midi);
            if (b >= 100)
                for (int i = 0; i < 480; ++i)
                    mean += audio.getSample(0, i)/9600.;
        }
        require(legacy ? mean < -.005 : std::abs(mean) < .000001, "wrong preset SAT");
    };
    for (auto name : {"Old", "Current", "Resaved", "Previous", "Smooth SAT", "Current"})
    {
        const int revision = juce::String(name)=="Current" ? 3 : juce::String(name)=="Smooth SAT" ? 2
                           : juce::String(name)=="Previous" ? 1 : 0;
        const bool legacy = revision == 0;
        require(presets.loadPreset(name), "load preset failed");
        checkAudio(p, legacy);
        if (juce::String(name) == "Old")
            require(presets.savePreset("Resaved"), "resave preset failed");

        juce::MemoryBlock state;
        p.getStateInformation(state);
        Processor fresh;
        fresh.setStateInformation(state.getData(), int(state.getSize()));
        checkAudio(fresh, legacy);
        require(presets.loadPreset("Flat") && p.getEQProcessor().usesLegacyDSP() == legacy,
                "Flat changed DSP mode");
        require(int(fresh.getAPVTS().state["dspRevision"])==revision &&
                int(p.getAPVTS().state["dspRevision"])==revision,"Flat or project changed revision");
        require(fresh.getAPVTS().state.hasProperty("satBlend")== (revision==3)
                && p.getAPVTS().state.hasProperty("satBlend")== (revision==3),"preset changed SAT blend");
    }
    for (auto invalid : {"", "..", "Bad/Name", "Bad\\Name", "C:temp", "FLAT", "nul", "COM1.txt"})
        require(!PresetManager::validName(invalid), "invalid preset name");
    for (int scenario = 0; scenario < 9; ++scenario)
    {
        auto bad = juce::XmlDocument::parse(folder.getChildFile("Current.suzeq"));
        auto* root = bad->getChildByName("SuzEQState");
        auto* param = root->getFirstChildElement();
        switch (scenario)
        {
            case 0: bad->setAttribute("version", 99); break;
            case 1: param->setAttribute("value", "nan"); break;
            case 2: param->setAttribute("value", "1.0x"); break;
            case 3: param->setAttribute("value", "700"); break;
            case 4: param->setAttribute("id", "missing"); break;
            case 5: root->removeChildElement(param, true); break;
            case 6: root->addChildElement(new juce::XmlElement(*param)); break;
            case 7: root->setAttribute("dspRevision", 99); break;
            case 8: root->setAttribute("directStart", 2); break;
        }
        require(bad->writeTo(folder.getChildFile("Invalid.suzeq")), "invalid fixture write failed");
        const auto before = p.getAPVTS().copyState();
        require(!presets.loadPreset("Invalid") && p.getAPVTS().copyState().isEquivalentTo(before),
                "bad preset modified active state");
    }
    const auto deleted = folder.getChildFile("Deleted");
    const auto count = deleted.getNumberOfChildFiles(juce::File::findFiles);
    require(presets.savePreset("RemoveMe") && presets.deletePreset("RemoveMe")
            && !presets.presetExists("RemoveMe")
            && deleted.getNumberOfChildFiles(juce::File::findFiles) == count+1, "preset not recoverable");
    std::cout << "PASS 8 name checks, 9 invalid presets, reversible removal\n";
    std::cout << "PASS 6 preset loads, 6 DAW state round trips and Flat\n";
}

void spectrumChecks()
{
    using namespace SuzEQ;
    SpectrumAnalyzer analyzer;
    SpectrumBins bins;
    std::array<float, 7000> l {}, r {};
    int cases = 0;
    for (int sr : {44100, 48000, 96000, 192000})
    {
        analyzer.prepare(sr);
        analyzer.setActive(true);
        bins = {};
        int n = 0;
        auto feed = [&](int count)
        {
            for (int i = 0; i < count; ++i, ++n)
            {
                l[i] = float(.5*std::sin(juce::MathConstants<double>::twoPi*83*n/FFT_SIZE));
                r[i] = -l[i];
            }
            analyzer.pushPre(l.data(), r.data(), count);
            analyzer.pushPost(l.data(), l.data(), count);
        };
        feed(FFT_SIZE-1);
        require(!analyzer.processFFTOnUIThread(bins), "partial FFT frame");
        for (int frame = 0; frame < 60; ++frame)
        {
            feed(frame == 0 ? 1 : sr/30);
            require(analyzer.processFFTOnUIThread(bins, 0), "dropped spectrum frame");
            require(std::abs(bins.preEQ[83]-.5) < .00001 && std::abs(bins.postEQ[83]-.5) < .00001,
                    "FFT calibration, wrap or channel cancellation");
            require(!analyzer.processFFTOnUIThread(bins), "duplicate spectrum frame");
            ++cases;
        }
        analyzer.setActive(false);
        feed(7000);
        analyzer.setActive(true);
        require(!analyzer.processFFTOnUIThread(bins), "stale frozen spectrum");
        feed(7000);
        l.fill(0.f);
        analyzer.pushPre(l.data(), l.data(), 7000);
        require(analyzer.processFFTOnUIThread(bins, 0) && bins.preEQ[83] == 0,
                "spectrum lagged behind latest window");
    }
    std::cout << "PASS " << cases << " stereo spectrum frames and freeze/resume\n";
}

#include "editor.h"

void editorAutomation()
{
    // No window is attached to the desktop and no audio device is opened.
    Processor p;
    p.prepareToPlay(48000, 64);
    auto* gain = p.getAPVTS().getParameter("b0_gain");
    auto* pos = p.getAPVTS().getParameter("sat_pos");
    require(gain && pos, "automation parameters missing");
    set(p, "b0_on", 1);
    set(p, "sat_on", 1);
    std::atomic<bool> valid {true};
    for (int round = 0; round < 12; ++round)
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
        require(editor != nullptr, "no editor");
        click(*editor,"?");
        if (round%3==1) click(child<HelpOverlay>(*editor),"User Guide");
        if (round%3==2) click(child<HelpOverlay>(*editor),"Show me");
        p.setOversamplingOrder(round % 5);
        std::thread audio([&] {
            juce::MidiBuffer midi;
            Buffer b(2, 64);
            for (int block = 0; block < 512; ++block)
            {
                gain->setValueNotifyingHost(.4f + .2f * float(block % 100)/100.f);
                pos->setValueNotifyingHost(float(block % 2));
                b.clear();
                b.setSample(0, 0, .1f);
                p.processBlock(b, midi);
                for (int i = 0; i < 64; ++i)
                    if (!std::isfinite(b.getSample(0, i))) valid.store(false);
            }
        });
        for (int i = 0; i < 4; ++i) {
            juce::Thread::sleep(5);
            juce::Timer::callPendingTimersSynchronously();
        }
        editor.reset();
        audio.join();
    }
    require(valid.load(), "invalid audio during automation");
}

#include "live_snapshots.h"
#include "session_safety.h"
#include "undo_checks.h"
#include "browser_checks.h"
#include "recovery.h"
#include "pair_checks.h"
#include "panel_navigation.h"
#include "layout_audit.h"
#include "manage.h"
#include "band_drag.h"
#include "zoom_checks.h"
#include "signal_integrity.h"
#include "output_protection.h"
#include "export_check.h"
#include "compare_probe.h"
#include "filter_switch.h"
#include "quality.h"
#include "sat_position.h"
#include "sat_rapid.h"
#include "sat_queue.h"
#include "sat_transition.h"
#include "curve_audit.h"
#include "graph_readout.h"
#include "spectrum_cost.h"
#include "spectrum_damage.h"
#include "signal_common.h"
#include "clean_start.h"
#include "match.h"
#include "sat_control.h"
#include "visual_checks.h"
#include "bands20.h"
#include "fast_sat.h"
#include "shelf_range.h"
#include "help_checks.h"
#include "changes.h"
#include "filters.h"
#include "steady_audio.h"
#include "final_audio.h"
#if JUCE_WINDOWS
// Keep Unicode paths intact across the test runner and its child process.
int wmain(int argc, wchar_t** wide)
#else
int main(int argc, char** argv)
#endif
try
{
#if JUCE_WINDOWS
    std::vector<std::string> arguments;
    for (int i=0; i<argc; ++i) arguments.push_back(juce::String(wide[i]).toStdString());
    std::vector<char*> argv;
    for (auto& argument : arguments) argv.push_back(argument.data());
    argv.push_back(nullptr);
#endif
    juce::ScopedJuceInitialiser_GUI scope;
    if (argc==3 && juce::String(argv[1])=="--check-export") return ExportCheck::check(argv[2]);
    if (argc==3 && juce::String(argv[1])=="--vst-export") { ExportCheck::vst(argv[2]); return 0; }
    if (argc==2 && juce::String(argv[1])=="--export-child") { ExportCheck::renderChild(); return 0; }
    require(argc == 1, "Unknown test option");
    for (int order = 0; order <= 4; ++order)
    {
        for (int capacity : {0, 1, 17, 64, 257, 1024})
            blocks(order, capacity);
        mono(order, true);
        mono(order, false);
    }
    std::cout << "PASS 30 oversized block cases, 10 mono routing cases\n";
    steadyAudio();
    cleanStartChecks();
    fastSatChecks();
    require(SignalIntegrity::run()==0,"invalid input reached the signal path");
    ProtectionChecks::run();
    ExportCheck::simulate();
    shelfGrid();
    cutMatrix();
    saturationChecks();
    presetModes();
    snapshotChecks();
    snapshotAudio(true);
    LiveChecks::storage();
    LiveChecks::sharedTargets();
    LiveChecks::safeEdits();
    UndoChecks::run();
    BrowserChecks::run(false);
    LiveChecks::recovery();
    LiveChecks::concurrent();
    LiveChecks::presets();
    LiveChecks::presetMark();
    LiveChecks::automation();
    LiveChecks::pairStorage();
    FilterSwitch::clicks();
    FilterSwitch::reference();
    CompareProbe::switching();
    CompareProbe::switching(true);
    CompareProbe::transportStart();
    LiveChecks::transportMatrix();
    Quality::run();
    SatPosition::firstBlock();
    FinalAudio::run();
    SatTiming::run();
    SatBlendChecks::run();
    RapidSat::verify();
    ShelfRange::graph();
    ShelfRange::audio();
    ShelfRange::alternatives();
    ShelfRange::plot();
    LiveChecks::editor();
    LiveChecks::pairEditor();
    LiveChecks::pairLayout();
    require(PanelNavigation::run()==0,"panel navigation failed");
    ManageChecks::run();
    ZoomChecks::run();
    BandDrag::targets();
    BandDrag::axes();
    GraphReadout::editor();
    require(CurveAudit::thumbnails()==0,"snapshot curve mismatch");
    displayRate();
    std::cout << "PASS 5 EQ display rates\n";
    spectrumChecks();
    SpectrumCost::idleChecks();
    editorChecks();
    skinChecks();
    HelpChecks::run();
    SpectrumDamage::run(false);
    ChangesChecks::signal();
    ChangesChecks::editor();
    MatchChecks::signal();
    MatchChecks::outputEdit();
    MatchChecks::editor(false);
    FilterChecks::run(false);
    SaturationControlChecks::run(false);
    VisualChecks::run(false);
    Band20Checks::run(false);
    compareEditorAudio();
    editorAutomation();
    std::cout << "PASS 12 editor cycles, 6144 automated blocks\n";
    return 0;
}
catch (const std::exception& e)
{
    std::cerr << e.what() << '\n';
    return 1;
}
