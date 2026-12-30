#include <juce_audio_processors_headless/juce_audio_processors_headless.h>
#include <cmath>
#include <iostream>
#include <iomanip>
#include <stdexcept>
#if JUCE_WINDOWS
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#endif
using namespace juce;
using namespace std;
constexpr double tau = MathConstants<double>::twoPi;
struct Host {
    VST3PluginFormatHeadless format;
    OwnedArray<PluginDescription> desc;
    explicit Host(const char* path, const String& expected="SuzEQ") {
        format.findAllTypesForFile(desc, File::getCurrentWorkingDirectory().getChildFile(String::fromUTF8(path)).getFullPathName());
        if (desc.size()!=1 || desc[0]->name!=expected) throw runtime_error("Unexpected or missing VST3 identity");
        cout << desc[0]->name << " " << desc[0]->version << " / " << desc[0]->manufacturerName << endl;
    }
};
struct Fixture {
    unique_ptr<AudioPluginInstance> fx;
    int sr, block;
    AudioBuffer<float> buf;
    MidiBuffer midi;
    Fixture(Host& host,int rate=48000,int n=240): sr(rate),block(n),buf(2,n) {
        String error;
        fx=host.format.createInstanceFromDescription(*host.desc[0],sr,block,error);
        if (!fx) throw runtime_error(error.toStdString());
        prepare();
    }
    void prepare(){ fx->setRateAndBufferSizeDetails(sr,block); fx->prepareToPlay(sr,block); }
    ~Fixture(){fx->releaseResources();}
    AudioProcessorParameter& param(String s){
        for(auto* p: fx->getParameters()) if(p->getName(256)==s)return *p;
        throw runtime_error("Missing parameter "+s.toStdString());
    }
    void set(String s,float value){
        auto& p=param(s);
        p.beginChangeGesture(); p.setValueNotifyingHost(value); p.endChangeGesture();
    }
    void band(int type,double freq,double gain,double q,int slope=1,int k=12){
        String s="Band "+String(k)+" ";
        set(s+"On",1); set(s+"Type",type/7.f); set(s+"Slope",slope/7.f);
        set(s+"Frequency",log(freq/20)/log(1000.)); set(s+"Gain",(gain+30)/60);
        set(s+"Q",log(q/.025)/log(1600.));
    }
    // Modify only the oversampling digit in this instance's in-memory JUCE state.
    void os(int order,bool linear=false){
        MemoryBlock state,component;
        fx->getStateInformation(state);
        auto xml=AudioProcessor::getXmlFromBinary(state.getData(),(int)state.getSize());
        auto* child=xml?xml->getChildByName("IComponent"):nullptr;
        if(!child || !component.fromBase64Encoding(child->getAllSubText()))throw runtime_error("Invalid state");
        string bytes((char*)component.getData(),component.getSize());
        const string key="oversamplingOrder=\"";
        auto offset=bytes.find(key);
        if(offset==string::npos || bytes.at(offset+key.size()+1)!='"')throw runtime_error("OS order missing");
        component[offset+key.size()]=char('0'+order);
        if(linear){
            // Preserve the wrapper's private trailer and the XML payload length.
            const string flag=" linearOversampling=\"1\"";
            auto header=bytes.find("<?xml ");
            auto end=bytes.find("?>",header);
            if(header==string::npos || end==string::npos || end+2-header<flag.size())
                throw runtime_error("Missing XML declaration in test fixture");
            string updated((char*)component.getData(),component.getSize());
            updated.insert(offset-1,flag);
            updated.replace(header,end+2-header,string(end+2-header-flag.size(),' '));
            if(updated.size()!=component.getSize())throw runtime_error("Unexpected filter state size");
            memcpy(component.getData(),updated.data(),updated.size());
        }
        child->deleteAllChildElements();
        child->addTextElement(component.toBase64Encoding());
        AudioProcessor::copyXmlToBinary(*xml,state);
        fx->setStateInformation(state.getData(),(int)state.getSize());
    }
    void bench(int order,int count){
        os(order);
        for(int k=1;k<=count;k++)band(0,100*k,1,.707,1,k);
        vector<double> times;
        for(int i=0;i<7;i++){
            const double start=Time::getMillisecondCounterHiRes();
            for(int j=0;j<20;j++){
                buf.clear();buf.setSample(0,0,.1f);fx->processBlock(buf,midi);
            }
            times.push_back((Time::getMillisecondCounterHiRes()-start)/20);
        }
        sort(times.begin(),times.end());
        cout<<"bench OS="<<(1<<order)<<" bands="<<count<<" msPerBlock="<<times[3]<<" budget_ms="<<1000.*block/sr<<endl;
    }
    void monoTest(int out){
        fx->releaseResources();
        auto layout=fx->getBusesLayout();
        layout.inputBuses.set(0,AudioChannelSet::mono());
        layout.outputBuses.set(0,out==1?AudioChannelSet::mono():AudioChannelSet::stereo());
        if (!fx->setBusesLayout(layout)){cout<<"mono->"<<out<<" declined"<<endl;return;}
        prepare();
        buf.setSize(out,block);
        for(int b=0;b<20;b++){
            buf.clear();
            for(int i=0;i<block;i++)buf.setSample(0,i,.125f);
            fx->processBlock(buf,midi);
        }
        cout<<"mono->"<<out<<" L="<<buf.getSample(0,block-1);
        if(out==2)cout<<" R="<<buf.getSample(1,block-1);
        cout<<endl;
    }
    // Continuous tone, multiple complete periods in the analysis portion.
    void measure(string label,double hz=1000,double level=.1,int blocks=40,int warm=20,double bin=0){
        double power=0,dc=0,ss=0,cc=0,peak=0,err=0;
        int bad=0,N=(blocks-warm)*block;
        for(int b=0;b<blocks;b++){
            for(int i=0;i<block;i++){
                double x=level*sin(tau*hz*(b*block+i)/sr);
                for(int ch=0;ch<2;ch++)buf.setSample(ch,i,(float)x);
            }
            fx->processBlock(buf,midi);
            if(b<warm)continue;
            for(int i=0;i<block;i++){
                double y=buf.getSample(0,i);
                if(!isfinite(y)||!isfinite(buf.getSample(1,i))){++bad;continue;}
                power+=y*y; dc+=y;peak=max(peak,abs(y));
                double phi=tau*bin*(b*block+i)/sr;
                ss+=y*sin(phi);cc+=y*cos(phi);
                err=max(err,abs(y-(float)(level*sin(tau*hz*(b*block+i)/sr))));
            }
        }
        cout<<label<<" bad="<<bad<<"/"<<N;
        if(!bad) {
            cout<<" rmsGain_dB="<<10*log10(2*power/N/(level*level))<<" dc="<<dc/N<<" peak="<<peak<<" maxDiff="<<err;
            if(bin)cout<<" bin_"<<bin<<"Hz_dBFS="<<20*log10(2*hypot(ss,cc)/N);
        }
        cout<<endl;
    }
};

#include "extended.h"
#include "stability.h"
#include "transport.h"
#include "bank_roundtrip.h"
#include "protection.h"
#if JUCE_WINDOWS
// Keep Unicode paths intact across the test runner and its child process.
int wmain(int argc, wchar_t** wide)
#else
int main(int argc, char** argv)
#endif
try {
#if JUCE_WINDOWS
    std::vector<std::string> arguments;
    for (int i=0; i<argc; ++i) arguments.push_back(juce::String(wide[i]).toStdString());
    std::vector<char*> argv;
    for (auto& argument : arguments) argv.push_back(argument.data());
    argv.push_back(nullptr);
#endif
    ScopedJuceInitialiser_GUI scope;
    if(argc<2 || argc>4)throw runtime_error("Pass SuzEQ.vst3 and a test option");
    Host host(argv[1]);
    cout<<fixed<<setprecision(7);
    if(argc==4){
        if(string(argv[2])!="--render")throw runtime_error("Expected --render PATH");
        checks::renderLegacy(host, argv[3]);
        return 0;
    }
    if(argc==3){
        if(string(argv[2])=="--recover-banks"){checks::protectedBanks(host);return 0;}
        if(string(argv[2])=="--transport"){checks::transport(host);return 0;}
        if(string(argv[2])=="--protection"){checks::protection(host);return 0;}
        if(string(argv[2])=="--dc"){checks::dcMatrix(host);return 0;}
        if(string(argv[2])=="--recall"){checks::recallMatrix(host);return 0;}
        if(string(argv[2])=="--shelves"){checks::shelves(host);return 0;}
        if(string(argv[2])=="--extended") return runExtended(host);
        if(string(argv[2])!="--parameters")throw runtime_error("Unknown flag");
        Fixture t(host);
        cout<<"Index\tID\tName\tDefaultNormalized\tSteps"<<endl;
        for(auto* p:t.fx->getParameters()){
            auto* hosted=dynamic_cast<HostedAudioProcessorParameter*>(p);
            if(!hosted)throw runtime_error("No hosted parameter ID");
            cout<<p->getParameterIndex()<<"\t"<<hosted->getParameterID()<<"\t"<<p->getName(256)
                <<"\t"<<setprecision(9)<<p->getDefaultValue()<<"\t"<<p->getNumSteps()<<endl;
        }
        return 0;
    }
    {Fixture t(host);
     for(auto* p:t.fx->getParameters()) if(p->getName(256).contains("12 ")||!p->getName(256).contains("Band "))
        cout<<p->getName(256)<<" = "<<p->getCurrentValueAsText()<<endl;
     t.measure("Flat");
     t.band(0,1000,6,.707);t.measure("Bell+6");
     MemoryBlock state;t.fx->getStateInformation(state);
     Fixture restored(host);restored.fx->setStateInformation(state.getData(),(int)state.getSize());
     restored.measure("Bell+6 restored");
     t.set("Band 12 On",0); t.measure("Off");
     t.fx->releaseResources();t.prepare();t.measure("Off after reprepare");
    }
    for(int f:{1,2})for(int slope:{0,1,2,3,4,5,6,7}){
        Fixture t(host); t.band(f,1000,0,.707,slope);
        string label=string(f==1?"LowCut":"HighCut")+" slopeIndex="+to_string(slope);
        t.measure(label+" @1k");t.measure(label+" stopband",f==1?250:4000);
    }
    for(int f:{3,4,7})for(int g:{-12,12,24}){
        Fixture t(host); t.band(f,1000,g,10);
        t.measure("type="+to_string(f)+" gain="+to_string(g)+" Q10");
        t.band(f,1000,0,.707);t.measure("back to 0 Q0.707");
    }
    {Fixture t(host);t.band(6,1000,0,4);t.measure("BP Q4 0");t.band(6,1000,12,4);t.measure("BP Q4 +12");}
    for(double c:{0.,1.}){
        Fixture t(host);t.set("Saturation On",1);t.set("Saturation Drive",.5);t.set("Saturation Character",c);
        // Keep the 4800-sample measurement, allow a 2 Hz DC blocker to settle.
        const int warm = c > 0 ? 240 : 20;
        t.measure("SAT 12dB char="+to_string(c),1000,.5,warm+20,warm);
        t.measure("SAT 12dB char="+to_string(c),10000,.5,warm+20,warm,18000);
    }
    for(int order=0;order<=4;order++){
        string label="OS="+to_string(1<<order);
        {Fixture t(host);t.os(order);t.band(0,16000,12,1);t.measure(label+" bell16k gain12 Q1 @10k",10000);}
        {Fixture t(host);t.os(order);t.set("Saturation On",1);t.set("Saturation Drive",.5);
         t.measure(label+" SAT 12dB @10k",10000,.5,40,20,6000);}
        for(int n:{1,24}){Fixture t(host,48000,128);t.bench(order,n);}
    }
    for(int sr:{44100,48000,96000,192000})for(int n:{64,257,1024}){
        Fixture t(host,sr,n);t.band(3,1000,12,10);
        t.measure("LowShelf +12 Q10 sr="+to_string(sr)+" block="+to_string(n),sr/48.,.1,192,144);
    }
    for(int out:{1,2}){Fixture t(host);t.monoTest(out);}
    {Fixture t(host);t.band(5,1000,0,.707);t.measure("Notch @1k");}
    {Fixture t(host);t.band(0,1000,6,.707);t.set("Saturation On",1);t.set("Saturation Drive",.5);
     t.measure("SAT POST Bell+6",1000,.5);t.set("Saturation Pre-EQ",1);t.measure("SAT PRE Bell+6",1000,.5);
     t.set("Saturation Mix",0);t.measure("SAT dry Bell+6",1000,.5);}
    for(int order:{0,1,2,3,4}){
        Fixture t(host);t.os(order);t.band(3,1000,12,10);
        t.measure("LowShelf +12 Q10 OS="+to_string(1<<order));
        t.set("Band 12 On",0);t.measure("disabled after invalid");
    }
    for(bool reprepare:{false,true}){
     Fixture t(host);t.band(0,1000,6,.707);t.measure("before off-state recall");
     Fixture off(host);off.band(0,1000,6,.707);off.set("Band 12 On",0);off.measure("off reference");
     MemoryBlock state;off.fx->getStateInformation(state);if(reprepare)t.fx->releaseResources();
     t.fx->setStateInformation(state.getData(),(int)state.getSize());if(reprepare)t.prepare();
     cout<<"Band 12 On after recall: "<<t.param("Band 12 On").getCurrentValueAsText()<<endl;
     t.measure(reprepare?"after off-state recall + reprepare":"after off-state recall without reprepare");}
    for(int f:{1,2}){
        cout<<"type="<<f<<endl;
        Fixture t(host);t.band(f,18000,0,.707,7);t.measure("cut 18k @1k");
        t.band(f,40,0,.707,7);t.measure("cut sweep 18k to 40 @1k",1000,.1,40,0);
        t.band(f,18000,0,.707,7);t.measure("cut sweep 40 to 18k @1k",1000,.1,40,0);
    }
    for(int rate:{44100,48000,96000,192000}){
        Fixture t(host,rate,128);
        t.band(0,rate/48.,6,1);
        t.measure("Bell+6 sr="+to_string(rate),rate/48.,.1,144,96);
    }
    for(int f:{3,4})for(double q:{.707,4.,6.}){
        Fixture t(host);t.band(f,1000,12,q);
        t.measure("shelf="+to_string(f)+" +12 Q="+to_string(q));
    }
    return 0;
} catch(const exception& e){ cerr<<e.what()<<endl;return 1; }

