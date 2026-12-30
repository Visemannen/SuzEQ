#pragma once
inline void cleanStartChecks()
{
    juce::MidiBuffer midi;
    for(int type:{0,3,4,7})
    {
        Processor p;
        for(int i=0;i<24;++i)
        {
            set(p,ParamIDs::bandParam(i,"on").toRawUTF8(),1);
            set(p,ParamIDs::bandParam(i,"type").toRawUTF8(),float(type));
        }
        p.prepareToPlay(48000,127);
        auto x=SignalLab::stimulus(4096,48000);
        Buffer y(x);
        p.processBlock(y,midi);
        if(SignalLab::error(x,y)!=0)std::cerr<<"neutral type "<<type<<" error "<<SignalLab::error(x,y)<<"\n";
        require(SignalLab::error(x,y)==0,"neutral 24 band bank not transparent");
    }
    for(int order=0;order<=4;++order)for(float gain:{-6.f,6.f})
    {
        Processor p;
        set(p,"out_gain",gain);
        p.setOversamplingOrder(order);
        auto old=SatTiming::xml(p);
        require(old->getIntAttribute("cleanStart")==1,"missing clean start flag");
        old->removeAttribute("cleanStart");
        Processor previous,automated,ref;
        SatTiming::restore(previous,*old,true);
        require(!SatTiming::xml(previous)->hasAttribute("cleanStart"),"old start upgraded");
        for(auto* q:{&p,&previous,&automated,&ref})
        {
            q->setOversamplingOrder(order);
            q->prepareToPlay(48000,127);
        }
        set(automated,"out_gain",gain);
        auto x=SignalLab::stimulus(4096,48000);
        Buffer a(x),b(x),c(x);
        p.processBlock(a,midi);
        previous.processBlock(b,midi);
        automated.processBlock(c,midi);
        ref.processBlock(x,midi);
        require(SignalLab::error(x,a,0,std::pow(10.,gain/20.))<1.e-6,"preloaded output ramp");
        require(SignalLab::error(a,b)>.05,"lost legacy ramp");
        require(SignalLab::error(b,c)<1.e-6,"first automation ramp");
    }
    std::cout<<"PASS 24 neutral bands, initial gain, legacy ramp and early automation at five factors\n";
}
