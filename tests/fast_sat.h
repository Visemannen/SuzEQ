#pragma once
inline void fastSatChecks()
{
    Processor p;
    juce::Random random(712041);
    double maxError=0;
    int pairs=0;
    for(int rate:{44100,96000,192000,768000})
    for(float drive:{0.f,12.f,24.f})for(float ch:{0.f,.75f,1.f})
    {
        set(p,"sat_drive",drive);set(p,"sat_char",ch);set(p,"sat_on",1);
        set(p,"sat_mix",1);set(p,"sat_out",0);
        SuzEQ::SaturationProcessor a,b;
        a.prepare(p.getAPVTS(),rate,257);b.prepare(p.getAPVTS(),rate,257);
        auto s=a.readSettings();
        for(int step=0;step<140;++step)
        {
            if(step==38){s.mix=.35f;s.out=5;s.character=.65f;}
            if(step==85){s.mix=1;s.character=0;s.out=-2;}
            if(step==103 || step==119)s.on=!s.on;
            a.applySettings(s,false,true,false);
            b.applySettings(s,false,true,true);
            double l[257],r[257],u[257],v[257];
            int len=step%7==0?1:257-step%4;
            for(int i=0;i<len;++i)
            {
                l[i]=u[i]=step%4 ? random.nextDouble()*4-2 : (double(i)-128)*.03125;
                r[i]=v[i]=std::ldexp(random.nextDouble()-.5,step%32-16);
            }
            a.processBlock(l,r,len);
            auto split=b;
            double sl[257],sr[257];
            std::copy_n(u,len,sl);
            std::copy_n(v,len,sr);
            for(int i=0;i<len;)
            {
                const int n=std::min(1+i%17,len-i);
                split.processBlock(sl+i,sr+i,n);
                i+=n;
            }
            b.processBlock(u,v,len);
            for(int i=0;i<len;++i)
            {
                maxError=std::max({maxError,std::abs(l[i]-u[i]),std::abs(v[i]-r[i])});
                require(std::isfinite(u[i]) && std::isfinite(v[i]),"invalid SAT");
                if(sl[i]!=u[i] || sr[i]!=v[i])
                {
                    std::cerr<<rate<<" "<<drive<<" "<<ch<<" step "<<step<<" sample "<<i
                             <<std::hexfloat<<" "<<sl[i]<<" "<<u[i]<<" "<<sr[i]<<" "<<v[i]<<"\n";
                    require(false,"SAT depends on block boundaries");
                }
                ++pairs;
            }
        }
    }
    std::cout<<"SAT precision "<<pairs<<" stereo pairs, maximum difference "<<maxError<<"\n";
    require(maxError<1.e-11,"SAT changed transfer or DC state");
}
