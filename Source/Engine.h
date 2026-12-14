#pragma once
#include "Harmony.h"
#include "TalkBoxCore.h"
#include <juce_dsp/juce_dsp.h>
#include <signalsmith-stretch/signalsmith-stretch.h>
#include <cstdint>

namespace vg {
// Decimated YIN. Fixed storage; no allocation, locks or I/O during processing.
class PitchTracker {
    std::array<float,1024> ring{};
    std::array<float,1024> window{};
    std::array<float,256> diff{};
    int write=0,dec=0,tick=0,filled=0,decimation=4;
    float low=0,low2=0,alpha=.28f; double rate=12000;
public:
    float note=60, confidence=0; bool voiced=false;
    void prepare(double sr) { decimation=std::max(1,(int)std::round(sr/12000));rate=sr/decimation;alpha=1-std::exp(-(float)(juce::MathConstants<double>::twoPi*2500/sr));ring.fill(0);write=dec=tick=filled=0;low=low2=0;note=60;confidence=0;voiced=false; }
    void push(float x) {
        low += alpha*(x-low);low2+=alpha*(low-low2);
        if(++dec<decimation) return; dec=0;
        ring[(size_t)write]=low2;write=(write+1)%1024;filled=std::min(1024,filled+1);
        if(++tick<128 || filled<1024) return;tick=0;
        for(int i=0;i<1024;++i) window[(size_t)i]=ring[(size_t)((write+i)%1024)];
        float energy=0;for(float v:window)energy+=v*v;
        if(energy/1024<1e-7f) {voiced=false;confidence=0;return;}
        int lo=std::max(2,(int)(rate/1100)), hi=std::min(254,(int)(rate/65));
        float sum=0;diff[0]=1;
        for(int lag=1;lag<=hi+1;++lag) {
            float d=0;for(int i=0;i<512;++i) {float e=window[(size_t)i]-window[(size_t)(i+lag)];d+=e*e;}
            sum+=d;diff[(size_t)lag]=sum>0?d*lag/sum:1;
        }
        int best=-1;
        for(int lag=lo;lag<hi;++lag) if(diff[(size_t)lag]<.16f) {
            while(lag+1<hi && diff[(size_t)(lag+1)]<diff[(size_t)lag])++lag;
            best=lag;break;
        }
        if(best<0) {voiced=false;confidence=0;return;}
        confidence=1-diff[(size_t)best];voiced=confidence>.8f;
        float a=diff[(size_t)(best-1)], b=diff[(size_t)best], c=diff[(size_t)(best+1)];
        float denom=a-2*b+c;
        float offset=std::abs(denom)>1e-8f?.5f*(a-c)/denom:0;
        float hz=(float)rate/(best+std::clamp(offset,-.5f,.5f));
        if(voiced)note=69+12*std::log2(hz/440);
    }
};
struct VoiceSettings {float level=.5f, pan=0, formant=0, delay=0; int degree=0; bool mute=false,solo=false;};
struct Settings {
    int raga=0;
    int aiCast=0; // mixed / female / male / alternating female-male references
    int root=0, scale=0, mode=0, count=8; // scale harmony / MIDI chord / fixed chromatic intervals
    int headMode=0, headMachine=0, headMood=0;
    float headMix=1, headClarity=.58f, headResponse=.62f;
    float mix=1, gain=.7f, detune=5, vibrato=2, human=14, width=.8f, correction=.85f, glide=50, space=.12f, weird=0;
    bool formantLock=true, aiPrint=false;
    float aiBlend=1;
    std::array<VoiceSettings,voices> voice{};
    std::array<int,128> midi{}; int midiCount=0;
};
// Talking Head synthesis: matched analysis/synthesis filter banks for the
// channel vocoder, plus the MIT-licensed LPC talkbox core.
class TalkingHeadDSP {
    static constexpr int bands=20,maxCarrierNotes=16;
    struct Biquad {
        float b0=0,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
        void setBandpass(float f,float q,float sr) {
            const float w=juce::MathConstants<float>::twoPi*f/sr;
            const float c=std::cos(w),alpha=std::sin(w)/(2.f*q),a0=1.f+alpha;
            b0=alpha/a0;b1=0;b2=-alpha/a0;a1=-2.f*c/a0;a2=(1.f-alpha)/a0;z1=z2=0;
        }
        void setHighpass(float f,float q,float sr) {
            const float w=juce::MathConstants<float>::twoPi*f/sr;
            const float c=std::cos(w),alpha=std::sin(w)/(2.f*q),a0=1.f+alpha;
            b0=(1.f+c)*.5f/a0;b1=-(1.f+c)/a0;b2=(1.f+c)*.5f/a0;
            a1=-2.f*c/a0;a2=(1.f-alpha)/a0;z1=z2=0;
        }
        float process(float x) {
            const float y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;
            if(std::abs(z1)<1e-20f)z1=0;
            if(std::abs(z2)<1e-20f)z2=0;
            return y;
        }
    };
    std::array<Biquad,bands> modFilter{},carrierFilter{},noiseFilter{};
    Biquad clarityFilter;
    std::array<float,bands> envelope{},centres{};
    std::array<double,maxCarrierNotes> phase{};
    std::array<float,128> tbMod{},tbCarrier{},tbL{},tbR{},wetBlock{},clarityBlock{},clarityMixBlock{};
    std::vector<float> dryLeft,dryRight,wetDelay;
    mdatb::TalkBoxCore talkbox;
    mdatb::TalkBoxCore::Params talkboxParams{};
    size_t dryPos=0;
    double sampleRate=48000;
    float attack=0,release=0,mixSmooth=1,gainSmooth=.7f,noiseUnvoiced=0,clarityEnvelope=0;
    uint32_t randomState=0x9e3779b9u;
    static float noteHz(float note){return 440.f*std::pow(2.f,(note-69.f)/12.f);}
    static float softLimit(float x){
        const float a=std::abs(x),knee=.78f,span=.90f-knee;
        if(a<=knee)return x;
        const float limited=knee+span*(1.f-std::exp(-(a-knee)/span));
        return std::copysign(std::min(limited,.90f),x);
    }
    static float polyBlep(float p,float dt){
        if(p<dt){float x=p/dt;return x+x-x*x-1.f;}
        if(p>1.f-dt){float x=(p-1.f)/dt;return x*x+x+x+1.f;}
        return 0.f;
    }
    float noise(){
        randomState^=randomState<<13;randomState^=randomState>>17;randomState^=randomState<<5;
        return (float)(int32_t)randomState/2147483648.f;
    }
    float toneFor(float f,int mood,int machine)const{
        float g=1.f;
        if(mood==1)g*=f<900.f?1.18f:.86f;
        else if(mood==2)g*=f>1900.f?1.3f:1.f;
        else if(mood==3)g*=f>1500.f?.68f:1.f;
        if(machine==1)g*=.72f+1.15f*std::exp(-.5f*std::pow(std::log(f/850.f)/.42f,2.f))
                                  +.7f*std::exp(-.5f*std::pow(std::log(f/2450.f)/.36f,2.f));
        return g;
    }
public:
    void prepare(double sr,int latency){
        sampleRate=sr>0?sr:48000;envelope.fill(0);phase.fill(0);noiseUnvoiced=0;clarityEnvelope=0;
        attack=std::exp(-1.f/(.012f*(float)sampleRate));release=std::exp(-1.f/(.085f*(float)sampleRate));
        clarityFilter.setHighpass(2800.f,.707f,(float)sampleRate);
        const float lowMel=1127.f*std::log1p(80.f/700.f),highMel=1127.f*std::log1p(9000.f/700.f);
        for(int b=0;b<bands;++b){
            const float mel=lowMel+(highMel-lowMel)*((float)b+.5f)/bands;
            centres[(size_t)b]=std::clamp(700.f*(std::exp(mel/1127.f)-1.f),75.f,(float)sampleRate*.42f);
            for(auto* bank:{&modFilter,&carrierFilter,&noiseFilter})(*bank)[(size_t)b].setBandpass(centres[(size_t)b],4.4f,(float)sampleRate);
        }
        talkbox.prepare(sampleRate);
        talkboxParams.wet=1.f;talkboxParams.dry=0.f;talkboxParams.quality=.9f;talkboxParams.orderHigh=true;
        talkboxParams.unvoiced=false;talkboxParams.fricativeGainDb=-5.f;talkboxParams.lowEnd=.48f;talkbox.setParams(talkboxParams);
        const auto size=(size_t)std::max(1,latency);
        dryLeft.assign(size,0.f);dryRight.assign(size,0.f);wetDelay.assign(size,0.f);dryPos=0;
        mixSmooth=1;gainSmooth=.7f;
    }
    void process(const float* vocal,float* left,float* right,int count,const Settings& s,float detectedNote,bool voiced,bool dryMonitor,float* const* stems=nullptr,int stemOffset=0){
        const int notes=std::clamp(s.midiCount,0,maxCarrierNotes);
        const float clarity=std::clamp(s.headClarity,0.f,1.f),response=std::clamp(s.headResponse,0.f,1.f);
        const float attackMs=24.f-22.f*response,releaseMs=155.f-125.f*response;
        attack=std::exp(-1.f/(attackMs*.001f*(float)sampleRate));release=std::exp(-1.f/(releaseMs*.001f*(float)sampleRate));
        talkboxParams.quality=.68f+.25f*response;talkbox.setParams(talkboxParams);
        for(int start=0;start<count;start+=128){
            const int n=std::min(128,count-start);
            for(int i=0;i<n;++i){
                const float noteBase=voiced?detectedNote:(float)(60+s.root%12);
                float carrier=0.f,noiseSource=noise();
                clarityBlock[(size_t)i]=clarityFilter.process(vocal[start+i]);
                const float clarityMagnitude=std::abs(clarityBlock[(size_t)i]);
                const float clarityCoeff=clarityMagnitude>clarityEnvelope?attack:release;
                clarityEnvelope=clarityCoeff*clarityEnvelope+(1.f-clarityCoeff)*clarityMagnitude;
                const float clarityGate=std::clamp(clarityEnvelope*9.f,0.f,1.f);
                const float clarityWet=clarityBlock[(size_t)i]*clarity*(.08f+.92f*clarityGate)*.62f;clarityMixBlock[(size_t)i]=clarityWet;
                const int machine=s.headMachine;
                const int used=notes>0&&machine<2?notes:(machine==2?3:machine==3?4:1);
                for(int k=0;k<used;++k){
                    float note=notes>0&&machine<2?(float)s.midi[(size_t)k]:(float)nearest(noteBase,s.root,s.scale);
                    if(machine==2){constexpr int octaveOffsets[3]{-12,0,12};note+=octaveOffsets[k];}
                    else if(machine==3){constexpr int chordDegrees[4]{0,2,4,6};note=(float)degreeNote(note,chordDegrees[k],s.root,s.scale);}
                    const float hz=std::clamp(noteHz(note),20.f,(float)sampleRate*.42f),dt=hz/(float)sampleRate;
                    const size_t pi=(size_t)k;phase[pi]+=(double)dt;phase[pi]-=std::floor(phase[pi]);
                    const float p=(float)phase[pi],saw=2.f*p-1.f-polyBlep(p,dt);
                    const float square=(p<.5f?1.f:-1.f)+polyBlep(p,dt)-polyBlep(std::fmod(p+.5f,1.f),dt);
                    carrier+=.64f*saw+.22f*square+.14f*std::sin(p*juce::MathConstants<float>::twoPi);
                }
                carrier/=std::sqrt((float)used);tbMod[(size_t)i]=vocal[start+i];
                float high=0,low=0,wet=0;
                for(int b=0;b<bands;++b){
                    const size_t bi=(size_t)b;
                    const float mod=modFilter[bi].process(vocal[start+i]);
                    const float level=std::abs(mod);float& env=envelope[bi];const float c=level>env?attack:release;env=c*env+(1.f-c)*level;
                    if(centres[bi]>2600.f)high+=env;else if(centres[bi]<1400.f)low+=env;
                    if(s.headMachine==0||s.headMachine>=2){
                        const float car=carrierFilter[bi].process(carrier),nz=noiseFilter[bi].process(noiseSource);
                        const float noiseMix=centres[bi]>2600.f?noiseUnvoiced*(.08f+.92f*clarity):0.f;
                        wet+=(car*(1.f-noiseMix)+nz*noiseMix)*env*toneFor(centres[bi],s.headMood,0);
                    }
                }
                const float ratio=high/(high+low+1e-8f);
                const float target=juce::jlimit(0.f,1.f,(ratio-.20f)*4.5f);
                noiseUnvoiced+=.015f*(target-noiseUnvoiced);
                if(s.headMachine==0)wetBlock[(size_t)i]=.72f*std::tanh(wet*4.f)+clarityWet;
                else if(s.headMachine>=2){
                    const float robotic=machine==2?.82f:machine==3?.68f:0.f;
                    const float natural=machine==3?.24f:0.f;
                    wetBlock[(size_t)i]=robotic*std::tanh(wet*4.5f)+natural*vocal[start+i]+clarityWet;
                }else tbCarrier[(size_t)i]=carrier+noiseSource*noiseUnvoiced*.24f;
            }
            if(s.headMachine==1)talkbox.process(tbMod.data(),tbCarrier.data(),tbL.data(),tbR.data(),n);
            for(int i=0;i<n;++i){
                const size_t delayIndex=dryPos;
                const float inL=left[start+i],inR=right[start+i],dryL=dryLeft[delayIndex],dryR=dryRight[delayIndex];
                dryLeft[delayIndex]=inL;dryRight[delayIndex]=inR;
                float wet=s.headMachine==1?.72f*std::tanh(tbL[(size_t)i]*.9f)+clarityMixBlock[(size_t)i]:wetBlock[(size_t)i];
                wet*=toneFor(1100.f,s.headMood,s.headMachine==1?1:0);
                const float delayedWet=wetDelay[delayIndex];wetDelay[delayIndex]=wet;
                if(++dryPos>=dryLeft.size())dryPos=0;
                mixSmooth+=.002f*(std::clamp(s.headMix,0.f,1.f)-mixSmooth);gainSmooth+=.002f*(s.gain-gainSmooth);
                const float out=dryMonitor?dryL:(dryL*(1.f-mixSmooth)+delayedWet*mixSmooth)*gainSmooth;
                const float outR=dryMonitor?dryR:(dryR*(1.f-mixSmooth)+delayedWet*mixSmooth)*gainSmooth;
                left[start+i]=std::isfinite(out)?softLimit(out):0.f;
                right[start+i]=std::isfinite(outR)?softLimit(outR):0.f;
                if(stems){stems[0][stemOffset+start+i]=delayedWet*mixSmooth;stems[1][stemOffset+start+i]=delayedWet*mixSmooth;for(int v=1;v<voices;++v){stems[v*2][stemOffset+start+i]=0.f;stems[v*2+1][stemOffset+start+i]=0.f;}}
            }
        }
    }
};
inline bool voiceAudible(const Settings& s,int index){
    if(index<0 || index>=s.count || index>=voices || s.voice[(size_t)index].mute)return false;
    bool anySolo=false;for(int v=0;v<std::min(voices,s.count);++v)anySolo|=s.voice[(size_t)v].solo;
    return !anySolo || s.voice[(size_t)index].solo;
}
class Engine {
    std::array<signalsmith::stretch::SignalsmithStretch<float>,voices> shifters;
    std::array<std::array<float,128>,voices> shifted{};
    std::array<std::vector<float>,voices> delay;
    std::array<int,voices> pos{};
    std::array<bool,voices> running{};
    std::array<float,voices> smoothShift{}, phase{},smoothLevel{},smoothPan{},smoothDelay{};
    std::array<float,128> mono{};
    std::array<std::vector<float>,2> dryDelay;
    int dryPos=0,lat=0;
    double sr=48000;
    juce::Reverb reverb;
    TalkingHeadDSP talking;
    float mixSmooth=1,gainSmooth=.7f;
public:
    PitchTracker pitch;
    std::atomic<float> detectedNote{60}, pitchConfidence{0};
    std::atomic<float> inputLevel{0};
    int latency()const {return lat;}
    void prepare(double sampleRate) {
        sr=sampleRate>0?sampleRate:48000;pitch.prepare(sr);
        for(int v=0;v<voices;++v) {
            // Fixed quality/latency across presets and snapshot morphs.
            int window=juce::nextPowerOfTwo((int)(sr*.16));
            shifters[(size_t)v].configure(1,window,window/8,true);
            shifters[(size_t)v].reset();
            lat=shifters[(size_t)v].inputLatency()+shifters[(size_t)v].outputLatency();
            delay[(size_t)v].assign((size_t)(sr*.16)+256,0);pos[(size_t)v]=0;running[(size_t)v]=false;
            smoothShift[(size_t)v]=0;phase[(size_t)v]=v*.618f;smoothLevel[(size_t)v]=0;smoothPan[(size_t)v]=0;smoothDelay[(size_t)v]=0;
        }
        for(auto& d:dryDelay)d.assign((size_t)lat+1,0);
        talking.prepare(sr,lat);
        dryPos=0;mixSmooth=1;gainSmooth=.7f;reverb.setSampleRate(sr);reverb.reset();
    }
    // Optional stems: 48 channels, stereo per voice. Caller preallocates and clears.
    void process(float* left,float* right,int count,const Settings& s,float* const* stems=nullptr,const float* const* voiceInputs=nullptr,bool dryMonitor=false) {
        // Meter the incoming signal for the Talking Head UI. This value is
        // display-only and is never fed back into the DSP path.
        if(count>0){
            double energy=0;for(int i=0;i<count;++i){const float monoInput=.5f*(left[i]+right[i]);energy+=(double)monoInput*monoInput;}
            inputLevel.store((float)std::sqrt(energy/count),std::memory_order_relaxed);
        }
        if(false){ // Retained legacy choir renderer is unreachable; Talking Head machines share the dedicated vocal reactor below.
            
            Settings selected=s;selected.headMode=0;selected.mode=0;selected.headMachine=0;
            selected.mix=s.headMachine==2?std::clamp(s.headMix,0.f,1.f):std::clamp(s.headMix,0.f,1.f)*.82f;selected.gain=s.gain;selected.correction=1;
            selected.space=s.headMachine==2?.04f:.18f;selected.width=1;selected.formantLock=true;
            selected.detune=s.headMachine==2?7.f:4.f;selected.vibrato=s.headMachine==2?5.f:2.5f;
            if(s.headMood==1){selected.detune*=.55f;selected.vibrato*=.6f;}
            else if(s.headMood==2){selected.detune*=1.25f;selected.vibrato*=1.25f;}
            else if(s.headMood==3){selected.detune*=.7f;selected.vibrato*=.75f;}
            selected.human=s.headMachine==2?.35f:19.f;selected.weird=s.headMachine==2?.12f:0.f;
            selected.glide=s.headMachine==2?4.f+(1.f-s.headResponse)*58.f:34.f+(1.f-s.headResponse)*36.f;
            for(auto& v:selected.voice){v.level=0;v.mute=false;v.solo=false;v.degree=0;v.pan=0;v.formant=0;v.delay=0;}
            if(s.headMachine==2){
                selected.count=7;selected.space=.06f;selected.width=.92f;selected.detune=1.2f;selected.vibrato=.7f;
                const int degrees[7]{0,-3,-2,-1,1,2,3};
                const float levels[7]{.62f,.28f,.24f,.22f,.22f,.24f,.28f};
                const float pans[7]{0,-.76f,.76f,-.48f,.48f,-.64f,.64f};
                for(int v=0;v<7;++v){auto& voice=selected.voice[(size_t)v];voice.degree=degrees[v];voice.level=levels[v];voice.pan=pans[v];voice.delay=(float)(v?1+v*1.4f:0);voice.formant=(v%2?-.45f:.45f)+(s.headMood==1?-.8f:s.headMood==2?1.1f:s.headMood==3?-1.25f:0.f)+(s.headClarity-.58f)*3.f;}
            }else{
                selected.mix=std::clamp(s.headMix,0.f,1.f)*.72f;selected.count=4;selected.space=.2f;selected.width=.98f;selected.detune=4.5f;selected.vibrato=2.6f;selected.human=23.f;
                const int degrees[4]{2,4,6,8};
                const float pans[4]{-.82f,.82f,-.38f,.38f};
                const float levels[4]{.43f,.37f,.32f,.27f};
                for(int v=0;v<4;++v){auto& voice=selected.voice[(size_t)v];voice.degree=degrees[v];voice.level=levels[v];voice.pan=pans[v];voice.delay=(float)(9+v*13);voice.formant=(v%2?1.6f:-1.6f)+(s.headMood==1?-1.f:s.headMood==2?1.5f:s.headMood==3?-2.f:0.f)+(s.headClarity-.58f)*3.f;}
            }
            process(left,right,count,selected,stems,voiceInputs,dryMonitor);return;
        }
        std::array<bool,voices> audible{};for(int v=0;v<voices;++v)audible[(size_t)v]=voiceAudible(s,v);
        juce::Reverb::Parameters rp;rp.roomSize=.72f;rp.damping=.6f;rp.wetLevel=s.space*.32f;rp.dryLevel=1;rp.width=1;reverb.setParameters(rp);
        for(int start=0;start<count;start+=128) {
            int n=std::min(128,count-start);
            for(int i=0;i<n;++i) {mono[(size_t)i]=.5f*(left[start+i]+right[start+i]);pitch.push(mono[(size_t)i]);}
            detectedNote.store(pitch.note,std::memory_order_relaxed);pitchConfidence.store(pitch.confidence,std::memory_order_relaxed);
            if(s.headMode==1){talking.process(mono.data(),left+start,right+start,n,s,pitch.note,pitch.voiced,dryMonitor,stems,start);continue;}
            for(int v=0;v<voices;++v) {
                bool needed=v<s.count||smoothLevel[(size_t)v]>1e-5f;
                if(!needed){shifted[(size_t)v].fill(0);if(running[(size_t)v]){shifters[(size_t)v].reset();std::fill(delay[(size_t)v].begin(),delay[(size_t)v].end(),0.f);running[(size_t)v]=false;}continue;}
                running[(size_t)v]=true;
                const auto& vs=s.voice[(size_t)v];
                float target=pitch.note;
                if(s.mode==1) {
                    if(s.midiCount>0) target=(float)s.midi[(size_t)(v%s.midiCount)];
                } else if(s.mode==2) target=pitch.note+vs.degree;
                else {
                    float scaleTarget=(float)degreeNote(pitch.note,vs.degree,s.root,s.scale);
                    // Preserve expression at low correction; 100% lands on the selected scale.
                    float sourceSnap=(float)nearest(pitch.note,s.root,s.scale);
                    target=scaleTarget+(1-s.correction)*(pitch.note-sourceSnap);
                }
                phase[(size_t)v]+=(float)(n/sr)*(4.7f+.13f*v);
                phase[(size_t)v]-=std::floor(phase[(size_t)v]);
                float wave=std::sin(phase[(size_t)v]*juce::MathConstants<float>::twoPi);
                float cents=s.detune*((v%2?1.f:-1.f)*(.35f+.65f*(v%8)/7.f))+s.vibrato*wave;
                float desired=voiceInputs?0.f:std::clamp(target-pitch.note+cents*.01f,-24.f,24.f);
                if(!pitch.voiced) desired=smoothShift[(size_t)v];
                float coeff=1-std::exp(-(float)n/((float)sr*std::max(.005f,s.glide*.001f)));
                smoothShift[(size_t)v]+=coeff*(desired-smoothShift[(size_t)v]);
                shifters[(size_t)v].setTransposeSemitones(smoothShift[(size_t)v]);
                shifters[(size_t)v].setFormantSemitones(vs.formant+s.weird*wave*9,s.formantLock);
                shifters[(size_t)v].setFormantBase(440*std::pow(2.f,(pitch.note-69)/12)/(float)sr);
                const float* in[1]{voiceInputs?voiceInputs[v]+start:mono.data()};float* out[1]{shifted[(size_t)v].data()};
                shifters[(size_t)v].process(in,n,out,n);
            }
            for(int i=0;i<n;++i) {
                float dl=dryDelay[0][(size_t)dryPos],dr=dryDelay[1][(size_t)dryPos];
                dryDelay[0][(size_t)dryPos]=left[start+i];dryDelay[1][(size_t)dryPos]=right[start+i];dryPos=(dryPos+1)%lat;
                float wl=0,wr=0, norm=0;
                for(int v=0;v<voices;++v)norm+=smoothLevel[(size_t)v]*smoothLevel[(size_t)v];
                norm=1/std::sqrt(std::max(1.f,norm));
                for(int v=0;v<voices;++v) {
                    const auto& vs=s.voice[(size_t)v];auto& d=delay[(size_t)v];int& p=pos[(size_t)v];
                    d[(size_t)p]=shifted[(size_t)v][(size_t)i];
                    float ms=vs.delay+s.human*(.1f+.9f*(v%8)/7.f);
                    smoothDelay[(size_t)v]+=.001f*(ms-smoothDelay[(size_t)v]);
                    float offset=std::clamp(smoothDelay[(size_t)v]*(float)sr*.001f,0.f,(float)d.size()-2);
                    float read=(float)p-offset;while(read<0)read+=(float)d.size();
                    int a=(int)read;float frac=read-a;
                    float val=d[(size_t)a]+frac*(d[(size_t)((a+1)%(int)d.size())]-d[(size_t)a]);p=(p+1)%(int)d.size();
                    const float targetLevel=audible[(size_t)v]?vs.level:0;
                    smoothLevel[(size_t)v]+=.002f*(targetLevel-smoothLevel[(size_t)v]);
                    smoothPan[(size_t)v]+=.002f*(vs.pan*s.width-smoothPan[(size_t)v]);
                    val*=smoothLevel[(size_t)v]*norm;
                    // Bounded nonlinear texture; wet-only, no feedback loop.
                    val=(1-s.weird)*val+s.weird*std::tanh(val*(1+8*s.weird));
                    float angle=(smoothPan[(size_t)v]+1)*juce::MathConstants<float>::pi*.25f;
                    float l=val*std::cos(angle),r=val*std::sin(angle);wl+=l;wr+=r;
                    if(stems) {stems[v*2][start+i]=l;stems[v*2+1][start+i]=r;}
                }
                reverb.processStereo(&wl,&wr,1);
                mixSmooth+=.002f*(s.mix-mixSmooth);gainSmooth+=.002f*(s.gain-gainSmooth);
                float l=dryMonitor?dl:(dl*(1-mixSmooth)+wl*mixSmooth)*gainSmooth;
                float r=dryMonitor?dr:(dr*(1-mixSmooth)+wr*mixSmooth)*gainSmooth;
                left[start+i]=std::isfinite(l)?(dryMonitor?l:std::clamp(l,-1.f,1.f)):0;
                right[start+i]=std::isfinite(r)?(dryMonitor?r:std::clamp(r,-1.f,1.f)):0;
            }
        }
    }
};
}
