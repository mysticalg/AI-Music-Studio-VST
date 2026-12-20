#pragma once
// Shared by the instrument editor and the offline audio importer. Relative
// amplitudes in order 1/2, 1 .. 12, 16, 20 times the fundamental. Factory
// patches are named, avoiding any dependence on menu order or program IDs.
#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace mutagen::tone
{
struct Mode
{
    float ratio = 1.f, amplitude = 0.f;
};
struct Profile
{
    std::string name;
    std::array<float, 15> partials{};
    float attackMs = 0, sustain = 0, releaseMs = 0, width = 0;
    float decay = 0, damping = 0, strike = 0, air = 0, stretch = 0, beating = 0;
    float touch = 0, keyTilt = .5f;
    float choirDepth = 0, vowel = 0;
    float recordedVoice = 0, bowing = 0, adagioVoice = 0, soloVoice = 0;
    int recordings = 0;
    std::array<Mode,4> modes{{{1.5f,0.f},{2.71f,0.f},{5.42f,0.f},{8.93f,0.f}}};
};

struct Reference : Profile
{
    const char *instrument = "", *preset = "";
};

inline const std::vector<Reference>& references()
{
    static const auto entries=[]{
        std::vector<Reference> v;
        auto add=[&](const char* name,const char* instrument,const char* preset,
                     std::array<float,15> harmonics,float attack,float hold,float release,
                     float decay,float damp,float strike,float air,
                     float stretch=0.f,float beating=0.f,float touch=.32f) {
            Reference f;
            f.name=name;
            f.instrument=instrument;
            f.preset=preset;
            const auto peak=*std::max_element(harmonics.begin(),harmonics.end());
            for(size_t i=0;i<harmonics.size();++i)f.partials[i]=harmonics[i]/peak;
            f.attackMs=attack;f.sustain=hold;f.releaseMs=release;
            f.decay=decay;f.damping=damp;f.strike=strike;f.air=air;
            f.stretch=stretch;f.beating=beating;f.touch=touch;
            f.keyTilt=std::string(instrument)=="AI Piano"?.36f:.50f;
            v.push_back(f);
        };
        add("Grand Piano","AI Piano","Concert Grand", {0,100,54,27,23,16,8,9,4,3,4,3,2,1,1},
            8,.52f,235,.29f,.42f,.17f,.008f,.29f,.34f,.64f);
        add("Bright Studio Grand","AI Piano","Pop Piano",{0,100,76,46,32,18,22,12,16,8,9,6,5,4,2},
            5,.44f,152,.32f,.32f,.25f,.014f,.33f,.26f,.75f);
        add("Soft Felt Piano","AI Piano","Felt Upright",{0,100,19,9,5,3,2,1,1},
            20,.47f,116,.38f,.57f,.07f,.016f,.23f,.25f,.59f);
        add("Upright Piano","AI Piano","Felt Upright",{0,100,47,31,15,9,10,2,5,3,3,2,1,1,1},
            7,.36f,112,.40f,.46f,.23f,.015f,.43f,.51f,.72f);
        add("Honky Tonk Piano","AI Piano","Pop Piano",{0,100,84,44,26,23,18,19,13,9,12,4,6,4,3},
            6,.34f,124,.38f,.40f,.32f,.024f,.45f,.96f,.55f);
        add("Pedalled Grand","AI Piano","Cinematic Hall",{0,100,48,32,16,14,8,6,5,4,3,2,2,1},
            12,.60f,620,.25f,.34f,.12f,.013f,.25f,.45f,.62f);
        add("Tine Electric Piano","AI Electric Piano","Stage Tines",{0,100,18,35,6,12,3,3,3,2,1,1,1},
            7,.43f,245,.33f,.67f,.09f,.005f,.12f,.36f,.86f);
        add("Church Organ","AI Organ","Cathedral Principal",{14,100,57,27,37,9,8,3,15,2,4,2,4,3,1},
            44,.96f,234,0,.02f,.02f,.026f,0,.07f,.045f);
        add("Full Pipe Organ","AI Organ","Bright Mixture",{43,79,86,23,100,17,26,9,60,12,6,4,21,13,5},
            31,.97f,360,0,0,.03f,.045f,0,.15f,.05f);
        add("Stopped Flute Organ","AI Organ","Soft Stops",{3,100,4,34,3,8,1,3,1,1},
            45,.99f,185,0,.015f,.017f,.054f,0,.05f,.04f);
        add("Reed Organ","AI Organ","Warm Diapason",{0,100,33,76,26,38,17,24,10,14,8,9,6,4,3},
            63,.94f,146,.015f,.034f,.037f,.083f,0,.23f,.13f);
        add("Drawbar Organ","AI Organ","Warm Diapason",{77,100,77,54,27,14,0,0,9},
            8,.99f,63,0,0,.27f,.012f,0,.08f,.045f);
        add("Jazz Organ","AI Organ","Soft Stops",{100,100,14,73,7,0,0,0,8},
            5,.95f,75,0,.03f,.22f,.018f,0,.14f,.08f);
        add("Classical Guitar","AI Clean Guitar","Nylon strings",{0,100,44,31,12,10,8,4,5,3,5,4,2,1},
            6,.28f,120,.47f,.46f,.15f,.024f,.09f,.14f,.63f);
        add("Steel String Guitar","AI Clean Guitar","Studio electric",{0,100,87,39,57,16,35,13,14,8,15,9,13,6,4},
            4,.37f,160,.43f,.41f,.36f,.036f,.12f,.26f,.65f);
        add("Bowed Violin","AI Violin","Solo Legato",{0,100,89,72,56,64,38,41,33,18,21,14,14,7,6},
            72,.87f,166,.03f,.07f,.12f,.30f,0,.03f,.42f);
        add("Cello Section","AI Strings","Chamber Ensemble",{0,80,100,42,61,24,32,18,27,21,20,12,7,9,4},
            111,.91f,331,.04f,.05f,.12f,.18f,0,.68f,.37f);
        add("Pizzicato Strings","AI Strings","Pizzicato Stage",{0,100,68,52,37,24,15,16,9,5,7,3,5,3,1},
            9,.12f,112,.68f,.57f,.14f,.019f,.04f,.23f,.54f);
        add("Breathy Flute","AI Flute","Breathy Alto",{0,100,22,5,6,3,1,1},
            61,.91f,110,.01f,.1f,.1f,.46f,0,.01f,.47f);
        add("Warm Tenor Sax","AI Saxophone","Tenor Warm",{0,83,100,75,58,37,20,17,14,12,19,8,6,3,2},
            36,.92f,133,.025f,.05f,.09f,.26f,0,.018f,.6f);
        add("Clarinet","AI Reeds","Orchestral Clarinet",{0,100,6,93,12,31,6,19,5,11,4,8,2,2,1},
            33,.89f,110,.015f,.09f,.06f,.14f,0,.01f,.58f);
        add("Muted Trumpet","AI Brass","Muted Trumpet",{0,24,44,67,100,82,61,47,30,18,25,19,17,9,7},
            34,.88f,109,.014f,.08f,.13f,.12f,0,.01f,.69f);
        add("Double Bass","AI Upright Bass","Jazz Pizzicato",{0,73,100,46,27,26,15,12,11,8,6,5,3,2,1},
            19,.32f,182,.45f,.44f,.15f,.046f,.08f,.11f,.54f);
        add("Deep Sub","AI Bass Synth","Sub Bass",{0,100,6,3,1},8,.91f,90,.02f,.08f,0,0);
        add("Reese Bass","AI Bass Synth","Saw Bass",{11,100,49,37,25,16,17,15,10,10,8,7,8,5,4},
            21,.92f,145,0,.1f,.0f,.024f,0,.94f);
        add("Wide Saw Pad","AI Pad Synth","Analog Pad",{0,100,49,34,25,19,17,14,13,11,10,9,8,6,5},
            326,.97f,631,0,.023f,0,.026f,0,.87f);
        add("Glass Keys","AI Pluck Synth","Glass Pluck",{0,100,23,41,10,36,6,8,9,4,10,4,5,4,2},
            8,.20f,273,.59f,.46f,.05f,.011f,.19f,.16f,.43f);
        add("Saloon Upright","AI Piano","Pop Piano",{0,89,100,57,41,33,24,3,7,9,6,11,4,2,1},
            9,.40f,145,.34f,.38f,.18f,.014f,.38f,.77f,.72f);
        add("Mellow Rhodes","AI Electric Piano","Mellow Suitcase",{0,100,13,19,4,7,3,1,1,0,1},
            12,.51f,315,.26f,.60f,.06f,.003f,.08f,.16f,.72f);
        add("Harpsichord","AI Piano","Pop Piano",{0,85,100,59,39,8,54,24,14,6,16,13,4,7,4},
            4,.22f,121,.42f,.43f,.32f,.015f,.04f,.25f,.19f);
        add("Cathedral Tutti","AI Organ","Bright Mixture",{42,81,93,69,100,11,27,7,86,0,6,0,39,51,18},
            38,.99f,543,0,0,.02f,.046f,0,.14f,.04f);
        add("Gospel Drawbars","AI Organ","Warm Diapason",{83,100,64,60,41,2,38,0,41},
            9,.99f,55,0,.02f,.33f,.017f,0,.40f,.06f);
        add("Chapel Principal","AI Organ","Cathedral Principal",{0,100,48,15,18,2,6,2,12},
            32,.98f,210,0,0,.02f,.021f,0,.03f,.06f);
        add("Bowed Cello","AI Strings","Chamber Ensemble",{0,72,100,66,38,46,19,15,13,11,10,14,9,10,4},
            86,.95f,245,0,.03f,.12f,.08f,0,.39f);
        add("Viola","AI Violin","Solo Legato",{0,80,59,100,44,16,53,21,34,16,23,15,29,7,3},
            53,.88f,179,.031f,.16f,.09f,.046f,0,.29f);
        add("Bass Clarinet","AI Reeds","Bass Clarinet",{0,100,7,82,4,50,6,12,6,32,3,11,2,4,1},
            39,.96f,117,.026f,.02f,.051f,.056f,0,.08f);
        add("Oboe","AI Reeds","Lyric Oboe",{0,47,92,100,49,31,28,9,13,11,9,14,7,5,2},
            39,.97f,81,.01f,.03f,.08f,.081f,0,.11f);
        add("Concert Piccolo","AI Flute","Whistle Air",{0,100,7,5,2,1,1},
            18,.96f,96,.021f,.038f,.049f,.09f);
        add("French Horn","AI Brass","French Horn",{0,70,100,34,26,13,5,3,2,1},
            69,.94f,197,.022f,.037f,.04f,.027f,0,.15f);
        add("Brass Section","AI Brass","Brass Section",{0,52,69,100,87,62,74,51,42,31,28,22,15,13,7},
            48,.91f,210,.02f,.048f,.091f,.048f,0,.54f);
        add("Marimba","AI Mallets","Rosewood Marimba",{0,100,0,2,47,0,0,1,0,5,13,2,0,0,2},
            4,.20f,93,.54f,.67f,.31f,.03f,.021f,.02f,.62f);
        add("Vibraphone","AI Mallets","Concert Vibraphone",{0,100,3,7,38,2,4,1,3,9,1,2,1,5},
            4,.61f,713,.25f,.74f,.18f,.014f,.18f,.65f,.63f);
        add("Muted Electric Bass","AI Bass Guitar","Muted Bass",{0,100,54,11,15,3,4,2,0,2,1},
            10,.21f,87,.43f,.41f,.21f,.034f,.02f,.16f,.56f);
        add("Fingerstyle Bass","AI Bass Guitar","Finger Bass",{1,94,100,67,24,8,10,4,3,5,3,2,2,1,1},
            8,.49f,124,.33f,.36f,.13f,.015f,.043f,.15f,.58f);
        add("Resonant Pulse","AI Lead Synth","Square Solo",{0,100,1,37,0,43,0,12,2,13,0,9,1,0,1},
            12,.92f,106,.027f,.06f,.017f,.002f,0,.11f);
        add("Soft Triangle","AI Lead Synth","Soft Lead",{0,100,0,11,0,4,0,2,0,1},
            24,.86f,153,.063f,.085f,.017f,.008f,0,.064f);
        add("Slow Choir","AI Choir","Mixed Choir",{0,83,100,38,48,20,52,54,24,17,7,12,6,4,3},
            257,.96f,699,.013f,.032f,.012f,.046f,0,.75f);
        add("Percussive Drawbars","AI Organ","Warm Diapason",{100,52,93,2,12,3,2,3,2},
            8,.97f,93,.01f,.025f,.12f,.014f,0,.06f,.061f);
        v.back().modes[0]={1.5f,.64f};
        add("Theatre Organ","AI Organ","Bright Mixture",{68,100,62,35,32,23,17,3,23,2,4,4,3,1,1},
            23,.94f,240,.025f,.021f,.06f,.03f,0,.36f,.11f);
        v.back().modes[0]={1.5f,.37f};
        add("Jazz Trumpet","AI Brass","Solo Trumpet",{0,42,87,100,81,72,53,40,24,18,13,12,9,5,2},
            26,.93f,112,.02f,.04f,.05f,.016f,0,.066f,.71f);
        add("Slide Trombone","AI Brass","Tenor Trombone",{0,76,100,86,71,46,25,19,17,16,10,8,6,5,2},
            44,.88f,129,.048f,.07f,.055f,.024f,0,.1f,.56f);
        add("Tuba","AI Brass","Tenor Trombone",{0,100,79,48,25,13,7,4,3,2,2,1,1},
            61,.85f,163,.041f,.06f,.028f,.027f,0,.12f,.43f);
        add("Concert Harp","AI Harp","Concert Harp",{0,100,68,35,21,8,2,6,8,5,3,1,2,1,1},
            4,.37f,890,.31f,.32f,.17f,.014f,.15f,.29f,.71f);
        add("Celtic Harp","AI Harp","Celtic Harp",{0,100,83,63,42,21,16,11,9,6,3,3,2,2,1},
            3,.32f,515,.36f,.35f,.24f,.013f,.18f,.15f,.73f);
        add("Bassoon","AI Reeds","Bassoon",{0,41,100,69,87,54,32,13,17,9,6,5,4,3,1},
            38,.86f,119,.04f,.054f,.021f,.027f,0,.11f,.49f);
        add("English Horn","AI Reeds","Cor Anglais",{0,51,85,100,63,36,26,22,14,11,13,5,4,2,2},
            47,.91f,144,.047f,.042f,.018f,.03f,0,.09f,.47f);
        add("Reed Electric Piano","AI Electric Piano","Reed Combo",{0,100,47,26,14,8,5,4,2,1},
            5,.48f,153,.29f,.46f,.12f,.003f,.07f,.25f,.83f);
        add("Bell Electric Piano","AI Electric Piano","Digital Bell Keys",{0,100,37,21,14,5,8,7,4,2,1,1},
            4,.39f,426,.31f,.64f,.085f,.01f,.03f,.29f,.75f);
        v.back().modes[0]={6.26f,.21f};
        add("Bowed Double Bass","AI Upright Bass","Arco Bass",{0,48,100,84,39,31,23,19,18,22,16,11,8,6,4},
            94,.87f,368,.03f,.069f,.12f,.048f,0,.28f,.44f);
        add("Muted Upright","AI Upright Bass","Damped Walking",{0,89,100,45,18,12,7,5,3,2,1},
            5,.23f,124,.47f,.58f,.24f,.015f,.15f,.17f,.77f);
        add("Xylophone","AI Mallets","Xylophone",{0,100,5,44,2,1,12,2,4,1},
            2,.14f,124,.55f,.47f,.35f,.023f,0,.01f,.81f);
        v.back().modes[0]={6.14f,.19f};
        add("Glockenspiel","AI Mallets","Glockenspiel",{0,100,3,6,4,3,1,1},
            2,.64f,760,.18f,.27f,.32f,.02f,0,.39f,.76f);
        v.back().modes={{{2.71f,.58f},{5.42f,.36f},{8.93f,.23f},{13.28f,.07f}}};
        add("Celesta","AI Mallets","Celesta",{0,100,36,7,2,3,2,1},
            3,.43f,447,.27f,.46f,.15f,.008f,0,.19f,.71f);
        v.back().modes[0]={5.47f,.22f};
        add("Solo Vowel","AI Choir","Solo Ah",{0,82,100,75,61,43,26,18,16,28,25,13,5,3,1},
            55,.93f,154,.012f,.033f,.063f,.069f,0,.15f,.4f);
        add("Soft Choral Oo","AI Choir","Chamber Oo",{0,100,73,20,46,13,9,4,7,6,2,1},
            101,.88f,424,.02f,.063f,.033f,.038f,0,.58f,.32f);
        add("Bright Choral Ee","AI Choir","Bright Ee",{0,100,28,6,14,7,14,35,48,16,27,10,9,3,1},
            54,.95f,260,.02f,.018f,.042f,.049f,0,.32f,.37f);
        add("Full Ahs","AI Choir","Mixed Choir",{0,91,100,69,54,37,26,19,24,18,11,7,4,3,1},
            85,.94f,207,.012f,.024f,.03f,.054f,0,.58f,.38f);
        v.back().choirDepth=.92f;
        v.back().vowel=.06f;
        add("Symphonic Oohs","AI Choir","Chamber Oo",{0,100,67,19,21,16,9,6,4,3,2,2,1},
            106,.91f,294,.018f,.043f,.02f,.033f,0,.45f,.36f);
        v.back().choirDepth=.78f;
        v.back().vowel=.47f;
        add("Chime Bars","AI Mallets","Concert Vibraphone",{0,100,2,1,23,1,0,0,1},
            3,.51f,409,.33f,.67f,.16f,.009f,0,.07f,.64f);
        v.back().modes[0]={10.45f,.23f};
       #include "SectionProfiles.inc"
        return v;
    }();
    return entries;
}
} // namespace mutagen::tone
