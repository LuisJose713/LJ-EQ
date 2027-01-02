#include <ljeq/hifi_multichannel.hpp>
#include <ljeq/hifi_profile.hpp>
#include <ljeq/hifi_storage.hpp>
#include <ljeq/hifi_compare.hpp>
#include <ljeq/hifi_channel_editor.hpp>
#include <ljeq/hifi_workspace.hpp>
#include <chrono>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <iostream>
using namespace ljeq::hifi;
void check(bool b){if(!b)throw std::runtime_error("Hi-Fi regression");}
namespace {
namespace fs=std::filesystem;
constexpr unsigned rate=48000;

// Keep unrelated configurations in separate call frames. A single test
// frame used to retain six-channel snapshots and four complete workspaces
// at once, even when the compiler did not reuse their storage.
void check_layouts(Engine* e){
    for(unsigned rate:{44100u,48000u,96000u,192000u})for(unsigned m=0;m<6;++m){
        auto c=defaults(static_cast<Mode>(m));check(!e->configure(rate,c,false));check(e->configure(rate,c,true));
        check(e->channels()==c.outputs);
        std::array<float,2> in{.1f,.05f};std::array<float,6> out{};
        for(unsigned i=0;i<rate/2;++i)check(e->process(in,out,1));
        const auto [main_count,sub_count]=layouts[m];
        if(sub_count){check(std::abs(out[c.channels[sub1].slot]-.075*std::pow(10.,-.3))<.0001);if(sub_count==2)check(out[c.channels[sub2].slot]==out[c.channels[sub1].slot]);}
        else {check(out[0]==in[0]&&out[1]==in[1]);if(main_count==4)check(std::abs(out[2]-.1*std::pow(10.,-.3))<.0001);}
        auto bad=c;bad.channels[front_r].slot=bad.channels[front_l].slot;check(!e->configure(rate,bad,true));
        check(e->channels()==c.outputs);check(!e->process(in,std::span(out).first(1),1));
        check(!e->process(out,out,1));
    }
    auto c=defaults(Mode::quad_dual);c.channels[sub2].invert=true;c.channels[sub2].delay_ms=10;
    check(e->configure(48000,c,true));std::array<float,2> in{.2f,.2f};std::array<float,6> out{};
    for(unsigned i=0;i<480;++i){check(e->process(in,out,1));check(out[5]==0);}
    for(unsigned i=0;i<48000;++i)check(e->process(in,out,1));
    check(std::abs(out[4]+out[5])<.0001&&out[4]>.09);
    c=defaults(Mode::quad);check(e->configure(48000,c,true));in={16,8};check(e->process(in,out,1));
    check(std::abs(out[0])<=.891251&&std::abs(out[0]-2*out[1])<.0001);
    in={NAN,INFINITY};check(e->process(in,out,1));check(out[0]==0&&out[1]==0);
}

void check_channel_filters(Engine* e){
    std::array<float,2> in{};
    std::array<float,6> out{};
    // Verify all 96 independent filters on actual routed PCM. Each band is
    // excited at its own configured centre; the other five channels must
    // retain the flat reference, including the other subwoofer.
    auto baseline=std::make_unique<Engine>();
    auto flat=defaults(Mode::quad_dual);
    std::array<float,6> reference{};
    for(unsigned role=0;role<6;++role)for(unsigned band=0;band<16;++band){
        auto edited=flat;
        const double hz=role>=sub1?40.+band*6:300.+band*120;
        auto& b=edited.channels[role].eq.bands[band];b.hz=hz;b.gain=-6;
        check(e->configure(rate,edited,true)&&baseline->configure(rate,flat,true));
        std::array<double,6> sum{},ref{};
        for(unsigned i=0;i<24000;++i){
            const float sample=.02f*std::sin(2*std::numbers::pi*hz*i/rate);
            in={sample,sample};check(e->process(in,out,1)&&baseline->process(in,reference,1));
            if(i>=16000)for(unsigned ch=0;ch<6;++ch){sum[ch]+=double(out[ch])*out[ch];ref[ch]+=double(reference[ch])*reference[ch];}
        }
        for(unsigned ch=0;ch<6;++ch){
            check(ref[ch]>0);
            check(std::abs(10*std::log10(sum[ch]/ref[ch])-(ch==flat.channels[role].slot?-6.:0.))<.12);
        }
    }
    auto bad=flat;bad.channels[sub2].eq.bands[15].q=-1;
    check(!e->configure(rate,bad,true)&&e->channels()==6);
    bad=flat;bad.channels[front_l].eq.count=15;check(!e->configure(rate,bad,true));
    // Live snapshots preserve unrelated output state, reject invalid or old
    // revisions, and only acknowledge after crossfade and output delay.
    auto live=flat;live.channels[front_l].delay_ms=10;
    check(e->configure(rate,live,true));
    std::array<ljeq::Settings,6> edits{};
    for(unsigned i=0;i<6;++i)edits[i]=live.channels[i].eq;
    in={.1f,.05f};
    for(unsigned i=0;i<24000;++i)check(e->process(in,out,1));
    edits[front_l].preamp=-6;
    check(e->submit_eq(edits,1)&&!e->submit_eq(edits,1));
    check(e->process(in,out,0)&&e->processed_revision()==0);
    for(unsigned i=0;i<7200;++i){check(e->process(in,out,1));check(e->processed_revision()==0);}
    for(unsigned i=0;i<481;++i)check(e->process(in,out,1));
    check(e->processed_revision()==1);
    for(uint64_t rev=2;rev<=501;++rev){edits[sub2].preamp=rev==501?-12:-3;check(e->submit_eq(edits,rev));}
    auto rejected=edits;rejected[sub2].bands[15].q=0;check(!e->submit_eq(rejected,502));
    for(unsigned i=0;i<24000;++i){check(e->process(in,out,1));for(float v:out)check(std::isfinite(v));}
    check(e->processed_revision()==501);
    check(std::abs(out[5]/out[4]-std::pow(10.,-.6))<.0001);
    check(!e->submit_eq(edits,500));
    check(e->configure(rate,flat,true)&&e->processed_revision()==0);
}

void check_crossover_and_bass(Engine* e){
    std::array<float,2> in{};
    std::array<float,6> out{};
    // Verify actual crossover magnitude and phase reconstruction.
    for(unsigned fs:{44100u,48000u,96000u,192000u})for(unsigned slope:{24u,48u}){
        HiFiCrossover cross;check(cross.configure(fs,80,slope));
        for(double hz:{40.,80.,160.}){
            check(cross.configure(fs,80,slope));
            double a=0,b=0,total=0,ref=0;
            for(unsigned i=0;i<fs;++i){
                double x=std::sin(2*std::numbers::pi*hz*i/fs);auto s=cross.process(x,0);
                if(i>=fs/2){a+=s.bass[0]*s.bass[0];b+=s.main[0]*s.main[0];total+=std::pow(s.bass[0]+s.main[0],2);ref+=x*x;}
                check(s.bass[1]==0&&s.main[1]==0);
            }
            check(std::abs(10*std::log10(total/ref))<.03);
            if(hz==80)check(std::abs(10*std::log10(a/ref)+6.0206)<.03&&std::abs(10*std::log10(b/ref)+6.0206)<.03);
            if(hz==160)check(10*std::log10(a/ref)<(slope==24?-24.:-48.));
            if(hz==40)check(10*std::log10(b/ref)<(slope==24?-24.:-48.));
        }
        check(!cross.configure(fs,80,12));
    }
    auto aligned=defaults(Mode::quad_dual);
    check(align_distances(aligned,{2,3,4,5,6,7}));
    check(std::abs(aligned.channels[0].delay_ms-5000./343.)<1e-8&&aligned.channels[5].delay_ms==0);
    auto prior=aligned;check(!align_distances(aligned,{NAN,3,4,5,6,7}));
    check(aligned.channels[0].delay_ms==prior.channels[0].delay_ms);
    aligned.crossover_slope=48;check(e->configure(rate,aligned,true));
    MeterReading meter{};check(!e->read_meter(meter));
    in={.1f,.05f};
    for(unsigned i=0;i<24000;++i)check(e->process(in,out,1));
    check(e->read_meter(meter)&&meter.outputs==6&&meter.frames==24000);
    for(unsigned i=0;i<6;++i)check(std::abs(meter.peak[i]-std::abs(out[i]))<1e-6&&std::abs(meter.rms[i]-std::abs(out[i]))<1e-6);
    aligned.crossover_slope=12;check(!e->configure(rate,aligned,true)&&e->channels()==6);
    check(e->configure(rate,defaults(Mode::stereo),true)&&!e->read_meter(meter));
    // Measure the actual all-pass transfer at its reference frequency.
    for(unsigned fs:{44100u,48000u,96000u,192000u})for(double degrees:{0.,45.,90.,135.,180.}){
        BassPhase p;check(p.configure(fs,80,degrees));
        double sin_sum=0,cos_sum=0,energy=0,ref=0;
        for(unsigned i=0;i<fs;++i){
            const double t=2*std::numbers::pi*80*i/fs,x=std::sin(t),y=p.process(x);
            if(i>=fs/2){sin_sum+=y*x;cos_sum+=y*std::cos(t);energy+=y*y;ref+=x*x;}
        }
        check(std::abs(energy/ref-1)<.0001);
        check(std::abs(sin_sum/ref-std::cos(degrees*std::numbers::pi/180))<.001);
        check(std::abs(cos_sum/ref+std::sin(degrees*std::numbers::pi/180))<.001);
    }
    Subsonic subsonic;check(subsonic.configure(rate,20));
    double sum=0,ref=0;
    for(unsigned i=0;i<rate;++i){double x=std::sin(2*std::numbers::pi*5*i/rate),y=subsonic.process(x);if(i>=rate/2){sum+=y*y;ref+=x*x;}}
    check(10*std::log10(sum/ref)<-24);
    auto dual=defaults(Mode::quad_dual);dual.bass_feed=BassFeed::stereo_pair;
    check(e->configure(rate,dual,true));in={.2f,0};
    for(unsigned i=0;i<rate/2;++i)check(e->process(in,out,1));
    check(out[4]>.09&&out[5]==0);
    dual.bass_phase_deg[0]=180;
    check(e->configure(rate,dual,true));
    for(unsigned i=0;i<rate/2;++i)check(e->process(in,out,1));
    check(out[4]<-.09&&out[5]==0);
    dual.bass_phase_deg[0]=NAN;check(!e->configure(rate,dual,true));
    auto single=defaults(Mode::stereo_sub);single.bass_feed=BassFeed::stereo_pair;
    check(!e->configure(rate,single,true));
    for(unsigned m=0;m<6;++m)for(unsigned p=0;p<4;++p){
        Config preset{};check(listening_preset(static_cast<Mode>(m),static_cast<ListeningPreset>(p),preset));
        check(e->configure(rate,preset,true));
    }
}

void check_mixer(Engine* e){
    const auto flat=defaults(Mode::quad_dual);
    std::array<float,2> in{};
    std::array<float,6> out{};
    // Live mixer, independent of EQ revisions. Logical roles are independent
    // of physical slot order; mute wins over solo, including muted solo.
    auto mix=defaults(Mode::quad);
    mix.channels[front_l].slot=1;mix.channels[front_r].slot=0;
    check(e->configure(rate,mix,true));in={.1f,.05f};
    check(e->process(in,out,1)&&out[1]==in[0]&&out[0]==in[1]);
    MixerSettings faders{};faders.solo_mask=1u<<rear_l;
    check(e->submit_mixer(faders,1)&&!e->submit_mixer(faders,1));
    check(e->process(in,out,0)&&e->mixer_revision()==0);
    for(unsigned i=0;i<rate/50-1;++i){check(e->process(in,out,1));check(e->mixer_revision()==0);}
    check(e->process(in,out,1)&&e->mixer_revision()==1);
    check(out[0]==0&&out[1]==0&&out[3]==0&&out[2]>.04);
    faders.mute_mask=faders.solo_mask;check(e->submit_mixer(faders,2));
    for(unsigned i=0;i<rate/50;++i)check(e->process(in,out,1));
    for(unsigned i=0;i<4;++i)check(out[i]==0);
    faders={};faders.master_db=-6;faders.fader_db[front_r]=-6;
    for(uint64_t rev=3;rev<=503;++rev)check(e->submit_mixer(faders,rev));
    auto invalid_mixer=faders;invalid_mixer.solo_mask=1u<<sub2;
    check(!e->submit_mixer(invalid_mixer,504));
    invalid_mixer=faders;invalid_mixer.master_db=NAN;check(!e->submit_mixer(invalid_mixer,504));
    for(unsigned i=0;i<rate/50;++i)check(e->process(in,out,1));
    check(e->mixer_revision()==503&&std::abs(out[1]-.1*std::pow(10.,-.3))<1e-6);
    check(std::abs(out[0]-.05*std::pow(10.,-.6))<1e-6);
    faders.master_mute=true;check(e->submit_mixer(faders,504));
    for(unsigned i=0;i<rate/50;++i)check(e->process(in,out,1));
    for(unsigned i=0;i<4;++i)check(out[i]==0);
    check(e->configure(rate,flat,true)&&e->mixer_revision()==0);
    MixerSettings subs_only{};subs_only.solo_mask=1u<<sub2;subs_only.fader_db[sub2]=-6;
    check(e->submit_mixer(subs_only,1));in={.1f,.1f};
    for(unsigned i=0;i<rate/2;++i)check(e->process(in,out,1));
    check(out[5]>.02&&out[5]<.03);
    for(unsigned i=0;i<5;++i)check(out[i]==0);
}

void check_master(Engine* e){
    const auto flat=defaults(Mode::quad_dual);
    auto baseline=std::make_unique<Engine>();
    std::array<float,2> in{};
    std::array<float,6> out{},reference{};
    // Master is before crossover; identical coefficients but independent
    // histories for left and right. Channel-only submissions keep master.
    auto master_config=defaults(Mode::quad_dual);
    master_config.master_eq.preamp=-6;
    check(e->configure(rate,master_config,true)&&baseline->configure(rate,flat,true));
    in={.1f,.05f};
    for(unsigned i=0;i<rate/2;++i){check(e->process(in,out,1)&&baseline->process(in,reference,1));}
    check(std::abs(out[4]/reference[4]-std::pow(10.,-.3))<.0001);
    auto full=eq_settings(master_config);
    check(group_band_gain(full,master_config,(1u<<front_l)|(1u<<front_r),5,-3));
    check(full.channels[front_l].bands[5].gain==-3&&full.channels[front_r].bands[5].gain==-3&&full.channels[sub1].bands[5].gain==0);
    check(!group_band_gain(full,master_config,64,5,-6));
    check(!group_band_gain(full,master_config,1,16,-6));
    check(!group_band_gain(full,defaults(Mode::stereo),1u<<sub2,5,-6));
    full.master.preamp=-12;
    check(e->submit_eq(full,1));
    auto invalid_full=full;invalid_full.master.bands[0].q=0;
    check(!e->submit_eq(invalid_full,2));
    for(unsigned i=0;i<rate/2;++i)check(e->process(in,out,1));
    check(e->processed_revision()==1&&std::abs(out[4]/reference[4]-std::pow(10.,-.6))<.0001);
    check(e->submit_eq(full.channels,2));
    for(unsigned i=0;i<rate/2;++i)check(e->process(in,out,1));
    check(e->processed_revision()==2&&std::abs(out[4]/reference[4]-std::pow(10.,-.6))<.0001);
    // Measure all sixteen master bands, both stereo histories, before
    // bass splitting. Low amplitude prevents limiter from masking response.
    auto stereo=defaults(Mode::stereo);
    for(unsigned band=0;band<16;++band){
        auto edited=stereo;const double hz=200.+band*100;
        edited.master_eq.bands[band].hz=hz;edited.master_eq.bands[band].gain=-6;
        check(e->configure(rate,edited,true));
        double left_energy=0,right_energy=0,source=0;
        for(unsigned i=0;i<12000;++i){
            const float x=.02f*std::sin(2*std::numbers::pi*hz*i/rate);
            in={x,x*.5f};check(e->process(in,out,1));
            if(i>=8000){left_energy+=double(out[0])*out[0];right_energy+=double(out[1])*out[1];source+=double(x)*x;}
        }
        check(std::abs(10*std::log10(left_energy/source)+6)<.12);
        check(std::abs(10*std::log10(right_energy/(source*.25))+6)<.12);
    }
}

void check_matrix(Engine* e){
    std::array<float,2> in{};
    std::array<float,6> out{};
    // Explicit matrix routing, without defeating the crossover.
    auto matrix_config=defaults(Mode::quad);
    enable_matrix(matrix_config);
    matrix_config.matrix[front_l]={0,1};matrix_config.matrix[front_r]={1,0};
    matrix_config.matrix[rear_l]={.5,.5};matrix_config.matrix[rear_r]={.5,-.5};
    check(e->configure(rate,matrix_config,true));in={.2f,.1f};
    check(e->process(in,out,1));
    check(std::abs(out[0]-.1)<1e-6&&std::abs(out[1]-.2)<1e-6);
    check(std::abs(out[2]-.15)<1e-6&&std::abs(out[3]-.05)<1e-6);
    auto invalid_matrix=matrix_config;invalid_matrix.matrix[front_l]={1,1};
    check(!e->configure(rate,invalid_matrix,true));
    invalid_matrix=matrix_config;invalid_matrix.matrix[sub2]={1,0};
    check(!e->configure(rate,invalid_matrix,true));
    auto bass_matrix=defaults(Mode::quad_dual);enable_matrix(bass_matrix);
    bass_matrix.matrix[sub1]={1,0};bass_matrix.matrix[sub2]={0,1};
    check(e->configure(rate,bass_matrix,true));in={.2f,0};
    for(unsigned i=0;i<rate/2;++i)check(e->process(in,out,1));
    check(out[4]>.09&&out[5]==0);
}

void check_profiles(const fs::path& root){
    // Profile format is bounded, versioned and lossless for accepted values.
    for(unsigned m=0;m<6;++m){
        auto profile=defaults(static_cast<Mode>(m));enable_matrix(profile);
        profile.master_eq.bands[0].gain=-3.125;
        profile.mixer.master_db=-7;profile.channels[front_l].delay_ms=2.25;
        profile.channels[front_l].eq.bands[15].gain=1.25;
        std::string encoded,roundtrip;Config decoded{};
        check(encode_profile(profile,rate,encoded)&&decode_profile(encoded,rate,decoded));
        check(encode_profile(decoded,rate,roundtrip)&&encoded==roundtrip);
        check(!decode_profile(encoded+"garbage",rate,decoded));
        check(!decode_profile(encoded.substr(0,encoded.size()/2),rate,decoded));
        check(!decode_profile(std::string(profile_limit+1,'x'),rate,decoded));
        check(!decode_profile("LJEQ-HIFI 999",rate,decoded));
        check(encode_profile(decoded,rate,roundtrip)&&encoded==roundtrip);
    }
    const auto path=root/"system.ljeqhifi";
    Config saved=defaults(Mode::quad_dual),loaded{};
    check(recover_hifi_profile(path,rate,loaded)==RecoveryState::missing);
    check(save_hifi_profile(path,rate,saved));
    saved.master_eq.preamp=-3;check(save_hifi_profile(path,rate,saved));
    check(save_hifi_profile(path,rate,saved));
    check(recover_hifi_profile(path,rate,loaded)==RecoveryState::primary&&loaded.master_eq.preamp==-3);
    check(recover_hifi_profile(hifi_backup(path),rate,loaded)==RecoveryState::primary&&loaded.master_eq.preamp==0);
    {std::ofstream damaged(path,std::ios::binary|std::ios::trunc);damaged<<"future or damaged format";check(bool(damaged));}
    check(recover_hifi_profile(path,rate,loaded)==RecoveryState::backup&&loaded.master_eq.preamp==0);
    check(!save_hifi_profile(path,rate,saved));
    std::string original;check(storage_detail::read(path,original)==FileState::valid&&original=="future or damaged format");
    check(save_hifi_profile(root/"recovered.ljeqhifi",rate,loaded));
    const auto blocked=root/"directory.ljeqhifi";check(fs::create_directory(blocked));
    check(!save_hifi_profile(blocked,rate,saved));
#ifndef _WIN32
    const auto link=root/"link.ljeqhifi";fs::create_symlink(path,link);
    check(recover_hifi_profile(link,rate,loaded)==RecoveryState::blocked);
    check(!save_hifi_profile(link,rate,saved));
#endif
}

void check_comparison(Engine* e){
    std::array<float,2> in{};
    std::array<float,6> out{};
    // A/B compares EQ only, preserving faders, speaker mapping and safety.
    auto compare_config=defaults(Mode::quad);
    compare_config.mixer.master_db=-6;
    compare_config.channels[front_l].slot=1;compare_config.channels[front_r].slot=0;
    check(e->configure(rate,compare_config,true));
    EqComparison compare;
    auto a=eq_settings(compare_config),b=a;
    b.channels[front_l].preamp=-6;
    check(compare.bind(*e,a)&&compare.status()==CompareStatus::idle);
    check(compare.store(CompareSlot::b,b));
    auto invalid_b=b;invalid_b.master.bands[0].q=0;
    check(!compare.store(CompareSlot::b,invalid_b));
    check(compare.select(CompareSlot::b)&&compare.status()==CompareStatus::pending);
    in={.1f,.05f};
    for(unsigned i=0;i<rate/2;++i)check(e->process(in,out,1));
    check(compare.status()==CompareStatus::applied);
    check(std::abs(out[1]-.1*std::pow(10.,-.6))<1e-6);
    check(std::abs(out[0]-.05*std::pow(10.,-.3))<1e-6);
    check(compare.select(CompareSlot::a));
    for(unsigned i=0;i<rate/2;++i)check(e->process(in,out,1));
    check(compare.status()==CompareStatus::applied&&std::abs(out[1]-.1*std::pow(10.,-.3))<1e-6);
    check(e->submit_eq(b,e->accepted_eq_revision()+1));
    check(compare.status()==CompareStatus::superseded);
    check(e->configure(rate,defaults(Mode::stereo),true));
    check(compare.status()==CompareStatus::unavailable&&!compare.select(CompareSlot::b));
    compare.unbind();
}

void check_edits(Engine* e,const fs::path& root){
    std::array<float,2> in{};
    std::array<float,6> out{};
    Config loaded{};
    // Navigation is read-only. Rapid independent edits must compose from
    // the latest accepted state even before the audio thread drains updates.
    auto isolated=defaults(Mode::quad_dual);
    isolated.channels[front_r].eq.preamp=-3;
    isolated.channels[sub2].eq.preamp=-9;
    check(e->configure(rate,isolated,true));
    ChannelEditor editor;check(editor.bind(*e));
    ljeq::Settings inspected{};uint64_t edit_revision=0;
    for(unsigned i=0;i<7;++i){check(editor.select(i)&&editor.inspect(inspected,edit_revision));check(edit_revision==0);}
    check(e->accepted_eq_revision()==0&&e->mixer_revision()==0);
    check(editor.select(front_l)&&editor.inspect(inspected,edit_revision));
    auto left_band=inspected.bands[4];left_band.gain=-5;
    check(editor.set_band(front_l,edit_revision,4,left_band));
    check(editor.select(sub2)&&editor.inspect(inspected,edit_revision));
    check(edit_revision==1&&inspected.preamp==-9);
    auto sub_band=inspected.bands[7];sub_band.gain=-4;
    check(editor.set_band(sub2,edit_revision,7,sub_band));
    check(!editor.set_band(front_l,1,4,left_band)); // delayed gesture from prior selection
    check(!editor.reset(sub2,1)); // stale revision
    check(editor.select(front_l)&&editor.inspect(inspected,edit_revision)&&inspected.bands[4].gain==-5);
    check(editor.select(front_r)&&editor.inspect(inspected)&&inspected.preamp==-3);
    check(editor.select(sub2)&&editor.inspect(inspected)&&inspected.bands[7].gain==-4);
    check(editor.select(6)&&editor.inspect(inspected)&&inspected.preamp==0);
    check(e->accepted_eq_revision()==2);
    check(editor.select(front_l)&&editor.reset(front_l,2));
    check(editor.select(sub2)&&editor.inspect(inspected)&&inspected.bands[7].gain==-4&&inspected.preamp==-9);
    check(editor.select(front_r)&&editor.inspect(inspected)&&inspected.preamp==-3);
    check(e->accepted_eq_revision()==3&&e->mixer_revision()==0);
    in={.1f,.05f};for(unsigned i=0;i<rate/2;++i)check(e->process(in,out,1));
    check(e->processed_revision()==3);
    check(e->configure(rate,defaults(Mode::stereo),true));
    check(!editor.select(front_l)&&!editor.inspect(inspected));
    editor.unbind();check(editor.bind(*e)&&!editor.select(sub2));
    editor.unbind();
    // Independent mixer field writes preserve pending EQ and unrelated
    // faders/masks, even before the audio callback consumes either mailbox.
    auto protected_mix=defaults(Mode::quad_dual);
    check(e->configure(rate,protected_mix,true));
    check(editor.bind(*e)&&editor.select(front_l));
    ChannelEditor::EditToken token{};
    check(editor.begin_edit(inspected,token));
    auto band_edit=inspected.bands[0];band_edit.gain=-3;
    check(editor.select(sub2)&&editor.select(front_l));
    check(!editor.set_band(token,0,band_edit)); // A -> B -> A without EQ changes
    check(editor.begin_edit(inspected,token)&&editor.set_band(token,0,band_edit));
    MixerSettings read_mix{};uint64_t mix_revision=0;
    check(e->inspect_mixer(read_mix,mix_revision)&&mix_revision==0);
    check(e->edit_mixer(Mixer::Field::fader,front_l,0,-6));
    check(e->edit_mixer(Mixer::Field::fader,sub2,1,-12));
    check(e->edit_mixer(Mixer::Field::mute,front_r,2,1));
    check(!e->edit_mixer(Mixer::Field::fader,front_l,0,-20));
    check(!e->edit_mixer(Mixer::Field::mute,front_r,3,.5));
    check(!e->edit_mixer(Mixer::Field::master_fader,front_l,3,-2));
    check(e->inspect_mixer(read_mix,mix_revision)&&mix_revision==3);
    check(read_mix.fader_db[front_l]==-6&&read_mix.fader_db[sub2]==-12&&read_mix.mute_mask==(1u<<front_r));
    check(e->accepted_eq_revision()==1&&editor.inspect(inspected)&&inspected.bands[0].gain==-3);
    check(e->edit_mixer(Mixer::Field::master_fader,6,3,-3));
    check(e->edit_mixer(Mixer::Field::mute,front_r,4,0));
    in={.1f,.05f};for(unsigned i=0;i<rate/2;++i)check(e->process(in,out,1));
    check(e->processed_revision()==1&&e->mixer_revision()==5);
    check(e->inspect_mixer(read_mix,mix_revision)&&read_mix.master_db==-3&&read_mix.mute_mask==0&&read_mix.fader_db[sub2]==-12);
    editor.unbind();
    // Save the live accepted settings, not a stale initialization copy.
    // Navigation and persistence must never send a new audio revision.
    auto live_profile=defaults(Mode::quad_dual);
    live_profile.channels[front_l].delay_ms=2;
    live_profile.channels[front_l].slot=1;live_profile.channels[front_r].slot=0;
    check(e->configure(rate,live_profile,true));
    const auto generation=e->control_generation();
    check(editor.bind(*e)&&editor.select(sub2)&&editor.begin_edit(inspected,token));
    inspected.preamp=-8;
    check(editor.replace(token,inspected));
    check(e->edit_mixer(Mixer::Field::fader,front_r,0,-11));
    SessionSnapshot captured{};
    check(e->capture_session(captured)&&!captured.settled&&captured.eq_revision==1&&captured.mixer_revision==1);
    check(captured.settings.channels[sub2].eq.preamp==-8&&captured.settings.mixer.fader_db[front_r]==-11);
    const auto live_path=root/"live.ljeqhifi";
    check(save_hifi_session(live_path,*e,generation)==SessionSave::pending&&!fs::exists(live_path));
    check(save_hifi_session(live_path,*e,generation,false)==SessionSave::saved);
    check(recover_hifi_profile(live_path,rate,loaded)==RecoveryState::primary);
    check(loaded.channels[sub2].eq.preamp==-8&&loaded.mixer.fader_db[front_r]==-11);
    check(loaded.channels[front_l].slot==1&&loaded.channels[front_l].delay_ms==2);
    check(e->accepted_eq_revision()==1&&e->processed_revision()==0&&e->mixer_revision()==0);
    in={.1f,.05f};for(unsigned i=0;i<rate/2;++i)check(e->process(in,out,1));
    check(e->capture_session(captured)&&captured.settled);
    check(save_hifi_session(live_path,*e,generation)==SessionSave::saved);
    check(e->accepted_eq_revision()==1&&e->processed_revision()==1&&e->mixer_revision()==1);
    editor.unbind();
    check(e->configure(rate,defaults(Mode::stereo),true));
    check(save_hifi_session(live_path,*e,generation)==SessionSave::unavailable);
    check(recover_hifi_profile(live_path,rate,loaded)==RecoveryState::primary&&loaded.channels[sub2].eq.preamp==-8);
}

void check_workspaces(const fs::path& root){
    // Offline workspace cannot modify a running stereo or multichannel engine.
    auto workspace_storage=std::make_unique<Workspace>();
    auto& workspace=*workspace_storage;
    check(workspace.select_mode(5)&&workspace.select_role(sub2)&&workspace.select_band(5));
    check(workspace.set_gain(5,sub2,5,-4));
    check(workspace.select_role(front_l)&&workspace.inspect().bands[5].gain==0);
    check(!workspace.set_gain(5,sub2,5,-8));
    check(workspace.select_mode(0)&&workspace.inspect().bands[5].gain==0);
    check(workspace.select_mode(5)&&workspace.select_role(sub2)&&workspace.band()==5&&workspace.inspect().bands[5].gain==-4);
    check(workspace.save(root));
    check(workspace.reset_curve(5,sub2)&&workspace.inspect().bands[5].gain==0);
    check(workspace.load(root)==RecoveryState::blocked&&workspace.inspect().bands[5].gain==0);
    check(workspace.load(root,true)==RecoveryState::primary&&workspace.inspect().bands[5].gain==-4);
    // Complete parametric fields: no stale callbacks or cross-channel edits.
    using Field=Workspace::Field;
    const auto old_epoch=workspace.selection_epoch();
    check(workspace.edit(old_epoch,Field::hz,100)&&workspace.edit(old_epoch,Field::q,2.5));
    check(workspace.edit(old_epoch,Field::kind,0)&&workspace.edit(old_epoch,Field::enabled,0));
    check(workspace.edit(old_epoch,Field::preamp,-6)&&workspace.edit(old_epoch,Field::bypass,1));
    check(!workspace.edit(old_epoch,Field::q,0)&&!workspace.edit(old_epoch,Field::kind,1.5));
    check(workspace.select_role(front_l)&&workspace.inspect().preamp==0&&!workspace.inspect().bypass);
    check(workspace.select_role(sub2)&&!workspace.edit(old_epoch,Field::gain,3));
    auto edited_curve=workspace.inspect();
    check(edited_curve.bands[5].hz==100&&edited_curve.bands[5].q==2.5&&!edited_curve.bands[5].enabled);
    check(edited_curve.preamp==-6&&edited_curve.bypass&&edited_curve.bands[5].gain==-4);
    const auto reset_epoch=workspace.selection_epoch();check(workspace.reset_curve(5,sub2)&&!workspace.edit(reset_epoch,Field::gain,2));
    // First-open restore is read-only and cannot overwrite unsaved drafts.
    auto reopened_storage=std::make_unique<Workspace>();
    auto& reopened=*reopened_storage;
    check(reopened.restore_initial(root)&&reopened.select_mode(5)&&reopened.select_role(sub2)&&reopened.select_band(5));
    check(reopened.inspect().bands[5].gain==-4&&!reopened.current_unsaved());
    check(reopened.edit(reopened.selection_epoch(),Field::gain,-7)&&reopened.current_unsaved());
    check(reopened.load(root)==RecoveryState::blocked&&reopened.inspect().bands[5].gain==-7);
    check(reopened.select_mode(0)&&!reopened.current_unsaved());
    check(reopened.select_mode(5)&&reopened.current_unsaved());
    check(reopened.save(root)&&!reopened.current_unsaved());
    // Close-time persistence touches only dirty layouts and keeps failures.
    const auto close_root=root/"close";check(fs::create_directory(close_root));
    auto closing_storage=std::make_unique<Workspace>();
    auto& closing=*closing_storage;
    check(closing.restore_initial(close_root));
    check(closing.edit(closing.selection_epoch(),Field::gain,-2));
    check(closing.select_mode(5)&&closing.select_role(sub2)&&closing.edit(closing.selection_epoch(),Field::gain,-8));
    check(fs::create_directory(close_root/"HiFi-5.ljeqhifi"));
    const auto close_epoch=closing.selection_epoch();
    check(!closing.save_dirty(close_root)&&closing.has_unsaved()&&closing.current_unsaved());
    check(fs::is_regular_file(close_root/"HiFi-0.ljeqhifi")&&!fs::exists(close_root/"HiFi-1.ljeqhifi"));
    check(closing.selection_epoch()==close_epoch&&closing.inspect().bands[0].gain==-8);
    check(fs::remove(close_root/"HiFi-5.ljeqhifi"));
    check(closing.save_dirty(close_root)&&!closing.has_unsaved());
    auto closed_storage=std::make_unique<Workspace>();
    auto& closed=*closed_storage;
    check(closed.restore_initial(close_root)&&closed.inspect().bands[0].gain==-2);
    check(closed.select_mode(5)&&closed.select_role(sub2)&&closed.inspect().bands[0].gain==-8);
}
}

int main(){
    auto engine=std::make_unique<Engine>();
    check_layouts(engine.get());
    check_channel_filters(engine.get());
    check_crossover_and_bass(engine.get());
    check_mixer(engine.get());
    check_master(engine.get());
    check_matrix(engine.get());
    // Real filesystem regression in an exclusively created temporary dir.
    auto root=fs::temp_directory_path()/("ljeq-hifi-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directory(root));
    struct Cleanup{fs::path p;~Cleanup(){std::error_code ec;fs::remove_all(p,ec);}} cleanup{root};
    check_profiles(root);
    check_comparison(engine.get());
    check_edits(engine.get(),root);
    check_workspaces(root);
    std::cout<<"OK: six Hi-Fi layouts, four sample rates, explicit mapping, dual sub delay/polarity and peak protection\n";
}
