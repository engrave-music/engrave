// SPDX-License-Identifier: GPL-3.0-only
#include "soundid.h"

#include <loia/algo.h>
#include <loia/hash_map.h>

namespace muse::mpe {
namespace {

const loia::HashMap<SoundId, String> &id_strings() {
    static const auto map = [] {
        using Map = loia::HashMap<SoundId, String>;
        const Map::value_type entries[] = {{SoundId::UNDEFINED, String("undefined")},
                                           {SoundId::UNKNOWN, String("unknown")},
                                           {SoundId::ACCORDION, String("accordion")},
                                           {SoundId::BANDONEON, String("bandoneon")},
                                           {SoundId::CONCERTINA, String("concertina")},
                                           {SoundId::HARMONICA, String("harmonica")},
                                           {SoundId::MELODICA, String("melodica")},
                                           {SoundId::SHENG, String("sheng")},
                                           {SoundId::CELESTA, String("celesta")},
                                           {SoundId::CLAVICHORD, String("clavichord")},
                                           {SoundId::HARPSICHORD, String("harpsichord")},
                                           {SoundId::VIRGINAL, String("virginal")},
                                           {SoundId::PIANO, String("piano")},
                                           {SoundId::ORGAN, String("organ")},
                                           {SoundId::HARMONIUM, String("harmonium")},
                                           {SoundId::SYNTHESIZER, String("synthesizer")},
                                           {SoundId::THEREMIN, String("theremin")},
                                           {SoundId::ONDES_MARTENOT, String("ondes_martenot")},

                                           {SoundId::HARP, String("harp")},
                                           {SoundId::CAVAQUINHO, String("cavaquinho")},
                                           {SoundId::GUITAR, String("guitar")},
                                           {SoundId::BASS_GUITAR, String("bass_guitar")},
                                           {SoundId::BANJO, String("banjo")},
                                           {SoundId::UKULELE, String("ukulele")},
                                           {SoundId::MANDOLIN, String("mandolin")},
                                           {SoundId::MTN_DULCIMER, String("mtn_dulcimer")},
                                           {SoundId::LUTE, String("lute")},
                                           {SoundId::THEORBO, String("theorbo")},
                                           {SoundId::ARCHLUTE, String("archlute")},
                                           {SoundId::BALALAIKA, String("balalaika")},
                                           {SoundId::GUZHENG, String("guzheng")},
                                           {SoundId::GUQIN, String("guqin")},
                                           {SoundId::PIPA, String("pipa")},
                                           {SoundId::YANGQIN, String("yangqin")},
                                           {SoundId::KOTO, String("koto")},
                                           {SoundId::OUD, String("oud")},
                                           {SoundId::SHAMISEN, String("shamisen")},
                                           {SoundId::SITAR, String("sitar")},
                                           {SoundId::PRIM, String("prim")},
                                           {SoundId::BRAC, String("brac")},
                                           {SoundId::BUGARIJA, String("bugarija")},
                                           {SoundId::BERDA, String("berda")},
                                           {SoundId::CELO, String("celo")},
                                           {SoundId::BANDURRIA, String("bandurria")},
                                           {SoundId::LAUD, String("laud")},
                                           {SoundId::STRINGS_GROUP, String("strings_group")},
                                           {SoundId::VIOLIN, String("violin")},
                                           {SoundId::VIOLA, String("viola")},
                                           {SoundId::VIOLA_DA_GAMBA, String("viola_dagamba")},
                                           {SoundId::VIOLONCELLO, String("violoncello")},
                                           {SoundId::VIOL, String("viol")},
                                           {SoundId::PARDESSUS_VIOL, String("pardessus_viol")},
                                           {SoundId::BARYTON, String("baryton")},
                                           {SoundId::VIOLONE, String("violone")},
                                           {SoundId::NYCKELHARPA, String("nyckelharpa")},
                                           {SoundId::ERHU, String("erhu")},
                                           {SoundId::AJAENG, String("ajaeng")},
                                           {SoundId::GAYAGEUM, String("gayageum")},
                                           {SoundId::CONTRABASS, String("contrabass")},
                                           {SoundId::OCTOBASS, String("octobass")},
                                           {SoundId::TIMPLE_CANARIO, String("timple_canario")},

                                           {SoundId::WINDS_GROUP, String("winds_group")},
                                           {SoundId::PICCOLO, String("piccolo")},
                                           {SoundId::DULZAINA, String("dulzaina")},
                                           {SoundId::HECKELPHONE, String("heckelphone")},
                                           {SoundId::HECKELPHONE_CLARINET, String("heckelphone_clarinet")},
                                           {SoundId::OBOE, String("oboe")},
                                           {SoundId::LUPOPHONE, String("lupophone")},
                                           {SoundId::FLUTE, String("flute")},
                                           {SoundId::PAN_FLUTE, String("pan_flute")},
                                           {SoundId::DANSO, String("danso")},
                                           {SoundId::DAEGEUM, String("daegeum")},
                                           {SoundId::TRAVERSO, String("traverso")},
                                           {SoundId::DIZI, String("dizi")},
                                           {SoundId::SHAKUHACHI, String("shakuhachi")},
                                           {SoundId::HICHIRIKI, String("hichiriki")},
                                           {SoundId::SHO, String("sho")},
                                           {SoundId::FIFE, String("fife")},
                                           {SoundId::WHISTLE, String("whistle")},
                                           {SoundId::FLAGEOLET, String("flageolet")},
                                           {SoundId::RECORDER, String("recorder")},
                                           {SoundId::OCARINA, String("ocarina")},
                                           {SoundId::GEMSHORN, String("gemshorn")},
                                           {SoundId::QUENA, String("quena")},
                                           {SoundId::HORN, String("horn")},
                                           {SoundId::BASSETHORN, String("bassethorn")},
                                           {SoundId::SHAWM, String("shawm")},
                                           {SoundId::CROMORNE, String("cromorne")},
                                           {SoundId::CRUMHORN, String("crumhorn")},
                                           {SoundId::CORNAMUSE, String("cornamuse")},
                                           {SoundId::KELHORN, String("kelhorn")},
                                           {SoundId::RAUSCHPFEIFE, String("rauschpfeife")},
                                           {SoundId::DUDUK, String("duduk")},
                                           {SoundId::SHENAI, String("shenai")},
                                           {SoundId::CLARINET, String("clarinet")},
                                           {SoundId::CHALUMEAU, String("chalumeau")},
                                           {SoundId::XAPHOON, String("xaphoon")},
                                           {SoundId::TAROGATO, String("tarogato")},
                                           {SoundId::OCTAVIN, String("octavin")},
                                           {SoundId::SAXOPHONE, String("saxophone")},
                                           {SoundId::AULOCHROME, String("aulochrome")},
                                           {SoundId::BASSOON, String("bassoon")},
                                           {SoundId::CONTRABASSOON, String("contrabassoon")},
                                           {SoundId::DULCIAN, String("dulcian")},
                                           {SoundId::RACKETT, String("rackett")},
                                           {SoundId::SARRUSOPHONE, String("sarrusophone")},
                                           {SoundId::BAGPIPE, String("bagpipe")},
                                           {SoundId::TUBA, String("tuba")},
                                           {SoundId::CORNET, String("cornet")},
                                           {SoundId::POSTHORN, String("posthorn")},
                                           {SoundId::BRASS_GROUP, String("brass_group")},
                                           {SoundId::TRUMPET, String("trumpet")},
                                           {SoundId::BUGLE, String("bugle")},
                                           {SoundId::MELLOPHONE_BUGLE, String("mellophone_bugle")},
                                           {SoundId::EUPHONIUM_BUGLE, String("euphonium_bugle")},
                                           {SoundId::EUPHONIUM, String("euphonium")},
                                           {SoundId::FISCORN, String("fiscorn")},
                                           {SoundId::FLUGELHORN, String("flugelhorn")},
                                           {SoundId::KUHLOHORN, String("kuhlohorn")},
                                           {SoundId::OPHICLEIDE, String("ophicleide")},
                                           {SoundId::CORNETTINO, String("cornettino")},
                                           {SoundId::CORNETT, String("cornett")},
                                           {SoundId::SERPENT, String("serpent")},
                                           {SoundId::TROMBONE, String("trombone")},
                                           {SoundId::CIMBASSO, String("cimbasso")},
                                           {SoundId::SACKBUT, String("sackbut")},
                                           {SoundId::SOUSAPHONE, String("sousaphone")},
                                           {SoundId::HELICON, String("helicon")},
                                           {SoundId::CONCH, String("conch")},
                                           {SoundId::SAXHORN, String("saxhorn")},
                                           {SoundId::HORAGAI, String("horagai")},
                                           {SoundId::ALPHORN, String("alphorn")},
                                           {SoundId::RAG_DUNG, String("rag_dung")},
                                           {SoundId::DIDGERIDOO, String("didgeridoo")},
                                           {SoundId::SHOFAR, String("shofar")},
                                           {SoundId::VUVUZELA, String("vuvuzela")},

                                           {SoundId::TIMPANI, String("timpani")},
                                           {SoundId::ROTO_TOMS, String("roto_toms")},
                                           {SoundId::TUBAPHONE, String("tubaphone")},
                                           {SoundId::STEEL_DRUMS, String("steel_drums")},
                                           {SoundId::GLOCKENSPIEL, String("glockenspiel")},
                                           {SoundId::XYLOPHONE, String("xylophone")},
                                           {SoundId::XYLOMARIMBA, String("xylomarimba")},
                                           {SoundId::VIBRAPHONE, String("vibraphone")},
                                           {SoundId::DULCIMER, String("dulcimer")},
                                           {SoundId::CIMBALOM, String("cimbalom")},
                                           {SoundId::MARIMBA, String("marimba")},
                                           {SoundId::CROTALES, String("crotales")},
                                           {SoundId::CHIMES, String("chimes")},
                                           {SoundId::CARILLON, String("carillon")},
                                           {SoundId::GONG, String("gong")},
                                           {SoundId::METALLOPHONE, String("metallophone")},
                                           {SoundId::FLEXATONE, String("flexatone")},
                                           {SoundId::MUSICAL_SAW, String("musical_saw")},
                                           {SoundId::MUSICAL_GLASSES, String("musical_glasses")},
                                           {SoundId::KLAXON_HORNS, String("klaxon_horns")},
                                           {SoundId::KALIMBA, String("kalimba")},
                                           {SoundId::BONGOS, String("bongos")},
                                           {SoundId::XIAOGU, String("xiaogu")},
                                           {SoundId::BANGU, String("bangu")},
                                           {SoundId::DAGU, String("dagu")},
                                           {SoundId::DALUO, String("daluo")},
                                           {SoundId::XIAOLUO, String("xiaoluo")},
                                           {SoundId::BAN, String("ban")},
                                           {SoundId::DABO, String("dabo")},
                                           {SoundId::NAOBO, String("naobo")},
                                           {SoundId::BANGZI, String("bangzi")},
                                           {SoundId::JANGGU, String("janggu")},
                                           {SoundId::BUK, String("buk")},
                                           {SoundId::SAMUL_BUK, String("samul_buk")},
                                           {SoundId::SAMUL_JANGGU, String("samul_janggu")},
                                           {SoundId::SANJO_JANGGU, String("sanjo_janggu")},
                                           {SoundId::SORI_BUK, String("sori_buk")},
                                           {SoundId::SOGO, String("sogo")},
                                           {SoundId::KKWAENGGWARI, String("kkwaenggwari")},
                                           {SoundId::JING, String("jing")},
                                           {SoundId::TOM_TOMS, String("tom_toms")},
                                           {SoundId::KO_TSUZUMI, String("ko_tsuzumi")},
                                           {SoundId::O_TSUZUMI, String("o_tsuzumi")},
                                           {SoundId::KAKKO, String("kakko")},
                                           {SoundId::SHIME_DAIKO, String("shime_daiko")},
                                           {SoundId::MIYA_DAIKO, String("miya_daiko")},
                                           {SoundId::TSURI_DAIKO, String("tsuri_daiko")},
                                           {SoundId::OKEDO_DAIKO, String("okedo_daiko")},
                                           {SoundId::KANE, String("kane")},
                                           {SoundId::SHOKO, String("shoko")},
                                           {SoundId::CONGA, String("conga")},
                                           {SoundId::DJEMBE, String("djembe")},
                                           {SoundId::DOUMBEK, String("doumbek")},
                                           {SoundId::CAJON, String("cajon")},
                                           {SoundId::CUICA, String("cuica")},
                                           {SoundId::DRUMSET, String("drumset")},
                                           {SoundId::DRUM, String("drum")},
                                           {SoundId::TABLAS, String("tablas")},
                                           {SoundId::TIMBALES, String("timbales")},
                                           {SoundId::ANVIL, String("anvil")},
                                           {SoundId::BELL_TREE, String("bell_tree")},
                                           {SoundId::BELL, String("bell")},
                                           {SoundId::CHAIN, String("chain")},
                                           {SoundId::CYMBAL, String("cymbal")},
                                           {SoundId::HI_HAT, String("hi_hat")},
                                           {SoundId::PIPE, String("pipe")},
                                           {SoundId::MARK_TREE, String("mark_tree")},
                                           {SoundId::CASTANET, String("castanet")},
                                           {SoundId::TAM_TAM, String("tam_tam")},
                                           {SoundId::THUNDERSHEET, String("thunder_sheet")},
                                           {SoundId::TRIANGLE, String("triangle")},
                                           {SoundId::CLAVES, String("claves")},
                                           {SoundId::GUIRO, String("guiro")},
                                           {SoundId::BLOCK, String("block")},
                                           {SoundId::CABASA, String("cabasa")},
                                           {SoundId::MARACA, String("maraca")},
                                           {SoundId::QUIJADA, String("quijada")},
                                           {SoundId::RATCHET, String("ratchet")},
                                           {SoundId::SHAKER, String("shaker")},
                                           {SoundId::SHEKERE, String("shekere")},
                                           {SoundId::STONES, String("stones")},
                                           {SoundId::TAMBOURINE, String("tambourine")},
                                           {SoundId::TUBO, String("tubo")},
                                           {SoundId::VIBRASLAP, String("vibraslap")},
                                           {SoundId::WHIP, String("whip")},
                                           {SoundId::CANNON, String("cannon")},
                                           {SoundId::BIRD_CALL, String("bird_call")},
                                           {SoundId::SNAP, String("snap")},
                                           {SoundId::CLAP, String("clap")},
                                           {SoundId::SLAP, String("slap")},
                                           {SoundId::STAMP, String("stamp")},
                                           {SoundId::CHOIR, String("choir")},
                                           {SoundId::KAZOO, String("kazoo")},
                                           {SoundId::TAIKO, String("taiko")},
                                           {SoundId::METRONOME, String("metronome")},
                                           {SoundId::LAST, String("last")}};
        return Map::from_span(entries);
    }();
    return map;
}

const loia::HashMap<SoundCategory, String> &category_strings() {
    static const auto map = [] {
        using Map = loia::HashMap<SoundCategory, String>;
        const Map::value_type entries[] = {
            {SoundCategory::KEYBOARDS, String("keyboards")}, {SoundCategory::STRINGS, String("strings")},
            {SoundCategory::WINDS, String("winds")},         {SoundCategory::PERCUSSIONS, String("percussions")},
            {SoundCategory::VOICES, String("voices")},       {SoundCategory::LAST, String("last")}};
        return Map::from_span(entries);
    }();
    return map;
}

const loia::HashMap<SoundSubCategory, String> &subcategory_strings() {
    static const auto map = [] {
        using Map = loia::HashMap<SoundSubCategory, String>;
        const Map::value_type entries[] = {{SoundSubCategory::UNDEFINED, String("undefined")},
                                           {SoundSubCategory::UNKNOWN, String("unknown")},
                                           {SoundSubCategory::ENGLISH, String("english")},
                                           {SoundSubCategory::ARMENIAN, String("armenian")},
                                           {SoundSubCategory::ALPINE, String("alpine")},
                                           {SoundSubCategory::AUSTRALIAN, String("australian")},
                                           {SoundSubCategory::IRISH, String("irish")},
                                           {SoundSubCategory::FRENCH, String("french")},
                                           {SoundSubCategory::CHINESE, String("chinese")},
                                           {SoundSubCategory::VIENNA, String("vienna")},
                                           {SoundSubCategory::GREEK, String("greek")},
                                           {SoundSubCategory::JAPANESE, String("japanese")},
                                           {SoundSubCategory::KOREAN, String("korean")},
                                           {SoundSubCategory::TIBETAN, String("tibetan")},
                                           {SoundSubCategory::AFRICAN, String("african")},
                                           {SoundSubCategory::INDIAN, String("indian")},
                                           {SoundSubCategory::SPANISH, String("spanish")},
                                           {SoundSubCategory::CASTILIAN, String("castilian")},
                                           {SoundSubCategory::SWEDISH, String("swedish")},
                                           {SoundSubCategory::HUNGARIAN, String("hungarian")},
                                           {SoundSubCategory::ROMANIAN, String("romanian")},
                                           {SoundSubCategory::CENTRAL_EUROPEAN, String("central_european")},

                                           {SoundSubCategory::BAROQUE, String("baroque")},
                                           {SoundSubCategory::CLASSICAL, String("classical")},
                                           {SoundSubCategory::MODERN, String("modern")},
                                           {SoundSubCategory::ORCHESTRAL, String("orchestral")},

                                           {SoundSubCategory::HAMMOND, String("hammond")},
                                           {SoundSubCategory::WAGNER, String("wagner")},
                                           {SoundSubCategory::ORFF, String("orff")},
                                           {SoundSubCategory::HUANG, String("huang")},
                                           {SoundSubCategory::HOHNER, String("hohner")},

                                           {SoundSubCategory::PERCUSSIVE, String("percussive")},
                                           {SoundSubCategory::PIPED, String("piped")},
                                           {SoundSubCategory::ROTARY, String("rotary")},
                                           {SoundSubCategory::REED, String("reed")},
                                           {SoundSubCategory::FOOT, String("foot")},
                                           {SoundSubCategory::HAND, String("hand")},
                                           {SoundSubCategory::FINGER, String("finger")},
                                           {SoundSubCategory::BOY, String("boy")},
                                           {SoundSubCategory::GIRL, String("girl")},
                                           {SoundSubCategory::MALE, String("male")},
                                           {SoundSubCategory::FEMALE, String("female")},
                                           {SoundSubCategory::PAD, String("pad")},
                                           {SoundSubCategory::PLUCKED, String("plucked")},

                                           {SoundSubCategory::FOUR_PIECE, String("4_piece")},
                                           {SoundSubCategory::FIVE_PIECE, String("5_piece")},

                                           {SoundSubCategory::TEMPLE, String("temple")},
                                           {SoundSubCategory::MILITARY, String("military")},
                                           {SoundSubCategory::RIDE, String("ride")},
                                           {SoundSubCategory::SLEIGH, String("sleigh")},
                                           {SoundSubCategory::COW, String("cow")},
                                           {SoundSubCategory::AGOGO, String("agogo")},
                                           {SoundSubCategory::MARCHING, String("marching")},
                                           {SoundSubCategory::SHOW_STYLE, String("show_style")},
                                           {SoundSubCategory::OPERA, String("opera")},
                                           {SoundSubCategory::CHINA, String("china")},

                                           {SoundSubCategory::SPLASH, String("splash")},
                                           {SoundSubCategory::CRASH, String("crash")},
                                           {SoundSubCategory::PLATE, String("plate")},
                                           {SoundSubCategory::BOWL, String("bowl")},
                                           {SoundSubCategory::FRAME, String("frame")},
                                           {SoundSubCategory::SLIT, String("slit")},
                                           {SoundSubCategory::LOG, String("log")},
                                           {SoundSubCategory::OCEAN, String("ocean")},
                                           {SoundSubCategory::FIELD, String("field")},
                                           {SoundSubCategory::SNARE, String("snare")},
                                           {SoundSubCategory::BRAKE, String("brake")},
                                           {SoundSubCategory::SLIDE, String("slide")},
                                           {SoundSubCategory::POCKET, String("pocket")},
                                           {SoundSubCategory::GARKLEIN, String("garklein")},
                                           {SoundSubCategory::TOY, String("toy")},
                                           {SoundSubCategory::STRING, String("string")},
                                           {SoundSubCategory::TWELVE_STRING, String("twelve_string")},

                                           {SoundSubCategory::GRAND, String("grand")},
                                           {SoundSubCategory::HONKY_TONK, String("honky_tonk")},
                                           {SoundSubCategory::UPRIGHT, String("upright")},
                                           {SoundSubCategory::PRIMA, String("prima")},
                                           {SoundSubCategory::SECUNDA, String("secunda")},

                                           {SoundSubCategory::ELECTRIC, String("electric")},
                                           {SoundSubCategory::ELECTRONIC, String("electronic")},
                                           {SoundSubCategory::ACOUSTIC, String("acoustic")},
                                           {SoundSubCategory::FRETLESS, String("fretless")},
                                           {SoundSubCategory::PEDAL, String("pedal")},
                                           {SoundSubCategory::STEEL, String("steel")},
                                           {SoundSubCategory::METAL, String("metal")},
                                           {SoundSubCategory::IRON, String("iron")},
                                           {SoundSubCategory::BRASS, String("brass")},
                                           {SoundSubCategory::TIN, String("tin")},
                                           {SoundSubCategory::NYLON, String("nylon")},
                                           {SoundSubCategory::WOODEN, String("wooden")},
                                           {SoundSubCategory::SANDPAPER, String("sandpaper")},
                                           {SoundSubCategory::GLASS, String("glass")},
                                           {SoundSubCategory::SHELL, String("shell")},
                                           {SoundSubCategory::WIND, String("wind")},
                                           {SoundSubCategory::SOFT, String("soft")},

                                           {SoundSubCategory::TREBLE, String("treble")},
                                           {SoundSubCategory::DIATONIC, String("diatonic")},
                                           {SoundSubCategory::CHROMATIC, String("chromatic")},
                                           {SoundSubCategory::OCTAVE, String("octave")},

                                           {SoundSubCategory::PICCOLO, String("piccolo")},
                                           {SoundSubCategory::ALTO, String("alto")},
                                           {SoundSubCategory::TENOR, String("tenor")},
                                           {SoundSubCategory::BARITONE, String("baritone")},
                                           {SoundSubCategory::SOPRANO, String("soprano")},
                                           {SoundSubCategory::MEZZO_SOPRANO, String("mezzo_soprano")},
                                           {SoundSubCategory::SOPRANINO, String("sopranino")},
                                           {SoundSubCategory::SOPRANISSIMO, String("sopranissimo")},
                                           {SoundSubCategory::COUNTER_TENOR, String("counter_tenor")},
                                           {SoundSubCategory::CONTRA, String("contra")},
                                           {SoundSubCategory::CONTRA_ALTO, String("contra_alto")},
                                           {SoundSubCategory::SUB_CONTRA_ALTO, String("sub_contra_alto")},
                                           {SoundSubCategory::CONTRA_BASS, String("contra_bass")},
                                           {SoundSubCategory::SUB_CONTRA_BASS, String("sub_contra_bass")},
                                           {SoundSubCategory::DOUBLE_CONTRA_BASS, String("double_contra_bass")},
                                           {SoundSubCategory::BASS, String("bass")},
                                           {SoundSubCategory::BOWED, String("bowed")},
                                           {SoundSubCategory::GREAT_BASS, String("great_bass")},
                                           {SoundSubCategory::HYPER_BASS, String("hyper_bass")},
                                           {SoundSubCategory::MELODY, String("melody")},

                                           {SoundSubCategory::FX_GOBLINS, String("fx_goblins")},
                                           {SoundSubCategory::FX_ATMOSPHERE, String("fx_atmosphere")},
                                           {SoundSubCategory::FX_BRIGHTNESS, String("fx_brightness")},
                                           {SoundSubCategory::FX_CRYSTAL, String("fx_crystal")},
                                           {SoundSubCategory::FX_ECHOES, String("fx_echoes")},
                                           {SoundSubCategory::FX_RAIN, String("fx_rain")},
                                           {SoundSubCategory::FX_SCI_FI, String("fx_scifi")},
                                           {SoundSubCategory::FX_SOUND_TRACK, String("fx_soundtrack")},

                                           {SoundSubCategory::SWEEP, String("sweep")},
                                           {SoundSubCategory::WARM, String("warm")},
                                           {SoundSubCategory::NEW_AGE, String("new_age")},
                                           {SoundSubCategory::POLYSYNTH, String("polysynth")},
                                           {SoundSubCategory::HALO, String("halo")},
                                           {SoundSubCategory::METALLIC, String("metallic")},
                                           {SoundSubCategory::CHOIR, String("choir")},

                                           {SoundSubCategory::SINE_WAVE, String("sine_wave")},
                                           {SoundSubCategory::SQUARE_WAVE, String("square_wave")},
                                           {SoundSubCategory::SAWTOOTH_WAVE, String("sawtooth_wave")},

                                           {SoundSubCategory::PRIMARY, String("primary")},
                                           {SoundSubCategory::SECONDARY, String("secondary")},
                                           {SoundSubCategory::SECTION, String("section")},

                                           {SoundSubCategory::IN_C, String("in_c")},
                                           {SoundSubCategory::IN_D, String("in_d")},
                                           {SoundSubCategory::IN_D_FLAT, String("in_d_flat")},
                                           {SoundSubCategory::IN_E, String("in_e")},
                                           {SoundSubCategory::IN_E_FLAT, String("in_e_flat")},
                                           {SoundSubCategory::IN_F, String("in_f")},
                                           {SoundSubCategory::IN_G, String("in_g")},
                                           {SoundSubCategory::IN_G_FLAT, String("in_g_flat")},
                                           {SoundSubCategory::IN_A, String("in_a")},
                                           {SoundSubCategory::IN_A_FLAT, String("in_a_flat")},
                                           {SoundSubCategory::IN_B, String("in_b")},
                                           {SoundSubCategory::IN_B_FLAT, String("in_b_flat")},

                                           {SoundSubCategory::LAST, String("last")}};
        return Map::from_span(entries);
    }();
    return map;
}

} // namespace

const String &sound_id_to_string(const SoundId id) {
    const auto &map = id_strings();
    const auto search = map.find(id);
    if (search == map.cend()) {
        return map.at(SoundId::UNKNOWN);
    }
    return search->second;
}

SoundId sound_id_from_string(const String &str) {
    if (str.empty()) {
        return SoundId::UNDEFINED;
    }
    const auto &map = id_strings();
    const auto search = loia::find_if(map.cbegin(), map.cend(), [&str](const auto &pair) { return pair.second == str; });
    if (search == map.cend()) {
        return SoundId::UNKNOWN;
    }
    return search->first;
}

const String &sound_category_to_string(const SoundCategory category) {
    const auto &map = category_strings();
    const auto search = map.find(category);
    if (search == map.cend()) {
        static const String undefined_category_str("undefined");
        return undefined_category_str;
    }
    return search->second;
}

SoundCategory sound_category_from_string(const String &str) {
    const auto &map = category_strings();
    const auto search = loia::find_if(map.cbegin(), map.cend(), [&str](const auto &pair) { return pair.second == str; });
    if (search == map.cend()) {
        return SoundCategory::UNDEFINED;
    }
    return search->first;
}

const String &sound_sub_category_to_string(const SoundSubCategory &sub_category) {
    const auto &map = subcategory_strings();
    const auto search = map.find(sub_category);
    if (search == map.cend()) {
        return map.at(SoundSubCategory::UNKNOWN);
    }
    return search->second;
}

SoundSubCategory sound_sub_category_from_string(const String &str) {
    if (str.empty()) {
        return SoundSubCategory::UNDEFINED;
    }
    const auto &map = subcategory_strings();
    const auto search = loia::find_if(map.cbegin(), map.cend(), [&str](const auto &pair) { return pair.second == str; });
    if (search == map.cend()) {
        return SoundSubCategory::UNKNOWN;
    }
    return search->first;
}

} // namespace muse::mpe
