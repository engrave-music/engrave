// SPDX-License-Identifier: GPL-3.0-only

module engrave.mpe;

import loia;
import engrave.base;

namespace engrave::base::mpe {
namespace {

const loia::HashMap<SoundId, loia::String> &id_strings() {
    static const auto map = [] {
        using Map = loia::HashMap<SoundId, loia::String>;
        const Map::value_type entries[] = {{SoundId::UNDEFINED, loia::String("undefined")},
                                           {SoundId::UNKNOWN, loia::String("unknown")},
                                           {SoundId::ACCORDION, loia::String("accordion")},
                                           {SoundId::BANDONEON, loia::String("bandoneon")},
                                           {SoundId::CONCERTINA, loia::String("concertina")},
                                           {SoundId::HARMONICA, loia::String("harmonica")},
                                           {SoundId::MELODICA, loia::String("melodica")},
                                           {SoundId::SHENG, loia::String("sheng")},
                                           {SoundId::CELESTA, loia::String("celesta")},
                                           {SoundId::CLAVICHORD, loia::String("clavichord")},
                                           {SoundId::HARPSICHORD, loia::String("harpsichord")},
                                           {SoundId::VIRGINAL, loia::String("virginal")},
                                           {SoundId::PIANO, loia::String("piano")},
                                           {SoundId::ORGAN, loia::String("organ")},
                                           {SoundId::HARMONIUM, loia::String("harmonium")},
                                           {SoundId::SYNTHESIZER, loia::String("synthesizer")},
                                           {SoundId::THEREMIN, loia::String("theremin")},
                                           {SoundId::ONDES_MARTENOT, loia::String("ondes_martenot")},

                                           {SoundId::HARP, loia::String("harp")},
                                           {SoundId::CAVAQUINHO, loia::String("cavaquinho")},
                                           {SoundId::GUITAR, loia::String("guitar")},
                                           {SoundId::BASS_GUITAR, loia::String("bass_guitar")},
                                           {SoundId::BANJO, loia::String("banjo")},
                                           {SoundId::UKULELE, loia::String("ukulele")},
                                           {SoundId::MANDOLIN, loia::String("mandolin")},
                                           {SoundId::MTN_DULCIMER, loia::String("mtn_dulcimer")},
                                           {SoundId::LUTE, loia::String("lute")},
                                           {SoundId::THEORBO, loia::String("theorbo")},
                                           {SoundId::ARCHLUTE, loia::String("archlute")},
                                           {SoundId::BALALAIKA, loia::String("balalaika")},
                                           {SoundId::GUZHENG, loia::String("guzheng")},
                                           {SoundId::GUQIN, loia::String("guqin")},
                                           {SoundId::PIPA, loia::String("pipa")},
                                           {SoundId::YANGQIN, loia::String("yangqin")},
                                           {SoundId::KOTO, loia::String("koto")},
                                           {SoundId::OUD, loia::String("oud")},
                                           {SoundId::SHAMISEN, loia::String("shamisen")},
                                           {SoundId::SITAR, loia::String("sitar")},
                                           {SoundId::PRIM, loia::String("prim")},
                                           {SoundId::BRAC, loia::String("brac")},
                                           {SoundId::BUGARIJA, loia::String("bugarija")},
                                           {SoundId::BERDA, loia::String("berda")},
                                           {SoundId::CELO, loia::String("celo")},
                                           {SoundId::BANDURRIA, loia::String("bandurria")},
                                           {SoundId::LAUD, loia::String("laud")},
                                           {SoundId::STRINGS_GROUP, loia::String("strings_group")},
                                           {SoundId::VIOLIN, loia::String("violin")},
                                           {SoundId::VIOLA, loia::String("viola")},
                                           {SoundId::VIOLA_DA_GAMBA, loia::String("viola_dagamba")},
                                           {SoundId::VIOLONCELLO, loia::String("violoncello")},
                                           {SoundId::VIOL, loia::String("viol")},
                                           {SoundId::PARDESSUS_VIOL, loia::String("pardessus_viol")},
                                           {SoundId::BARYTON, loia::String("baryton")},
                                           {SoundId::VIOLONE, loia::String("violone")},
                                           {SoundId::NYCKELHARPA, loia::String("nyckelharpa")},
                                           {SoundId::ERHU, loia::String("erhu")},
                                           {SoundId::AJAENG, loia::String("ajaeng")},
                                           {SoundId::GAYAGEUM, loia::String("gayageum")},
                                           {SoundId::CONTRABASS, loia::String("contrabass")},
                                           {SoundId::OCTOBASS, loia::String("octobass")},
                                           {SoundId::TIMPLE_CANARIO, loia::String("timple_canario")},

                                           {SoundId::WINDS_GROUP, loia::String("winds_group")},
                                           {SoundId::PICCOLO, loia::String("piccolo")},
                                           {SoundId::DULZAINA, loia::String("dulzaina")},
                                           {SoundId::HECKELPHONE, loia::String("heckelphone")},
                                           {SoundId::HECKELPHONE_CLARINET, loia::String("heckelphone_clarinet")},
                                           {SoundId::OBOE, loia::String("oboe")},
                                           {SoundId::LUPOPHONE, loia::String("lupophone")},
                                           {SoundId::FLUTE, loia::String("flute")},
                                           {SoundId::PAN_FLUTE, loia::String("pan_flute")},
                                           {SoundId::DANSO, loia::String("danso")},
                                           {SoundId::DAEGEUM, loia::String("daegeum")},
                                           {SoundId::TRAVERSO, loia::String("traverso")},
                                           {SoundId::DIZI, loia::String("dizi")},
                                           {SoundId::SHAKUHACHI, loia::String("shakuhachi")},
                                           {SoundId::HICHIRIKI, loia::String("hichiriki")},
                                           {SoundId::SHO, loia::String("sho")},
                                           {SoundId::FIFE, loia::String("fife")},
                                           {SoundId::WHISTLE, loia::String("whistle")},
                                           {SoundId::FLAGEOLET, loia::String("flageolet")},
                                           {SoundId::RECORDER, loia::String("recorder")},
                                           {SoundId::OCARINA, loia::String("ocarina")},
                                           {SoundId::GEMSHORN, loia::String("gemshorn")},
                                           {SoundId::QUENA, loia::String("quena")},
                                           {SoundId::HORN, loia::String("horn")},
                                           {SoundId::BASSETHORN, loia::String("bassethorn")},
                                           {SoundId::SHAWM, loia::String("shawm")},
                                           {SoundId::CROMORNE, loia::String("cromorne")},
                                           {SoundId::CRUMHORN, loia::String("crumhorn")},
                                           {SoundId::CORNAMUSE, loia::String("cornamuse")},
                                           {SoundId::KELHORN, loia::String("kelhorn")},
                                           {SoundId::RAUSCHPFEIFE, loia::String("rauschpfeife")},
                                           {SoundId::DUDUK, loia::String("duduk")},
                                           {SoundId::SHENAI, loia::String("shenai")},
                                           {SoundId::CLARINET, loia::String("clarinet")},
                                           {SoundId::CHALUMEAU, loia::String("chalumeau")},
                                           {SoundId::XAPHOON, loia::String("xaphoon")},
                                           {SoundId::TAROGATO, loia::String("tarogato")},
                                           {SoundId::OCTAVIN, loia::String("octavin")},
                                           {SoundId::SAXOPHONE, loia::String("saxophone")},
                                           {SoundId::AULOCHROME, loia::String("aulochrome")},
                                           {SoundId::BASSOON, loia::String("bassoon")},
                                           {SoundId::CONTRABASSOON, loia::String("contrabassoon")},
                                           {SoundId::DULCIAN, loia::String("dulcian")},
                                           {SoundId::RACKETT, loia::String("rackett")},
                                           {SoundId::SARRUSOPHONE, loia::String("sarrusophone")},
                                           {SoundId::BAGPIPE, loia::String("bagpipe")},
                                           {SoundId::TUBA, loia::String("tuba")},
                                           {SoundId::CORNET, loia::String("cornet")},
                                           {SoundId::POSTHORN, loia::String("posthorn")},
                                           {SoundId::BRASS_GROUP, loia::String("brass_group")},
                                           {SoundId::TRUMPET, loia::String("trumpet")},
                                           {SoundId::BUGLE, loia::String("bugle")},
                                           {SoundId::MELLOPHONE_BUGLE, loia::String("mellophone_bugle")},
                                           {SoundId::EUPHONIUM_BUGLE, loia::String("euphonium_bugle")},
                                           {SoundId::EUPHONIUM, loia::String("euphonium")},
                                           {SoundId::FISCORN, loia::String("fiscorn")},
                                           {SoundId::FLUGELHORN, loia::String("flugelhorn")},
                                           {SoundId::KUHLOHORN, loia::String("kuhlohorn")},
                                           {SoundId::OPHICLEIDE, loia::String("ophicleide")},
                                           {SoundId::CORNETTINO, loia::String("cornettino")},
                                           {SoundId::CORNETT, loia::String("cornett")},
                                           {SoundId::SERPENT, loia::String("serpent")},
                                           {SoundId::TROMBONE, loia::String("trombone")},
                                           {SoundId::CIMBASSO, loia::String("cimbasso")},
                                           {SoundId::SACKBUT, loia::String("sackbut")},
                                           {SoundId::SOUSAPHONE, loia::String("sousaphone")},
                                           {SoundId::HELICON, loia::String("helicon")},
                                           {SoundId::CONCH, loia::String("conch")},
                                           {SoundId::SAXHORN, loia::String("saxhorn")},
                                           {SoundId::HORAGAI, loia::String("horagai")},
                                           {SoundId::ALPHORN, loia::String("alphorn")},
                                           {SoundId::RAG_DUNG, loia::String("rag_dung")},
                                           {SoundId::DIDGERIDOO, loia::String("didgeridoo")},
                                           {SoundId::SHOFAR, loia::String("shofar")},
                                           {SoundId::VUVUZELA, loia::String("vuvuzela")},

                                           {SoundId::TIMPANI, loia::String("timpani")},
                                           {SoundId::ROTO_TOMS, loia::String("roto_toms")},
                                           {SoundId::TUBAPHONE, loia::String("tubaphone")},
                                           {SoundId::STEEL_DRUMS, loia::String("steel_drums")},
                                           {SoundId::GLOCKENSPIEL, loia::String("glockenspiel")},
                                           {SoundId::XYLOPHONE, loia::String("xylophone")},
                                           {SoundId::XYLOMARIMBA, loia::String("xylomarimba")},
                                           {SoundId::VIBRAPHONE, loia::String("vibraphone")},
                                           {SoundId::DULCIMER, loia::String("dulcimer")},
                                           {SoundId::CIMBALOM, loia::String("cimbalom")},
                                           {SoundId::MARIMBA, loia::String("marimba")},
                                           {SoundId::CROTALES, loia::String("crotales")},
                                           {SoundId::CHIMES, loia::String("chimes")},
                                           {SoundId::CARILLON, loia::String("carillon")},
                                           {SoundId::GONG, loia::String("gong")},
                                           {SoundId::METALLOPHONE, loia::String("metallophone")},
                                           {SoundId::FLEXATONE, loia::String("flexatone")},
                                           {SoundId::MUSICAL_SAW, loia::String("musical_saw")},
                                           {SoundId::MUSICAL_GLASSES, loia::String("musical_glasses")},
                                           {SoundId::KLAXON_HORNS, loia::String("klaxon_horns")},
                                           {SoundId::KALIMBA, loia::String("kalimba")},
                                           {SoundId::BONGOS, loia::String("bongos")},
                                           {SoundId::XIAOGU, loia::String("xiaogu")},
                                           {SoundId::BANGU, loia::String("bangu")},
                                           {SoundId::DAGU, loia::String("dagu")},
                                           {SoundId::DALUO, loia::String("daluo")},
                                           {SoundId::XIAOLUO, loia::String("xiaoluo")},
                                           {SoundId::BAN, loia::String("ban")},
                                           {SoundId::DABO, loia::String("dabo")},
                                           {SoundId::NAOBO, loia::String("naobo")},
                                           {SoundId::BANGZI, loia::String("bangzi")},
                                           {SoundId::JANGGU, loia::String("janggu")},
                                           {SoundId::BUK, loia::String("buk")},
                                           {SoundId::SAMUL_BUK, loia::String("samul_buk")},
                                           {SoundId::SAMUL_JANGGU, loia::String("samul_janggu")},
                                           {SoundId::SANJO_JANGGU, loia::String("sanjo_janggu")},
                                           {SoundId::SORI_BUK, loia::String("sori_buk")},
                                           {SoundId::SOGO, loia::String("sogo")},
                                           {SoundId::KKWAENGGWARI, loia::String("kkwaenggwari")},
                                           {SoundId::JING, loia::String("jing")},
                                           {SoundId::TOM_TOMS, loia::String("tom_toms")},
                                           {SoundId::KO_TSUZUMI, loia::String("ko_tsuzumi")},
                                           {SoundId::O_TSUZUMI, loia::String("o_tsuzumi")},
                                           {SoundId::KAKKO, loia::String("kakko")},
                                           {SoundId::SHIME_DAIKO, loia::String("shime_daiko")},
                                           {SoundId::MIYA_DAIKO, loia::String("miya_daiko")},
                                           {SoundId::TSURI_DAIKO, loia::String("tsuri_daiko")},
                                           {SoundId::OKEDO_DAIKO, loia::String("okedo_daiko")},
                                           {SoundId::KANE, loia::String("kane")},
                                           {SoundId::SHOKO, loia::String("shoko")},
                                           {SoundId::CONGA, loia::String("conga")},
                                           {SoundId::DJEMBE, loia::String("djembe")},
                                           {SoundId::DOUMBEK, loia::String("doumbek")},
                                           {SoundId::CAJON, loia::String("cajon")},
                                           {SoundId::CUICA, loia::String("cuica")},
                                           {SoundId::DRUMSET, loia::String("drumset")},
                                           {SoundId::DRUM, loia::String("drum")},
                                           {SoundId::TABLAS, loia::String("tablas")},
                                           {SoundId::TIMBALES, loia::String("timbales")},
                                           {SoundId::ANVIL, loia::String("anvil")},
                                           {SoundId::BELL_TREE, loia::String("bell_tree")},
                                           {SoundId::BELL, loia::String("bell")},
                                           {SoundId::CHAIN, loia::String("chain")},
                                           {SoundId::CYMBAL, loia::String("cymbal")},
                                           {SoundId::HI_HAT, loia::String("hi_hat")},
                                           {SoundId::PIPE, loia::String("pipe")},
                                           {SoundId::MARK_TREE, loia::String("mark_tree")},
                                           {SoundId::CASTANET, loia::String("castanet")},
                                           {SoundId::TAM_TAM, loia::String("tam_tam")},
                                           {SoundId::THUNDERSHEET, loia::String("thunder_sheet")},
                                           {SoundId::TRIANGLE, loia::String("triangle")},
                                           {SoundId::CLAVES, loia::String("claves")},
                                           {SoundId::GUIRO, loia::String("guiro")},
                                           {SoundId::BLOCK, loia::String("block")},
                                           {SoundId::CABASA, loia::String("cabasa")},
                                           {SoundId::MARACA, loia::String("maraca")},
                                           {SoundId::QUIJADA, loia::String("quijada")},
                                           {SoundId::RATCHET, loia::String("ratchet")},
                                           {SoundId::SHAKER, loia::String("shaker")},
                                           {SoundId::SHEKERE, loia::String("shekere")},
                                           {SoundId::STONES, loia::String("stones")},
                                           {SoundId::TAMBOURINE, loia::String("tambourine")},
                                           {SoundId::TUBO, loia::String("tubo")},
                                           {SoundId::VIBRASLAP, loia::String("vibraslap")},
                                           {SoundId::WHIP, loia::String("whip")},
                                           {SoundId::CANNON, loia::String("cannon")},
                                           {SoundId::BIRD_CALL, loia::String("bird_call")},
                                           {SoundId::SNAP, loia::String("snap")},
                                           {SoundId::CLAP, loia::String("clap")},
                                           {SoundId::SLAP, loia::String("slap")},
                                           {SoundId::STAMP, loia::String("stamp")},
                                           {SoundId::CHOIR, loia::String("choir")},
                                           {SoundId::KAZOO, loia::String("kazoo")},
                                           {SoundId::TAIKO, loia::String("taiko")},
                                           {SoundId::METRONOME, loia::String("metronome")},
                                           {SoundId::LAST, loia::String("last")}};
        return Map::from_span(entries);
    }();
    return map;
}

const loia::HashMap<SoundCategory, loia::String> &category_strings() {
    static const auto map = [] {
        using Map = loia::HashMap<SoundCategory, loia::String>;
        const Map::value_type entries[] = {
            {SoundCategory::KEYBOARDS, loia::String("keyboards")}, {SoundCategory::STRINGS, loia::String("strings")},
            {SoundCategory::WINDS, loia::String("winds")},         {SoundCategory::PERCUSSIONS, loia::String("percussions")},
            {SoundCategory::VOICES, loia::String("voices")},       {SoundCategory::LAST, loia::String("last")}};
        return Map::from_span(entries);
    }();
    return map;
}

const loia::HashMap<SoundSubCategory, loia::String> &subcategory_strings() {
    static const auto map = [] {
        using Map = loia::HashMap<SoundSubCategory, loia::String>;
        const Map::value_type entries[] = {{SoundSubCategory::UNDEFINED, loia::String("undefined")},
                                           {SoundSubCategory::UNKNOWN, loia::String("unknown")},
                                           {SoundSubCategory::ENGLISH, loia::String("english")},
                                           {SoundSubCategory::ARMENIAN, loia::String("armenian")},
                                           {SoundSubCategory::ALPINE, loia::String("alpine")},
                                           {SoundSubCategory::AUSTRALIAN, loia::String("australian")},
                                           {SoundSubCategory::IRISH, loia::String("irish")},
                                           {SoundSubCategory::FRENCH, loia::String("french")},
                                           {SoundSubCategory::CHINESE, loia::String("chinese")},
                                           {SoundSubCategory::VIENNA, loia::String("vienna")},
                                           {SoundSubCategory::GREEK, loia::String("greek")},
                                           {SoundSubCategory::JAPANESE, loia::String("japanese")},
                                           {SoundSubCategory::KOREAN, loia::String("korean")},
                                           {SoundSubCategory::TIBETAN, loia::String("tibetan")},
                                           {SoundSubCategory::AFRICAN, loia::String("african")},
                                           {SoundSubCategory::INDIAN, loia::String("indian")},
                                           {SoundSubCategory::SPANISH, loia::String("spanish")},
                                           {SoundSubCategory::CASTILIAN, loia::String("castilian")},
                                           {SoundSubCategory::SWEDISH, loia::String("swedish")},
                                           {SoundSubCategory::HUNGARIAN, loia::String("hungarian")},
                                           {SoundSubCategory::ROMANIAN, loia::String("romanian")},
                                           {SoundSubCategory::CENTRAL_EUROPEAN, loia::String("central_european")},

                                           {SoundSubCategory::BAROQUE, loia::String("baroque")},
                                           {SoundSubCategory::CLASSICAL, loia::String("classical")},
                                           {SoundSubCategory::MODERN, loia::String("modern")},
                                           {SoundSubCategory::ORCHESTRAL, loia::String("orchestral")},

                                           {SoundSubCategory::HAMMOND, loia::String("hammond")},
                                           {SoundSubCategory::WAGNER, loia::String("wagner")},
                                           {SoundSubCategory::ORFF, loia::String("orff")},
                                           {SoundSubCategory::HUANG, loia::String("huang")},
                                           {SoundSubCategory::HOHNER, loia::String("hohner")},

                                           {SoundSubCategory::PERCUSSIVE, loia::String("percussive")},
                                           {SoundSubCategory::PIPED, loia::String("piped")},
                                           {SoundSubCategory::ROTARY, loia::String("rotary")},
                                           {SoundSubCategory::REED, loia::String("reed")},
                                           {SoundSubCategory::FOOT, loia::String("foot")},
                                           {SoundSubCategory::HAND, loia::String("hand")},
                                           {SoundSubCategory::FINGER, loia::String("finger")},
                                           {SoundSubCategory::BOY, loia::String("boy")},
                                           {SoundSubCategory::GIRL, loia::String("girl")},
                                           {SoundSubCategory::MALE, loia::String("male")},
                                           {SoundSubCategory::FEMALE, loia::String("female")},
                                           {SoundSubCategory::PAD, loia::String("pad")},
                                           {SoundSubCategory::PLUCKED, loia::String("plucked")},

                                           {SoundSubCategory::FOUR_PIECE, loia::String("4_piece")},
                                           {SoundSubCategory::FIVE_PIECE, loia::String("5_piece")},

                                           {SoundSubCategory::TEMPLE, loia::String("temple")},
                                           {SoundSubCategory::MILITARY, loia::String("military")},
                                           {SoundSubCategory::RIDE, loia::String("ride")},
                                           {SoundSubCategory::SLEIGH, loia::String("sleigh")},
                                           {SoundSubCategory::COW, loia::String("cow")},
                                           {SoundSubCategory::AGOGO, loia::String("agogo")},
                                           {SoundSubCategory::MARCHING, loia::String("marching")},
                                           {SoundSubCategory::SHOW_STYLE, loia::String("show_style")},
                                           {SoundSubCategory::OPERA, loia::String("opera")},
                                           {SoundSubCategory::CHINA, loia::String("china")},

                                           {SoundSubCategory::SPLASH, loia::String("splash")},
                                           {SoundSubCategory::CRASH, loia::String("crash")},
                                           {SoundSubCategory::PLATE, loia::String("plate")},
                                           {SoundSubCategory::BOWL, loia::String("bowl")},
                                           {SoundSubCategory::FRAME, loia::String("frame")},
                                           {SoundSubCategory::SLIT, loia::String("slit")},
                                           {SoundSubCategory::LOG, loia::String("log")},
                                           {SoundSubCategory::OCEAN, loia::String("ocean")},
                                           {SoundSubCategory::FIELD, loia::String("field")},
                                           {SoundSubCategory::SNARE, loia::String("snare")},
                                           {SoundSubCategory::BRAKE, loia::String("brake")},
                                           {SoundSubCategory::SLIDE, loia::String("slide")},
                                           {SoundSubCategory::POCKET, loia::String("pocket")},
                                           {SoundSubCategory::GARKLEIN, loia::String("garklein")},
                                           {SoundSubCategory::TOY, loia::String("toy")},
                                           {SoundSubCategory::STRING, loia::String("string")},
                                           {SoundSubCategory::TWELVE_STRING, loia::String("twelve_string")},

                                           {SoundSubCategory::GRAND, loia::String("grand")},
                                           {SoundSubCategory::HONKY_TONK, loia::String("honky_tonk")},
                                           {SoundSubCategory::UPRIGHT, loia::String("upright")},
                                           {SoundSubCategory::PRIMA, loia::String("prima")},
                                           {SoundSubCategory::SECUNDA, loia::String("secunda")},

                                           {SoundSubCategory::ELECTRIC, loia::String("electric")},
                                           {SoundSubCategory::ELECTRONIC, loia::String("electronic")},
                                           {SoundSubCategory::ACOUSTIC, loia::String("acoustic")},
                                           {SoundSubCategory::FRETLESS, loia::String("fretless")},
                                           {SoundSubCategory::PEDAL, loia::String("pedal")},
                                           {SoundSubCategory::STEEL, loia::String("steel")},
                                           {SoundSubCategory::METAL, loia::String("metal")},
                                           {SoundSubCategory::IRON, loia::String("iron")},
                                           {SoundSubCategory::BRASS, loia::String("brass")},
                                           {SoundSubCategory::TIN, loia::String("tin")},
                                           {SoundSubCategory::NYLON, loia::String("nylon")},
                                           {SoundSubCategory::WOODEN, loia::String("wooden")},
                                           {SoundSubCategory::SANDPAPER, loia::String("sandpaper")},
                                           {SoundSubCategory::GLASS, loia::String("glass")},
                                           {SoundSubCategory::SHELL, loia::String("shell")},
                                           {SoundSubCategory::WIND, loia::String("wind")},
                                           {SoundSubCategory::SOFT, loia::String("soft")},

                                           {SoundSubCategory::TREBLE, loia::String("treble")},
                                           {SoundSubCategory::DIATONIC, loia::String("diatonic")},
                                           {SoundSubCategory::CHROMATIC, loia::String("chromatic")},
                                           {SoundSubCategory::OCTAVE, loia::String("octave")},

                                           {SoundSubCategory::PICCOLO, loia::String("piccolo")},
                                           {SoundSubCategory::ALTO, loia::String("alto")},
                                           {SoundSubCategory::TENOR, loia::String("tenor")},
                                           {SoundSubCategory::BARITONE, loia::String("baritone")},
                                           {SoundSubCategory::SOPRANO, loia::String("soprano")},
                                           {SoundSubCategory::MEZZO_SOPRANO, loia::String("mezzo_soprano")},
                                           {SoundSubCategory::SOPRANINO, loia::String("sopranino")},
                                           {SoundSubCategory::SOPRANISSIMO, loia::String("sopranissimo")},
                                           {SoundSubCategory::COUNTER_TENOR, loia::String("counter_tenor")},
                                           {SoundSubCategory::CONTRA, loia::String("contra")},
                                           {SoundSubCategory::CONTRA_ALTO, loia::String("contra_alto")},
                                           {SoundSubCategory::SUB_CONTRA_ALTO, loia::String("sub_contra_alto")},
                                           {SoundSubCategory::CONTRA_BASS, loia::String("contra_bass")},
                                           {SoundSubCategory::SUB_CONTRA_BASS, loia::String("sub_contra_bass")},
                                           {SoundSubCategory::DOUBLE_CONTRA_BASS, loia::String("double_contra_bass")},
                                           {SoundSubCategory::BASS, loia::String("bass")},
                                           {SoundSubCategory::BOWED, loia::String("bowed")},
                                           {SoundSubCategory::GREAT_BASS, loia::String("great_bass")},
                                           {SoundSubCategory::HYPER_BASS, loia::String("hyper_bass")},
                                           {SoundSubCategory::MELODY, loia::String("melody")},

                                           {SoundSubCategory::FX_GOBLINS, loia::String("fx_goblins")},
                                           {SoundSubCategory::FX_ATMOSPHERE, loia::String("fx_atmosphere")},
                                           {SoundSubCategory::FX_BRIGHTNESS, loia::String("fx_brightness")},
                                           {SoundSubCategory::FX_CRYSTAL, loia::String("fx_crystal")},
                                           {SoundSubCategory::FX_ECHOES, loia::String("fx_echoes")},
                                           {SoundSubCategory::FX_RAIN, loia::String("fx_rain")},
                                           {SoundSubCategory::FX_SCI_FI, loia::String("fx_scifi")},
                                           {SoundSubCategory::FX_SOUND_TRACK, loia::String("fx_soundtrack")},

                                           {SoundSubCategory::SWEEP, loia::String("sweep")},
                                           {SoundSubCategory::WARM, loia::String("warm")},
                                           {SoundSubCategory::NEW_AGE, loia::String("new_age")},
                                           {SoundSubCategory::POLYSYNTH, loia::String("polysynth")},
                                           {SoundSubCategory::HALO, loia::String("halo")},
                                           {SoundSubCategory::METALLIC, loia::String("metallic")},
                                           {SoundSubCategory::CHOIR, loia::String("choir")},

                                           {SoundSubCategory::SINE_WAVE, loia::String("sine_wave")},
                                           {SoundSubCategory::SQUARE_WAVE, loia::String("square_wave")},
                                           {SoundSubCategory::SAWTOOTH_WAVE, loia::String("sawtooth_wave")},

                                           {SoundSubCategory::PRIMARY, loia::String("primary")},
                                           {SoundSubCategory::SECONDARY, loia::String("secondary")},
                                           {SoundSubCategory::SECTION, loia::String("section")},

                                           {SoundSubCategory::IN_C, loia::String("in_c")},
                                           {SoundSubCategory::IN_D, loia::String("in_d")},
                                           {SoundSubCategory::IN_D_FLAT, loia::String("in_d_flat")},
                                           {SoundSubCategory::IN_E, loia::String("in_e")},
                                           {SoundSubCategory::IN_E_FLAT, loia::String("in_e_flat")},
                                           {SoundSubCategory::IN_F, loia::String("in_f")},
                                           {SoundSubCategory::IN_G, loia::String("in_g")},
                                           {SoundSubCategory::IN_G_FLAT, loia::String("in_g_flat")},
                                           {SoundSubCategory::IN_A, loia::String("in_a")},
                                           {SoundSubCategory::IN_A_FLAT, loia::String("in_a_flat")},
                                           {SoundSubCategory::IN_B, loia::String("in_b")},
                                           {SoundSubCategory::IN_B_FLAT, loia::String("in_b_flat")},

                                           {SoundSubCategory::LAST, loia::String("last")}};
        return Map::from_span(entries);
    }();
    return map;
}

} // namespace

const loia::String &sound_id_to_string(const SoundId id) {
    const auto &map = id_strings();
    const auto search = map.find(id);
    if (search == map.cend()) {
        return map.at(SoundId::UNKNOWN);
    }
    return search->second;
}

SoundId sound_id_from_string(loia::StrView str) {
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

const loia::String &sound_category_to_string(const SoundCategory category) {
    const auto &map = category_strings();
    const auto search = map.find(category);
    if (search == map.cend()) {
        static const loia::String undefined_category_str("undefined");
        return undefined_category_str;
    }
    return search->second;
}

SoundCategory sound_category_from_string(loia::StrView str) {
    const auto &map = category_strings();
    const auto search = loia::find_if(map.cbegin(), map.cend(), [&str](const auto &pair) { return pair.second == str; });
    if (search == map.cend()) {
        return SoundCategory::UNDEFINED;
    }
    return search->first;
}

const loia::String &sound_sub_category_to_string(const SoundSubCategory &sub_category) {
    const auto &map = subcategory_strings();
    const auto search = map.find(sub_category);
    if (search == map.cend()) {
        return map.at(SoundSubCategory::UNKNOWN);
    }
    return search->second;
}

SoundSubCategory sound_sub_category_from_string(loia::StrView str) {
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

} // namespace engrave::base::mpe
