// Ataby Kinext - dil destegi
// Kodda her yazi T("Turkce", "English") ile yazilir. Ceviriler assets/lang/<dil>.json dosyalarindadir:
// anahtar Ingilizce metin, deger o dildeki karsiligi. Dosyada olmayan bir metin kodda yazan haliyle
// (Turkce ya da Ingilizce) gosterilir. Yeni dil eklemek: yeni bir JSON dosyasi + asagidaki listeye bir satir.
#pragma once
#include <string>
#include <unordered_map>
#include <fstream>
#include <sstream>

enum Lang { LANG_TR = 0, LANG_EN = 1, LANG_DE = 2, LANG_FR = 3, LANG_ES = 4, LANG_RU = 5, LANG_COUNT = 6 };

struct LangInfo { const char* code; const char* name; const char* sub; };
inline const LangInfo& langInfo(int l) {
    static const LangInfo L[LANG_COUNT] = {
        { "tr", "Türkçe", "Arayüz ve oyunlar Türkçe" },
        { "en", "English", "Menus and games in English" },
        { "de", "Deutsch", "Menüs und Spiele auf Deutsch" },
        { "fr", "Français", "Menus et jeux en français" },
        { "es", "Español", "Menús y juegos en español" },
        { "ru", "Русский", "Меню и игры на русском" },
    };
    return L[(l >= 0 && l < LANG_COUNT) ? l : LANG_EN];
}

inline int& currentLang() { static int lang = LANG_TR; return lang; }
inline std::unordered_map<std::string, std::string>& langTable() { static std::unordered_map<std::string, std::string> t; return t; }

// Kucuk JSON okuyucu: { "anahtar": "deger", ... } (kacis: \" \\ \n \t \uXXXX)
inline bool loadLangFile(const std::string& path, std::unordered_map<std::string, std::string>& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::stringstream ss; ss << f.rdbuf();
    const std::string s = ss.str();
    size_t i = 0;
    auto skip = [&] { while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t' || s[i] == ',' || s[i] == ':' || s[i] == '{' || s[i] == '}')) ++i; };
    auto str = [&](std::string& r) -> bool {
        if (i >= s.size() || s[i] != '"') return false;
        ++i; r.clear();
        while (i < s.size() && s[i] != '"') {
            char c = s[i++];
            if (c != '\\' || i >= s.size()) { r += c; continue; }
            char e = s[i++];
            switch (e) {
            case 'n': r += '\n'; break;
            case 't': r += '\t'; break;
            case 'u': {
                if (i + 4 > s.size()) return false;
                unsigned cp = static_cast<unsigned>(std::stoul(s.substr(i, 4), nullptr, 16)); i += 4;
                if (cp < 0x80) r += static_cast<char>(cp);
                else if (cp < 0x800) { r += static_cast<char>(0xC0 | (cp >> 6)); r += static_cast<char>(0x80 | (cp & 0x3F)); }
                else { r += static_cast<char>(0xE0 | (cp >> 12)); r += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); r += static_cast<char>(0x80 | (cp & 0x3F)); }
                break;
            }
            default: r += e; break;   // \" \\ \/
            }
        }
        ++i;
        return true;
    };
    std::string k, v;
    for (;;) {
        skip();
        if (i >= s.size()) break;
        if (!str(k)) return false;
        skip();
        if (!str(v)) return false;
        out[k] = v;
    }
    return true;
}

inline void setLang(int l) {
    if (l < 0 || l >= LANG_COUNT) l = LANG_TR;
    currentLang() = l;
    langTable().clear();
    loadLangFile(std::string("assets/lang/") + langInfo(l).code + ".json", langTable());
}

inline const char* T(const char* tr, const char* en) {
    auto& t = langTable();
    if (!t.empty()) {
        auto it = t.find(en);
        if (it != t.end()) return it->second.c_str();
    }
    return currentLang() == LANG_TR ? tr : en;   // ceviri yoksa: Turkce ise Turkce, diger dillerde Ingilizce
}

// Kamera/telefon/model katmanindan gelen hata mesajlari (orada Turkce karaktersiz yazili) -> secili dil
inline std::string translateError(const std::string& e) {
    struct M { const char* key; const char* tr; const char* en; };
    static const M map[] = {
        { "Adres bos", "Adres boş", "Address is empty" },
        { "Ag baslatilamadi", "Ağ başlatılamadı", "Network could not be started" },
        { "Adres bulunamadi: ", "Adres bulunamadı: ", "Address not found: " },
        { "Soket acilamadi", "Bağlantı açılamadı", "Could not open a connection" },
        { "Baglanilamadi", "Bağlanılamadı (telefon ve bilgisayar aynı Wi-Fi'da mı?)", "Could not connect (are the phone and PC on the same Wi-Fi?)" },
        { "Istek gonderilemedi", "İstek gönderilemedi", "Request could not be sent" },
        { "Adres bulundu ama", "Adres bulundu ama görüntü yolu yanlış (genelde sonu /video olur)", "Address found but the video path is wrong (it usually ends with /video)" },
        { "Goruntu alinamadi", "Görüntü alınamadı", "No image received" },
        { "Baglanti koptu", "Bağlantı koptu", "Connection lost" },
        { "Telefon bağlantısı koptu: ", "Telefon bağlantısı koptu: ", "Phone connection lost: " },
        { "Kamera bulunamadi", "Kamera bulunamadı", "No camera found" },
        { "Model yuklenemedi: ", "Model yüklenemedi: ", "Model could not be loaded: " },
    };
    for (const auto& m : map) {
        std::string k = m.key;
        if (e.rfind(k, 0) != 0) continue;
        std::string rest = e.substr(k.size());
        bool fullMessage = k == "Baglanilamadi" || k == "Adres bulundu ama";   // anahtar sadece baslangic, gerisi sabit
        if (fullMessage) rest.clear();
        if (k == "Telefon bağlantısı koptu: ") rest = translateError(rest);
        return std::string(T(m.tr, m.en)) + rest;
    }
    return e;
}
