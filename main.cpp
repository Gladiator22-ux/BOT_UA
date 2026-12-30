// Бот «Живчик» — Івано-Франківськ, погода на сьогодні/завтра, дистанційка, дедлайни,
// ранкові привітання, олівець, відео та фото з TikTok/Instagram.
// Збірка: C++11 і вище (Code::Blocks: Settings -> Compiler -> "Have g++ follow C++11 ISO standard").
// Потрібен curl у PATH (у Windows 10/11 він вбудований).
// 
// У хмарі (Docker / Northflank) налаштування беруться зі змінних середовища:
//   TG_BOT_TOKEN, ALLOWED_CHATS (через кому), DATA_DIR (папка тому), TZ    
//   Для відео: потрібні yt-dlp і ffmpeg у PATH.
//   Для фото/каруселей з Instagram: потрібен gallery-dl у PATH (pip install gallery-dl).
//   Завеликі (>50 МБ) і «незручні» відео (HEVC/VP9) бот сам перекодовує через ffmpeg (потрібен і ffprobe).
//   IG_COOKIES (необов'язково, але для фото з Instagram майже обов'язково) — шлях до cookies.txt
//   VIDEO_DELETE_ORIGINAL=0 — НЕ видаляти повідомлення з посиланням на ВІДЕО
//   (за замовчуванням видаляється через 10 с після відео; бот має бути адміном групи;
//    повідомлення з посиланням на ФОТО не видаляється ніколи)
//
// Налаштування (файли поруч з exe, УСІ в кодуванні UTF-8):
//   token.txt           — токен бота (або змінна середовища TG_BOT_TOKEN)
//   allowed_chats.txt   — дозволені chat_id, по одному в рядок (необов'язково;
//                         якщо файлу немає — бот відповідає всім)
//   active_chat.txt     — створюється ботом сам: чат для щоденної розсилки о 07:00 і 07:30
//
// Посилання для команди «дистанційка» лежать прямо в коді (список DISTANCE_LINKS).

#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <set>
#include <map>
#include <algorithm>
#include <thread>
#include <chrono>
#include <random>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <ctime>
#include <cctype>
#include <cstring>
#include <iterator>

#ifdef _WIN32
#include <windows.h>
#endif

// ======================= Налаштування місця =======================
static const double      LAT        = 48.9226;
static const double      LON        = 24.7111;
static const std::string PLACE_NAME = "Івано-Франківськ (Івано-Франківський район)";
static const std::string SOURCE_URL = "https://sinoptik.ua/pohoda/ivano-frankivsk";
static const int         DAILY_HOUR = 7;   // година щоденної розсилки погоди (07:00 за Києвом)
static const int         GREET_HOUR = 7;   // ранкове привітання: година (за Києвом)
static const int         GREET_MIN  = 30;  // ранкове привітання: хвилина (07:30)
// Адміністратори: ніки в Telegram БЕЗ @ і ЗАВЖДИ малими літерами.
static const char* const ADMIN_USERNAMES[] = { "ostapuuu",};
// Список дозволених користувачів: ніки в Telegram БЕЗ @ і ЗАВЖДИ малими літерами.
// Якщо список НЕ порожній — бот реагує (відповідає на команди) ЛИШЕ на цих людей (+ адмінів/власника завжди).
// Якщо список порожній ({}) — обмеження вимкнене, бот відповідає всім, як і раніше.
static const char* const ALLOWED_USERNAMES[] = { "Anonym7636",};
static const int         DELETE_LINK_AFTER_SEC = 10;  // через скільки секунд видаляти повідомлення з посиланням на відео
static const int         DELETE_ERROR_AFTER_SEC = 15; // через скільки секунд бот сам видаляє своє повідомлення про помилку завантаження
// У режимі тиші («тиша 2 год») бот і далі качає відео/фото з TikTok. Instagram теж? (false — лише TikTok)
static const bool        SILENCE_ALLOW_INSTAGRAM = true;

// ======================= Чати для пересилання з приватного чату бота =======================
// Адміністратор пише боту в пп команду «чат», обирає кнопкою чат — і все, що він далі напише боту,
// бот надсилає в обраний чат від свого імені.
struct RelayChat { long long id; const char* title; };
static const RelayChat RELAY_CHATS[] = {
    { -1003626174280LL, "Тестовий чат" },
    { -1003083431019LL, "Мініс. тупих" }
};

// ======================= Посилання для команди «дистанційка» =======================
struct DistanceLink { const char* title; const char* url; };
static const DistanceLink DISTANCE_LINKS[] = {
    { "Українська мова",     "https://meet.google.com/swq-zjqy-qeg" },
    { "Дискретна математика", "https://us04web.zoom.us/j/4762546366?pwd=N2c0V3pYbm45c0RvdUcxOFJjRW1kUT09" },
    { "ООП",                 "https://us05web.zoom.us/j/83724962660?pwd=djhuQlVhdUNlY2pqYlRUZWpMQ0xxZz09" },
    { "Теорія ймовірностей", "https://meet.google.com/nhu-dbdk-pcz" },
    { "Методи прийняття рішень", "https://us05web.zoom.us/j/4018092691?pwd=Tm8vR1RCemNsZDdJUzFpalNqR0w5UT09" },
    { "Технології розробки ігрових систем", "https://us05web.zoom.us/j/9843417032?pwd=K0wzL1hGWmNrWlVkTURMb3phb2pNUT09" },
    { "Силабус до навчального процесу ІСТ", "https://comp-sc.cnu.edu.ua/components-126-bachelor-2025/" }
};
// ======================= Допоміжні функції =======================
static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static std::string readTextFile(const std::string& path) {
    std::ifstream f(path.c_str(), std::ios::binary);
    if (!f.is_open()) return "";
    std::string s((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    // прибираємо BOM, який любить додавати Блокнот
    if (s.size() >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF)
        s.erase(0, 3);
    return trim(s);
}

static void writeTextFile(const std::string& path, const std::string& text) {
    std::ofstream f(path.c_str(), std::ios::binary);
    if (f.is_open()) f << text;
}

static std::string getEnv(const char* name) {
    const char* v = getenv(name);
    return v ? trim(v) : "";
}

static std::string tmpName(const std::string& prefix) {
    static int counter = 0;
    return prefix + std::to_string((long long)time(nullptr)) + "_" + std::to_string(++counter) + ".tmp";
}

static std::string fmt(double v, int decimals) {
    char buf[64];
    snprintf(buf, sizeof(buf), "%.*f", decimals, v);
    return buf;
}

static bool startsWith(const std::string& s, const std::string& prefix) {
    return s.compare(0, prefix.size(), prefix) == 0;
}

static bool contains(const std::string& s, const std::string& part) {
    return s.find(part) != std::string::npos;
}

static bool allDigits(const std::string& s) {
    if (s.empty()) return false;
    for (size_t i = 0; i < s.size(); ++i)
        if (!std::isdigit((unsigned char)s[i])) return false;
    return true;
}

// ======================= curl =======================
static std::string execCurl(const std::string& url, int maxTimeSec = 30) {
    std::string tmp = tmpName("curl_");
    std::string cmd = "curl -s --max-time " + std::to_string(maxTimeSec) + " \"" + url + "\" > " + tmp;
    int code = system(cmd.c_str());
    std::string res = (code == 0) ? readTextFile(tmp) : "";
    remove(tmp.c_str());
    return res;
}

// Те саме, що sendMessage, але повертає ще й message_id надісланого повідомлення (0, якщо не вдалося дістати)
static bool sendMessageGetId(const std::string& token, long long chatId, const std::string& text, long long& msgId) {
    msgId = 0;
    std::string msgFile = tmpName("msg_");
    std::string resFile = tmpName("res_");
    writeTextFile(msgFile, text);

    std::string cmd = "curl -s --max-time 20 -X POST \"https://api.telegram.org/bot" + token +
                      "/sendMessage\" -F \"chat_id=" + std::to_string(chatId) +
                      "\" -F \"text=<" + msgFile + "\" > " + resFile;
    system(cmd.c_str());

    std::string res = readTextFile(resFile);
    remove(msgFile.c_str());
    remove(resFile.c_str());

    bool ok = contains(res, "\"ok\":true");
    if (!ok) std::cerr << "⚠️ Не вдалося надіслати повідомлення: " << res << std::endl;
    else {
        size_t p = res.find("\"message_id\":");
        if (p != std::string::npos) msgId = std::strtoll(res.c_str() + p + 13, nullptr, 10);
    }
    return ok;
}

static bool sendMessage(const std::string& token, long long chatId, const std::string& text) {
    long long ignored = 0;
    return sendMessageGetId(token, chatId, text, ignored);
}

// ======================= UTF-8 / нижній регістр =======================
static void appendUtf8(std::string& out, unsigned cp) {
    if (cp <= 0x7F) {
        out += (char)cp;
    } else if (cp <= 0x7FF) {
        out += (char)(0xC0 | (cp >> 6));
        out += (char)(0x80 | (cp & 0x3F));
    } else if (cp <= 0xFFFF) {
        out += (char)(0xE0 | (cp >> 12));
        out += (char)(0x80 | ((cp >> 6) & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    } else {
        out += (char)(0xF0 | (cp >> 18));
        out += (char)(0x80 | ((cp >> 12) & 0x3F));
        out += (char)(0x80 | ((cp >> 6) & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    }
}

// Нижній регістр для ASCII + кирилиці (включно з Є І Ї Ґ)
static std::string toLowerUa(const std::string& s) {
    std::string r;
    r.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x80) {
            r += (char)std::tolower(c);
            continue;
        }
        if (c == 0xD0 && i + 1 < s.size()) {
            unsigned char d = (unsigned char)s[i + 1];
            if (d >= 0x90 && d <= 0x9F) { r += (char)0xD0; r += (char)(d + 0x20); ++i; continue; } // А–П
            if (d >= 0xA0 && d <= 0xAF) { r += (char)0xD1; r += (char)(d - 0x20); ++i; continue; } // Р–Я
            if (d >= 0x80 && d <= 0x8F) { r += (char)0xD1; r += (char)(d + 0x10); ++i; continue; } // Ѐ–Џ (Є, І, Ї...)
        }
        if (c == 0xD2 && i + 1 < s.size() && (unsigned char)s[i + 1] == 0x90) { // Ґ -> ґ
            r += (char)0xD2; r += (char)0x91; ++i; continue;
        }
        r += (char)c;
    }
    return r;
}

// ======================= Розбір команд (гнучкий) =======================
struct ParsedMsg {
    std::vector<std::string> orig;  // слова як написав користувач
    std::vector<std::string> low;   // ті самі слова: нижній регістр, без розділових знаків по краях
    std::string clean;              // low через пробіл
};

// ---- Адміністратори: список лежить у файлі admins.txt (ніки малими літерами, по одному в рядок). ----
// ADMIN_USERNAMES — лише початкові адміни (записуються у файл при першому запуску).
// Власник (OWNER_USERNAME) завжди адмін, його не можна позбавити прав, і лише він змінює список.
//
// ╔══════════════════════════════════════════════════════════════════════╗
// ║  👑 ВЛАСНИК БОТА — @OstapUuU  (Telegram-нік, регістр не важливий)      ║
// ║  Власник стоїть НАД адмінами: усе, що вміє адмін, вміє й він, плюс    ║
// ║  те, що адміни не можуть: призначати/знімати адмінів, давати доступ,  ║
// ║  ігнорувати навіть адмінів, видавати спроби олівця. Його самого       ║
// ║  не можна ні зняти, ні заігнорити, ні заблокувати.                    ║
// ╚══════════════════════════════════════════════════════════════════════╝
static const char* const OWNER_USERNAME = "ostapuuu";      // для порівняння (малими літерами)
static const char* const OWNER_DISPLAY  = "@OstapUuU";     // як показувати в повідомленнях

static std::set<std::string>& adminSet() { static std::set<std::string> s; return s; }
static std::string& adminsFilePath() { static std::string p; return p; }

static bool isOwnerUsername(const std::string& username) {
    return !username.empty() && toLowerUa(username) == OWNER_USERNAME;
}



static bool saveAdmins() {
    if (adminsFilePath().empty()) return false;
    std::ofstream f(adminsFilePath().c_str(), std::ios::trunc);
    if (!f.is_open()) return false;
    for (std::set<std::string>::const_iterator it = adminSet().begin(); it != adminSet().end(); ++it)
        f << *it << "\n";
    f.flush();
    return f.good();
}

static void loadAdmins() {
    adminSet().clear();
    bool exists = false;
    {
        std::ifstream f(adminsFilePath().c_str());
        if (f.is_open()) {
            exists = true;
            std::string line;
            while (std::getline(f, line)) {
                line = toLowerUa(trim(line));
                if (!line.empty()) adminSet().insert(line);
            }
        }
    }
    if (!exists)
        for (size_t i = 0; i < sizeof(ADMIN_USERNAMES) / sizeof(ADMIN_USERNAMES[0]); ++i)
            adminSet().insert(toLowerUa(ADMIN_USERNAMES[i]));
    adminSet().insert(OWNER_USERNAME);
    if (!exists) saveAdmins();
}

static bool isAdminUsername(const std::string& username) {
    const std::string u = toLowerUa(username);
    if (u.empty()) return false;
    if (u == OWNER_USERNAME) return true;
    return adminSet().count(u) > 0;
}

// ---- Додатковий білий список (файл allowed_users.txt): власник додає/забирає людей командою
//      «дати доступ @нік» / «забрати доступ @нік». Працює разом з ALLOWED_USERNAMES з коду. ----
static std::set<std::string>& extraAllowedSet() { static std::set<std::string> s; return s; }
static std::string& extraAllowedPath() { static std::string p; return p; }

static bool saveExtraAllowed() {
    if (extraAllowedPath().empty()) return false;
    std::ofstream f(extraAllowedPath().c_str(), std::ios::trunc);
    if (!f.is_open()) return false;
    for (std::set<std::string>::const_iterator it = extraAllowedSet().begin(); it != extraAllowedSet().end(); ++it)
        f << *it << "\n";
    f.flush();
    return f.good();
}

static void loadExtraAllowed() {
    extraAllowedSet().clear();
    std::ifstream f(extraAllowedPath().c_str());
    std::string line;
    while (std::getline(f, line)) {
        line = toLowerUa(trim(line));
        if (!line.empty()) extraAllowedSet().insert(line);
    }
}

// ---- Доступ до окремих команд. Власник (@OstapUuU) може дати людині доступ до команди або забрати його:
//      «дати доступ ігнор @нік», «забрати доступ чат @нік». Файл cmd_access.txt:
//      «ключ|нік» — доступ видано, «!ключ|нік» — доступ явно забрано (для команд, що за замовчуванням адмінські). ----
struct CmdDef { const char* key; int level; const char* title; };   // level: 0 — усі, 1 — адміни, 2 — лише власник
static const CmdDef CMD_DEFS[] = {
    // --- закриті за замовчуванням: власник дає доступ окремим людям ---
    { "ігнор",       2, "ігнор / розбан" },
    { "чат",         2, "пересилання в чат" },
    { "спроби",      2, "видача/забирання спроб олівця" },
    { "адмінка",     2, "призначення/зняття адмінів" },
    { "олівець",     1, "зміна розміру олівця (змінити/додати/відняти)" },
    { "тиша",        1, "тиша" },
    // --- відкриті всім за замовчуванням: власник може закрити окремим людям ---
    { "погода",      0, "погода / прогноз" },
    { "дистанційка", 0, "дистанційка (зум)" },
    { "дедлайн",     0, "дедлайни (додати/видалити/список)" },
    { "збільшити",   0, "збільшити олівець (щоденний прокрут)" },
    { "рейтинг",     0, "рейтинг олівців" },
    { "ранок",       0, "добрий ранок" },
    { "статистика",  0, "статистика" },
    { "графік",      0, "графік відключень" },
    { "група",       0, "підписка на групу відключень (пп)" },
    { "переклад",    0, "переклад" },
    { "відео",       0, "відео/фото з TikTok та Instagram" },
    { "пп",          0, "писати боту в особисті (пп)" },
    { "посилання",   0, "дивитися список посилань" },
    { "лінки",       2, "додавати/видаляти посилання" },
    { "допомога",    0, "старт / help / команди" },
    { "сховище",     0, "сховище" },
    { "відеотест",   0, "відеотест" },
    { "фонд",        0, "гра «Фонд»" }
};
static const size_t CMD_DEFS_N = sizeof(CMD_DEFS) / sizeof(CMD_DEFS[0]);

static std::set<std::string>& cmdAccessSet() { static std::set<std::string> s; return s; }
static std::string& cmdAccessPath() { static std::string p; return p; }

static bool saveCmdAccess() {
    if (cmdAccessPath().empty()) return false;
    std::ofstream f(cmdAccessPath().c_str(), std::ios::trunc);
    if (!f.is_open()) return false;
    for (std::set<std::string>::const_iterator it = cmdAccessSet().begin(); it != cmdAccessSet().end(); ++it)
        f << *it << "\n";
    f.flush();
    return f.good();
}

static void loadCmdAccess() {
    cmdAccessSet().clear();
    std::ifstream f(cmdAccessPath().c_str());
    std::string line;
    while (std::getline(f, line)) {
        line = toLowerUa(trim(line));
        if (!line.empty()) cmdAccessSet().insert(line);
    }
}

// Слово користувача -> ключ команди (порожній рядок, якщо це не назва команди)
static std::string cmdKeyFromWord(const std::string& w) {
    static const char* const M[][2] = {
        {"ігнор","ігнор"}, {"ігнорувати","ігнор"}, {"бан","ігнор"}, {"розбан","ігнор"}, {"ignore","ігнор"}, {"ban","ігнор"}, {"unban","ігнор"},
        {"чат","чат"}, {"chat","чат"}, {"пересилання","чат"}, {"relay","чат"},
        {"спроби","спроби"}, {"tries","спроби"},
        {"адмінка","адмінка"}, {"адмін","адмінка"}, {"адміни","адмінка"}, {"admin","адмінка"}, {"admins","адмінка"},
        {"олівець","олівець"}, {"pencil","олівець"}, {"змінити","олівець"},
        {"тиша","тиша"}, {"silence","тиша"}, {"mute","тиша"},
        {"погода","погода"}, {"прогноз","погода"}, {"weather","погода"}, {"forecast","погода"},
        {"дистанційка","дистанційка"}, {"дистанционка","дистанційка"}, {"зум","дистанційка"}, {"zoom","дистанційка"}, {"distance","дистанційка"},
        {"дедлайн","дедлайн"}, {"дедлайни","дедлайн"}, {"deadline","дедлайн"}, {"deadlines","дедлайн"},
        {"збільшити","збільшити"}, {"крутити","збільшити"}, {"roll","збільшити"},
        {"рейтинг","рейтинг"}, {"олівці","рейтинг"}, {"pencils","рейтинг"}, {"rating","рейтинг"}, {"топ","рейтинг"},
        {"ранок","ранок"}, {"привітання","ранок"}, {"morning","ранок"},
        {"статистика","статистика"}, {"стата","статистика"}, {"stats","статистика"},
        {"графік","графік"}, {"graph","графік"}, {"світло","графік"},
        {"група","група"}, {"group","група"},
        {"переклад","переклад"}, {"translate","переклад"},
        {"посилання","посилання"}, {"links","посилання"}, {"лінки","лінки"}, {"пп","пп"}, {"dm","пп"}, {"приват","пп"}, {"особисті","пп"}, {"private","пп"},
        {"відео","відео"}, {"video","відео"}, {"tiktok","відео"}, {"тікток","відео"}, {"instagram","відео"},
        {"допомога","допомога"}, {"help","допомога"}, {"старт","допомога"}, {"start","допомога"}, {"команди","допомога"},
        {"сховище","сховище"}, {"відеотест","відеотест"},
        {"фонд","фонд"}, {"сцп","фонд"}, {"scp","фонд"}
    };
    for (size_t i = 0; i < sizeof(M) / sizeof(M[0]); ++i) if (w == M[i][0]) return M[i][1];
    return "";
}

static const CmdDef* cmdDef(const std::string& key) {
    for (size_t i = 0; i < CMD_DEFS_N; ++i) if (key == CMD_DEFS[i].key) return &CMD_DEFS[i];
    return nullptr;
}

// Чи може ця людина користуватися командою. Власник — завжди.
static bool hasCmdAccess(const std::string& key, const std::string& username) {
    if (isOwnerUsername(username)) return true;
    const std::string u = toLowerUa(username);
    if (u.empty()) { const CmdDef* d0 = cmdDef(key); return d0 && d0->level == 0; }   // без юзернейма — лише відкриті команди
    if (cmdAccessSet().count("!" + key + "|" + u)) return false;      // власник явно забрав
    if (cmdAccessSet().count(key + "|" + u)) return true;             // власник видав
    const CmdDef* d = cmdDef(key);
    if (!d) return false;
    if (d->level == 0) return true;
    return d->level == 1 && isAdminUsername(username);
}

// Перевірка проти ALLOWED_USERNAMES (порожній список = обмеження вимкнене, відповідаємо всім)
static bool isAllowedUsername(const std::string& username) {
    const size_t cnt = sizeof(ALLOWED_USERNAMES) / sizeof(ALLOWED_USERNAMES[0]);
    if (cnt == 0) return true;                 // список не заданий — обмежень немає
    if (isAdminUsername(username)) return true; // адміни й власник завжди мають доступ
    if (!username.empty() && extraAllowedSet().count(toLowerUa(username))) return true;   // додані командою
    if (!username.empty()) {
        std::string lo = toLowerUa(username);
        for (size_t i = 0; i < cnt; ++i)
            if (lo == toLowerUa(ALLOWED_USERNAMES[i])) return true;
    }
    return false;
}

static std::string stripPunct(const std::string& w) {
    size_t a = 0, b = w.size();
    while (a < b && (unsigned char)w[a] < 0x80 && std::ispunct((unsigned char)w[a])) ++a;
    while (b > a && (unsigned char)w[b - 1] < 0x80 && std::ispunct((unsigned char)w[b - 1])) --b;
    return w.substr(a, b - a);
}

// Англійські назви команд: перекладаємо їх в українські ключові слова ще на етапі розбору,
// тож уся решта коду працює без змін («weather tomorrow» = «погода завтра» тощо).
static void applyEnglishAliases(std::vector<std::string>& low) {
    static const char* const FIRST[][2] = {
        {"weather","погода"}, {"forecast","прогноз"}, {"distance","дистанційка"},
        {"deadline","дедлайн"}, {"deadlines","дедлайн"},
        {"add","додати"}, {"create","створити"},
        {"delete","видалити"}, {"remove","видалити"}, {"cancel","скасувати"},
        {"pencils","олівці"}, {"increase","збільшити"}, {"top","топ"}, {"rating","рейтинг"},
        {"change","змінити"}, {"set","встановити"}, {"subtract","відняти"},
        {"give","дати"}, {"take","забрати"},
        {"good","добрий"},
        {"graph","графік"}, {"outages","графік"}, {"outage","графік"}, {"blackout","графік"},
        {"group","група"},
        {"statistics","статистика"}, {"my","моя"},
        {"silence","тиша"}, {"mute","тиша"},
        {"ignore","ігнор"}, {"ban","бан"}, {"unban","розбан"}, {"unignore","розігнорувати"},
        {"admins","адміни"}, {"links","посилання"}, {"users","користувачі"}, {"disable","вимкнути"}, {"owner","власник"}, {"access","доступ"},
        {"storage","сховище"}, {"videotest","відеотест"}, {"commands","команди"}
    };
    static const char* const NEXT[][2] = {
        {"deadline","дедлайн"}, {"deadlines","дедлайн"},
        {"pencil","олівець"}, {"pencils","олівці"},
        {"tries","спроби"}, {"attempts","спроби"},
        {"admin","адмін"}, {"link","посилання"}, {"access","доступ"}, {"morning","ранок"},
        {"stats","статистика"}, {"statistics","статистика"},
        {"relay","пересилання"}, {"status","статус"}, {"me","я"}, {"chat","чат"}
    };
    for (size_t i = 0; i < low.size(); ++i) {
        if (low[i] == "tomorrow") { low[i] = "завтра"; continue; }
        if (i == 0) {
            for (size_t k = 0; k < sizeof(FIRST) / sizeof(FIRST[0]); ++k)
                if (low[i] == FIRST[k][0]) { low[i] = FIRST[k][1]; break; }
        } else if (i <= 2) {
            for (size_t k = 0; k < sizeof(NEXT) / sizeof(NEXT[0]); ++k)
                if (low[i] == NEXT[k][0]) { low[i] = NEXT[k][1]; break; }
        }
    }
}

static ParsedMsg parseMsg(const std::string& text) {
    ParsedMsg p;
    std::string cur;
    std::vector<std::string> words;
    for (size_t i = 0; i <= text.size(); ++i) {
        if (i == text.size() || std::isspace((unsigned char)text[i])) {
            if (!cur.empty()) { words.push_back(cur); cur.clear(); }
        } else cur += text[i];
    }
    for (size_t i = 0; i < words.size(); ++i) {
        std::string w = words[i];
        if (i == 0) {                       // "/start@MyBot" -> "start"
            if (!w.empty() && w[0] == '/') w = w.substr(1);
            size_t at = w.find('@');
            if (at != std::string::npos) w = w.substr(0, at);
        }
        std::string l = toLowerUa(stripPunct(w));
        if (l.empty()) continue;
        p.orig.push_back(stripPunct(w));
        p.low.push_back(l);
    }
    applyEnglishAliases(p.low);
    for (size_t i = 0; i < p.low.size(); ++i) {
        if (!p.clean.empty()) p.clean += ' ';
        p.clean += p.low[i];
    }
    return p;
}

// ======================= Дедлайни (окремий список для кожного чату) =======================
static std::string deadlinesPath(const std::string& dataDir, long long chatId) {
    std::string name = "deadlines_" + std::to_string(chatId) + ".txt";
    return dataDir.empty() ? name : dataDir + "/" + name;
}

static std::vector<std::string> loadDeadlines(const std::string& path) {
    std::vector<std::string> v;
    std::ifstream f(path.c_str());
    std::string line;
    while (std::getline(f, line)) {
        line = trim(line);
        if (!line.empty()) v.push_back(line);
    }
    return v;
}

static void saveDeadlines(const std::string& path, const std::vector<std::string>& v) {
    std::ofstream f(path.c_str(), std::ios::trunc);
    for (size_t i = 0; i < v.size(); ++i) f << v[i] << "\n";
}

// ---------- Таймер дедлайнів ----------
static bool parseDateToken(const std::string& w, int& d, int& m, int& y) {
    int a = 0, b = 0, c = 0, n = 0;
    int cnt = sscanf(w.c_str(), "%d.%d.%d%n", &a, &b, &c, &n);
    if (cnt == 3 && n == (int)w.size()) {
        if (c < 100) c += 2000;
        y = c;
    } else {
        n = 0;
        cnt = sscanf(w.c_str(), "%d.%d%n", &a, &b, &n);
        if (cnt != 2 || n != (int)w.size()) return false;
        y = 0; // рік не вказано
    }
    d = a; m = b;
    return d >= 1 && d <= 31 && m >= 1 && m <= 12 && (y == 0 || (y >= 2000 && y <= 2100));
}

static bool parseTimeToken(const std::string& w, int& h, int& mi) {
    int a = 0, b = 0, n = 0;
    int cnt = sscanf(w.c_str(), "%d:%d%n", &a, &b, &n);
    if (cnt != 2 || n != (int)w.size()) return false;
    if (a < 0 || a > 23 || b < 0 || b > 59) return false;
    h = a; mi = b;
    return true;
}

static time_t makeTime(int y, int m, int d, int h, int mi) {
    tm t = tm();
    t.tm_year = y - 1900; t.tm_mon = m - 1; t.tm_mday = d;
    t.tm_hour = h; t.tm_min = mi; t.tm_sec = 0;
    t.tm_isdst = -1;
    return mktime(&t);
}

// Шукає в тексті дедлайну дату: 05.11 | 05.11.2026 | 05.11 18:00 | 05.11 о 18:00
// Якщо часу немає — вважаємо 23:59.
static bool parseDeadlineDate(const std::string& text, time_t& out) {
    std::vector<std::string> w;
    std::string cur;
    for (size_t i = 0; i <= text.size(); ++i) {
        if (i == text.size() || std::isspace((unsigned char)text[i])) {
            if (!cur.empty()) { w.push_back(stripPunct(cur)); cur.clear(); }
        } else cur += text[i];
    }
    time_t now = time(nullptr);
    tm nt = *localtime(&now);
    for (size_t i = 0; i < w.size(); ++i) {
        int d = 0, m = 0, y = 0;
        if (!parseDateToken(w[i], d, m, y)) continue;
        int hh = 23, mi = 59, h2 = 0, m2 = 0;
        if (i + 1 < w.size() && parseTimeToken(w[i + 1], h2, m2)) { hh = h2; mi = m2; }
        else if (i + 2 < w.size() &&
                 (toLowerUa(w[i + 1]) == "о" || toLowerUa(w[i + 1]) == "в" || toLowerUa(w[i + 1]) == "o") &&
                 parseTimeToken(w[i + 2], h2, m2)) { hh = h2; mi = m2; }
        time_t t;
        if (y == 0) {
            y = nt.tm_year + 1900;
            t = makeTime(y, m, d, hh, mi);
            if (t != (time_t)-1 && t < now - 180LL * 86400) t = makeTime(y + 1, m, d, hh, mi);
        } else {
            t = makeTime(y, m, d, hh, mi);
        }
        if (t == (time_t)-1) return false;
        out = t;
        return true;
    }
    return false;
}

static std::string formatRemaining(long long sec) {
    if (sec <= 0) return "⌛ термін минув";
    long long d = sec / 86400, h = (sec % 86400) / 3600, m = (sec % 3600) / 60;
    std::string s = "⏳ залишилось: ";
    if (d > 0) s += std::to_string(d) + " дн. ";
    if (d > 0 || h > 0) s += std::to_string(h) + " год. ";
    s += std::to_string(m) + " хв.";
    return s;
}

static std::string formatDeadlines(const std::vector<std::string>& v) {
    if (v.empty()) return "📭 Дедлайнів поки немає.\nЩоб додати: увести дедлайн <текст> 05.11 18:00";
    std::string s = "📌 Список дедлайнів:\n\n";
    time_t now = time(nullptr);
    for (size_t i = 0; i < v.size(); ++i) {
        s += std::to_string(i + 1) + ". " + v[i] + "\n";
        time_t due;
        if (parseDeadlineDate(v[i], due))
            s += "    " + formatRemaining((long long)difftime(due, now)) + "\n";
    }
    return s;
}

// ======================= Учасники чату (потрібні для олівців) =======================
struct Member { long long id; std::string username, name; Member() : id(0) {} };

static std::string dataPath(const std::string& dir, const std::string& name) {
    return dir.empty() ? name : dir + "/" + name;
}

static std::vector<std::string> splitBar(const std::string& s, size_t maxParts) {
    std::vector<std::string> v;
    size_t start = 0;
    while (v.size() + 1 < maxParts) {
        size_t p = s.find('|', start);
        if (p == std::string::npos) break;
        v.push_back(s.substr(start, p - start));
        start = p + 1;
    }
    v.push_back(s.substr(start));
    return v;
}

static std::string cleanField(std::string s) {
    for (size_t i = 0; i < s.size(); ++i)
        if (s[i] == '|' || s[i] == '\n' || s[i] == '\r') s[i] = ' ';
    return trim(s);
}

static std::string dateStr(int daysAgo) {
    time_t t = time(nullptr) - (time_t)daysAgo * 86400;
    tm lt = *localtime(&t);
    char b[16];
    strftime(b, sizeof(b), "%Y-%m-%d", &lt);
    return b;
}

static std::vector<Member> loadMembers(const std::string& path) {
    std::vector<Member> v;
    std::ifstream f(path.c_str());
    std::string line;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty()) continue;
        std::vector<std::string> p = splitBar(line, 3);
        if (p.size() < 3) continue;
        Member m;
        m.id = std::strtoll(p[0].c_str(), nullptr, 10);
        m.username = p[1];
        m.name = p[2];
        v.push_back(m);
    }
    return v;
}

static void saveMembers(const std::string& path, const std::vector<Member>& v) {
    std::ofstream f(path.c_str(), std::ios::trunc);
    for (size_t i = 0; i < v.size(); ++i)
        f << v[i].id << "|" << cleanField(v[i].username) << "|" << cleanField(v[i].name) << "\n";
}

static void touchMember(const std::string& path, const Member& m) {
    std::vector<Member> v = loadMembers(path);
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i].id == m.id) {
            if (v[i].username != m.username || v[i].name != m.name) {
                v[i].username = m.username;
                v[i].name = m.name;
                saveMembers(path, v);
            }
            return;
        }
    }
    v.push_back(m);
    saveMembers(path, v);
}

static const Member* findMember(const std::vector<Member>& v, const std::string& tokenLow) {
    for (size_t i = 0; i < v.size(); ++i)
        if (toLowerUa(v[i].username) == tokenLow || toLowerUa(v[i].name) == tokenLow) return &v[i];
    return nullptr;
}

static std::string nameOf(const std::vector<Member>& v, long long id) {
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i].id == id) return v[i].name.empty() ? v[i].username : v[i].name;
    return "учасник " + std::to_string(id);
}

// ======================= Режим тиші =======================
// «тиша 2 год» (лише адміни): у цьому чаті бот не відповідає на команди й не шле розсилки/нагадування,
// але посилання на TikTok (і Instagram, див. SILENCE_ALLOW_INSTAGRAM) обробляє як зазвичай.
// Файл silence_<чат>.txt містить unix-час, до якого діє тиша.
static std::string silencePath(const std::string& dataDir, long long chatId) {
    return dataPath(dataDir, "silence_" + std::to_string(chatId) + ".txt");
}

static time_t silenceUntil(const std::string& dataDir, long long chatId) {
    std::string s = readTextFile(silencePath(dataDir, chatId));
    return s.empty() ? (time_t)0 : (time_t)std::strtoll(s.c_str(), nullptr, 10);
}

static bool isSilenced(const std::string& dataDir, long long chatId) {
    return silenceUntil(dataDir, chatId) > time(nullptr);
}

static bool setSilence(const std::string& dataDir, long long chatId, time_t until) {
    std::ofstream f(silencePath(dataDir, chatId).c_str(), std::ios::trunc);
    if (!f.is_open()) return false;
    f << (long long)until << "\n";
    f.flush();
    return f.good();
}

// «2 год», «2год», «30 хв», «1 день», «15» (без одиниці = хвилини); без аргументів — 1 година. Максимум 7 діб.
static bool parseSilenceMinutes(const std::vector<std::string>& low, size_t from, long long& minutes,
                                long long defMin = 60, long long maxMin = 7LL * 1440) {
    if (from >= low.size()) { minutes = defMin; return true; }
    const std::string& a = low[from];
    size_t i = 0;
    while (i < a.size() && std::isdigit((unsigned char)a[i])) ++i;
    if (i == 0 || i > 5) return false;
    long long n = std::strtoll(a.substr(0, i).c_str(), nullptr, 10);
    std::string unit = a.substr(i);
    if (unit.empty() && from + 1 < low.size()) unit = low[from + 1];
    if (n <= 0) return false;
    long long mul;
    if (unit.empty() || startsWith(unit, "хв") || startsWith(unit, "мін") || startsWith(unit, "min") || unit == "м" || unit == "m") mul = 1;
    else if (startsWith(unit, "год") || startsWith(unit, "hour") || unit == "г" || unit == "h") mul = 60;
    else if (startsWith(unit, "д") || startsWith(unit, "day") || unit == "d") mul = 1440;
    else return false;
    minutes = std::min<long long>(n * mul, maxMin);
    return true;
}

static std::string formatMinutes(long long m) {
    std::string s;
    long long d = m / 1440, h = (m % 1440) / 60, mi = m % 60;
    if (d) s += std::to_string(d) + " дн. ";
    if (h) s += std::to_string(h) + " год. ";
    if (mi || s.empty()) s += std::to_string(mi) + " хв.";
    return trim(s);
}

static std::string timeLabel(time_t t) {
    tm lt = *localtime(&t);
    char b[32];
    strftime(b, sizeof(b), "%d.%m %H:%M", &lt);
    return b;
}

// ======================= Статистика чату =======================
// Файл stats_<чат>.txt: id|повідомлень|стікерів|гіфок|фото|відео|голосових
// Файл botstats_<чат>.txt: ключ|значення (since, videos, photos, links, fails) — що зробив сам бот
static std::string g_dataDir;   // папка даних (потрібна там, де DATA_DIR не передається параметром)

struct ChatStat {
    long long id, msgs, stickers, gifs, photos, videos, voices;
    ChatStat() : id(0), msgs(0), stickers(0), gifs(0), photos(0), videos(0), voices(0) {}
};
enum StatKind { SK_SKIP = -1, SK_TEXT = 0, SK_STICKER, SK_GIF, SK_PHOTO, SK_VIDEO, SK_VOICE };

static std::string statsPath(const std::string& dataDir, long long chatId) {
    return dataPath(dataDir, "stats_" + std::to_string(chatId) + ".txt");
}
static std::string botStatsPath(const std::string& dataDir, long long chatId) {
    return dataPath(dataDir, "botstats_" + std::to_string(chatId) + ".txt");
}

static std::vector<ChatStat> loadStats(const std::string& path) {
    std::vector<ChatStat> v;
    std::ifstream f(path.c_str());
    std::string line;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty()) continue;
        std::vector<std::string> p = splitBar(line, 7);
        if (p.size() < 2) continue;
        ChatStat s;
        s.id = std::strtoll(p[0].c_str(), nullptr, 10);
        long long* fields[6] = { &s.msgs, &s.stickers, &s.gifs, &s.photos, &s.videos, &s.voices };
        for (size_t i = 1; i < p.size() && i <= 6; ++i) *fields[i - 1] = std::strtoll(p[i].c_str(), nullptr, 10);
        v.push_back(s);
    }
    return v;
}

static void saveStats(const std::string& path, const std::vector<ChatStat>& v) {
    std::ofstream f(path.c_str(), std::ios::trunc);
    for (size_t i = 0; i < v.size(); ++i)
        f << v[i].id << "|" << v[i].msgs << "|" << v[i].stickers << "|" << v[i].gifs << "|"
          << v[i].photos << "|" << v[i].videos << "|" << v[i].voices << "\n";
}

static void bumpStats(const std::string& path, long long id, int kind) {
    std::vector<ChatStat> v = loadStats(path);
    size_t idx = v.size();
    for (size_t i = 0; i < v.size(); ++i) if (v[i].id == id) { idx = i; break; }
    if (idx == v.size()) { ChatStat n; n.id = id; v.push_back(n); }
    ChatStat& s = v[idx];
    ++s.msgs;
    switch (kind) {
        case SK_STICKER: ++s.stickers; break;
        case SK_GIF:     ++s.gifs;     break;
        case SK_PHOTO:   ++s.photos;   break;
        case SK_VIDEO:   ++s.videos;   break;
        case SK_VOICE:   ++s.voices;   break;
        default: break;
    }
    saveStats(path, v);
}

static std::map<std::string, std::string> loadBotStats(const std::string& path) {
    std::map<std::string, std::string> m;
    std::ifstream f(path.c_str());
    std::string line;
    while (std::getline(f, line)) {
        line = trim(line);
        std::vector<std::string> p = splitBar(line, 2);
        if (p.size() == 2 && !p[0].empty()) m[p[0]] = p[1];
    }
    return m;
}

static void saveBotStats(const std::string& path, const std::map<std::string, std::string>& m) {
    std::ofstream f(path.c_str(), std::ios::trunc);
    for (std::map<std::string, std::string>::const_iterator it = m.begin(); it != m.end(); ++it)
        f << it->first << "|" << it->second << "\n";
}

static void botStatBump(const std::string& dataDir, long long chatId, const std::string& key, long long n) {
    if (n <= 0) return;
    const std::string path = botStatsPath(dataDir, chatId);
    std::map<std::string, std::string> m = loadBotStats(path);
    if (!m.count("since")) m["since"] = dateStr(0);
    m[key] = std::to_string(std::strtoll(m[key].c_str(), nullptr, 10) + n);
    saveBotStats(path, m);
}

// Дата початку збору статистики: записуємо один раз
static void statsEnsureSince(const std::string& dataDir, long long chatId) {
    static std::set<long long> done;
    if (!done.insert(chatId).second) return;
    const std::string path = botStatsPath(dataDir, chatId);
    std::map<std::string, std::string> m = loadBotStats(path);
    if (!m.count("since")) { m["since"] = dateStr(0); saveBotStats(path, m); }
}

// Прибирає з JSON-тексту об'єкт  "key":{ ... }  (дужки в рядках не збивають підрахунок)
static std::string stripJsonObject(const std::string& s, const std::string& key) {
    const std::string pat = "\"" + key + "\":{";
    size_t p = s.find(pat);
    if (p == std::string::npos) return s;
    int depth = 0;
    bool inStr = false;
    for (size_t i = p + pat.size() - 1; i < s.size(); ++i) {
        char c = s[i];
        if (inStr) {
            if (c == '\\') ++i;
            else if (c == '"') inStr = false;
            continue;
        }
        if (c == '"') inStr = true;
        else if (c == '{') ++depth;
        else if (c == '}' && --depth == 0) return s.substr(0, p) + s.substr(i + 1);
    }
    return s;
}

// Що це за повідомлення. Вміст reply_to_message не враховуємо — інакше відповідь на стікер вважалась би стікером.
static int messageKind(const std::string& chunk, size_t msgPos) {
    std::string body = chunk.substr(msgPos);
    body = stripJsonObject(body, "reply_to_message");
    body = stripJsonObject(body, "external_reply");
    static const char* const service[] = { "\"new_chat_members\":", "\"left_chat_member\":", "\"new_chat_title\":",
                                           "\"new_chat_photo\":", "\"delete_chat_photo\":", "\"pinned_message\":",
                                           "\"group_chat_created\":" };
    for (size_t i = 0; i < sizeof(service) / sizeof(service[0]); ++i)
        if (contains(body, service[i])) return SK_SKIP;          // службові повідомлення не рахуємо
    if (contains(body, "\"sticker\":{")) return SK_STICKER;
    if (contains(body, "\"animation\":{")) return SK_GIF;       // у гіфки є ще й "document" — тому перевіряємо раніше
    if (contains(body, "\"video_note\":{") || contains(body, "\"video\":{")) return SK_VIDEO;
    if (contains(body, "\"photo\":[")) return SK_PHOTO;
    if (contains(body, "\"voice\":{") || contains(body, "\"audio\":{")) return SK_VOICE;
    return SK_TEXT;
}

static std::string topList(const std::vector<ChatStat>& v, long long ChatStat::* field,
                           const std::vector<Member>& members, size_t limit) {
    std::vector<std::pair<long long, long long> > order;
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i].*field > 0) order.push_back(std::make_pair(-(v[i].*field), v[i].id));
    std::sort(order.begin(), order.end());
    static const char* medals[3] = {"🥇", "🥈", "🥉"};
    std::string s;
    for (size_t i = 0; i < order.size() && i < limit; ++i)
        s += (i < 3 ? std::string(medals[i]) : std::to_string(i + 1) + ".") + " " +
             nameOf(members, order[i].second) + " — " + std::to_string(-order[i].first) + "\n";
    return s;
}

// onlyId == 0 — статистика всього чату, інакше — однієї людини
static std::string buildStatsText(const std::string& dataDir, long long chatId, const std::string& membersPath,
                                  long long onlyId) {
    std::vector<ChatStat> v = loadStats(statsPath(dataDir, chatId));
    std::vector<Member> members = loadMembers(membersPath);
    std::map<std::string, std::string> bs = loadBotStats(botStatsPath(dataDir, chatId));
    const std::string since = bs.count("since") ? bs["since"] : "";

    if (onlyId != 0) {
        for (size_t i = 0; i < v.size(); ++i) {
            if (v[i].id != onlyId) continue;
            size_t rank = 1;
            for (size_t k = 0; k < v.size(); ++k) if (v[k].msgs > v[i].msgs) ++rank;
            return "📊 Статистика: " + nameOf(members, onlyId) + (since.empty() ? "" : " (з " + since + ")") + "\n\n"
                   "💬 Повідомлень: " + std::to_string(v[i].msgs) + " (місце №" + std::to_string(rank) + ")\n"
                   "🎭 Стікерів: " + std::to_string(v[i].stickers) + "\n"
                   "🎞 Гіфок: " + std::to_string(v[i].gifs) + "\n"
                   "🖼 Фото: " + std::to_string(v[i].photos) + "\n"
                   "🎬 Відео: " + std::to_string(v[i].videos) + "\n"
                   "🎤 Голосових: " + std::to_string(v[i].voices);
        }
        return "📊 Про " + nameOf(members, onlyId) + " ще немає даних.";
    }

    if (v.empty()) return "📊 Статистику я тільки почав збирати — напишіть щось у чат і спробуйте ще раз.";

    ChatStat t;
    for (size_t i = 0; i < v.size(); ++i) {
        t.msgs += v[i].msgs; t.stickers += v[i].stickers; t.gifs += v[i].gifs;
        t.photos += v[i].photos; t.videos += v[i].videos; t.voices += v[i].voices;
    }
    std::string s = "📊 Статистика чату" + (since.empty() ? std::string() : " (з " + since + ")") + "\n\n";
    s += "Усього: 💬 " + std::to_string(t.msgs) + " · 🎭 " + std::to_string(t.stickers) + " · 🎞 " +
         std::to_string(t.gifs) + " · 🖼 " + std::to_string(t.photos) + " · 🎬 " + std::to_string(t.videos) +
         " · 🎤 " + std::to_string(t.voices) + "\n";

    long long bv = std::strtoll(bs["videos"].c_str(), nullptr, 10), bp = std::strtoll(bs["photos"].c_str(), nullptr, 10);
    long long bl = std::strtoll(bs["links"].c_str(), nullptr, 10), bf = std::strtoll(bs["fails"].c_str(), nullptr, 10);
    if (bv + bp + bf > 0)
        s += "🤖 Бот скинув: 🎬 " + std::to_string(bv) + " відео, 🖼 " + std::to_string(bp) + " фото (з " +
             std::to_string(bl) + " посилань" + (bf > 0 ? ", не вдалося: " + std::to_string(bf) : std::string()) + ")\n";
    else
        s += "🤖 Бот ще не скидав відео чи фото.\n";

    const std::string m1 = topList(v, &ChatStat::msgs, members, 5);
    const std::string m2 = topList(v, &ChatStat::stickers, members, 3);
    const std::string m3 = topList(v, &ChatStat::gifs, members, 3);
    if (!m1.empty()) s += "\n💬 Найактивніші:\n" + m1;
    if (!m2.empty()) s += "\n🎭 Стікери:\n" + m2;
    if (!m3.empty()) s += "\n🎞 Гіфки:\n" + m3;
    const std::string m4 = topList(v, &ChatStat::photos, members, 1);
    const std::string m5 = topList(v, &ChatStat::videos, members, 1);
    const std::string m6 = topList(v, &ChatStat::voices, members, 1);
    if (!m4.empty() || !m5.empty() || !m6.empty()) {
        s += "\n🏆 Лідери за типами:\n";
        if (!m4.empty()) s += "🖼 Фото: " + m4.substr(m4.find(' ') + 1);
        if (!m5.empty()) s += "🎬 Відео: " + m5.substr(m5.find(' ') + 1);
        if (!m6.empty()) s += "🎤 Голосові: " + m6.substr(m6.find(' ') + 1);
    }
    return s;
}

// ======================= Автонагадування про дедлайни =======================
// Нагадує за добу, за годину і коли термін минув. Що вже нагадано — пам'ятає у файлі reminded_<chat>.txt
static void checkDeadlineReminders(const std::string& token, const std::string& dataDir, long long chatId) {
    if (isSilenced(dataDir, chatId)) return;   // у режимі тиші нагадувань нема
    std::vector<std::string> dl = loadDeadlines(deadlinesPath(dataDir, chatId));
    if (dl.empty()) return;
    const std::string remPath = dataPath(dataDir, "reminded_" + std::to_string(chatId) + ".txt");
    std::set<std::string> texts(dl.begin(), dl.end());

    std::set<std::string> done;
    size_t loaded = 0;
    {
        std::ifstream f(remPath.c_str());
        std::string line;
        while (std::getline(f, line)) {
            line = trim(line);
            if (line.empty()) continue;
            ++loaded;
            std::vector<std::string> p = splitBar(line, 2);
            if (p.size() == 2 && texts.count(p[1])) done.insert(line); // стерті дедлайни відкидаємо
        }
    }
    bool changed = (done.size() != loaded);

    time_t now = time(nullptr);
    for (size_t i = 0; i < dl.size(); ++i) {
        time_t due;
        if (!parseDeadlineDate(dl[i], due)) continue;
        long long left = (long long)difftime(due, now);
        int stage;
        if (left > 86400) continue;
        else if (left > 3600) stage = 24;
        else if (left > 0) stage = 1;
        else if (left > -6 * 3600) stage = 0;
        else continue;

        std::string key = std::to_string(stage) + "|" + dl[i];
        if (done.count(key)) continue;

        std::string head = (stage == 24) ? "⏰ Нагадування: до дедлайну менше доби!"
                         : (stage == 1)  ? "🚨 Менше години до дедлайну!"
                                         : "⌛ Час дедлайну минув:";
        std::string msg = head + "\n\n" + dl[i];
        if (stage != 0) msg += "\n" + formatRemaining(left);
        if (sendMessage(token, chatId, msg)) { done.insert(key); changed = true; }
    }

    if (changed) {
        std::ofstream f(remPath.c_str(), std::ios::trunc);
        for (std::set<std::string>::iterator it = done.begin(); it != done.end(); ++it) f << *it << "\n";
    }
}

// ======================= Мінімальний JSON-розбір =======================
static unsigned hex4(const std::string& j, size_t pos) {
    if (pos + 4 > j.size()) return 0xFFFD;
    return (unsigned)std::strtoul(j.substr(pos, 4).c_str(), nullptr, 16);
}

// Читає JSON-рядок; p вказує на відкриваючу лапку. Обробляє \n, \", \\, \uXXXX і сурогатні пари (емодзі).
static std::string readJsonString(const std::string& j, size_t p) {
    std::string out;
    if (p >= j.size() || j[p] != '"') return out;
    ++p;
    while (p < j.size()) {
        char c = j[p];
        if (c == '"') break;
        if (c == '\\' && p + 1 < j.size()) {
            char e = j[p + 1];
            if (e == 'n') { out += '\n'; p += 2; }
            else if (e == 't') { out += '\t'; p += 2; }
            else if (e == 'r') { p += 2; }
            else if (e == 'u') {
                unsigned cp = hex4(j, p + 2);
                p += 6;
                if (cp >= 0xD800 && cp <= 0xDBFF && p + 5 < j.size() && j[p] == '\\' && j[p + 1] == 'u') {
                    unsigned lo = hex4(j, p + 2);
                    if (lo >= 0xDC00 && lo <= 0xDFFF) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        p += 6;
                    }
                }
                appendUtf8(out, cp);
            }
            else { out += e; p += 2; } // \" \\ \/
        } else {
            out += c;
            ++p;
        }
    }
    return out;
}

// Дістає "from":{"id":..,"first_name":..,"username":..} починаючи з позиції pos
static bool parseUserAt(const std::string& chunk, size_t pos, Member& m) {
    const std::string pat = "\"from\":{\"id\":";
    size_t p = chunk.find(pat, pos);
    if (p == std::string::npos) return false;
    size_t end = chunk.find('}', p);
    if (end == std::string::npos) return false;
    std::string sub = chunk.substr(p, end - p);
    if (contains(sub, "\"is_bot\":true")) return false;
    m.id = std::strtoll(sub.c_str() + pat.size(), nullptr, 10);
    size_t f = sub.find("\"first_name\":\"");
    m.name = (f != std::string::npos) ? readJsonString(sub, f + 13) : "";
    size_t u = sub.find("\"username\":\"");
    m.username = (u != std::string::npos) ? readJsonString(sub, u + 11) : "";
    return m.id != 0;
}

// Позиція значення після  "key":  (або npos)
static size_t findKey(const std::string& j, const std::string& key, size_t from = 0) {
    std::string pat = "\"" + key + "\":";
    size_t p = j.find(pat, from);
    if (p == std::string::npos) return std::string::npos;
    p += pat.size();
    while (p < j.size() && j[p] == ' ') ++p;
    return p;
}

// Повертає вміст об'єкта  "key":{ ... }  разом з дужками
static std::string getSection(const std::string& j, const std::string& key) {
    std::string pat = "\"" + key + "\":{";
    size_t p = j.find(pat);
    if (p == std::string::npos) return "";
    size_t start = p + pat.size() - 1;
    int depth = 0;
    for (size_t i = start; i < j.size(); ++i) {
        if (j[i] == '{') ++depth;
        else if (j[i] == '}') {
            --depth;
            if (depth == 0) return j.substr(start, i - start + 1);
        }
    }
    return "";
}

static bool readScalar(const std::string& section, const std::string& key, double& out) {
    size_t p = findKey(section, key);
    if (p == std::string::npos) return false;
    char* end = nullptr;
    out = std::strtod(section.c_str() + p, &end);
    return end != section.c_str() + p;
}

// Масив  "key":[a,b,c]  -> вектор рядків (лапки прибрано). Одиниці виміру ("key":"°C") не чіпає.
static std::vector<std::string> readArray(const std::string& j, const std::string& key) {
    std::vector<std::string> v;
    std::string pat = "\"" + key + "\":[";
    size_t p = j.find(pat);
    if (p == std::string::npos) return v;
    p += pat.size();
    size_t end = j.find(']', p);
    if (end == std::string::npos) return v;
    std::string body = j.substr(p, end - p);
    if (body.empty()) return v;
    std::string cur;
    for (size_t i = 0; i < body.size(); ++i) {
        char c = body[i];
        if (c == ',') { v.push_back(cur); cur.clear(); }
        else if (c != '"' && c != ' ') cur += c;
    }
    v.push_back(cur);
    return v;
}

static bool arrayDouble(const std::vector<std::string>& v, size_t i, double& out) {
    if (i >= v.size() || v[i].empty() || v[i] == "null") return false;
    char* end = nullptr;
    out = std::strtod(v[i].c_str(), &end);
    return end != v[i].c_str();
}

// ======================= Погода =======================
static void getWeatherIconAndDesc(int code, std::string& icon, std::string& desc) {
    switch (code) {
        case 0:  icon = "☀️"; desc = "Ясно"; break;
        case 1:  icon = "🌤"; desc = "Переважно ясно"; break;
        case 2:  icon = "⛅️"; desc = "Мінлива хмарність"; break;
        case 3:  icon = "☁️"; desc = "Похмуро"; break;
        case 45: case 48: icon = "🌫"; desc = "Туман"; break;
        case 51: case 53: case 55: icon = "🌧"; desc = "Мжичка"; break;
        case 56: case 57: icon = "🌧"; desc = "Крижана мжичка"; break;
        case 61: case 63: icon = "☁️☔️"; desc = "Похмуро, дощ"; break;
        case 65: icon = "🌧☔️"; desc = "Сильний дощ"; break;
        case 66: case 67: icon = "🌧"; desc = "Крижаний дощ"; break;
        case 71: case 73: case 75: case 77: icon = "🌨"; desc = "Сніг"; break;
        case 80: case 81: case 82: icon = "🌦"; desc = "Зливи"; break;
        case 85: case 86: icon = "🌨"; desc = "Снігопад"; break;
        case 95: case 96: case 99: icon = "⛈"; desc = "Гроза"; break;
        default: icon = "☁️"; desc = "Хмарно"; break;
    }
}

static std::string getWindDirection(double degree) {
    static const char* names[8] = {"Пн", "Пн-Сх", "Сх", "Пд-Сх", "Пд", "Пд-Зх", "Зх", "Пн-Зх"};
    degree = std::fmod(degree, 360.0);
    if (degree < 0) degree += 360.0;
    int idx = ((int)((degree + 22.5) / 45.0)) % 8;
    return names[idx];
}

// +12.3°C / -3.1°C
static std::string fmtTemp(double t) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%+.1f°C", t);
    return buf;
}

// Реальна якість повітря (європейський індекс). Якщо не вдалося отримати — повертає "".
static std::string getAirQualityLine() {
    std::string url = "https://air-quality-api.open-meteo.com/v1/air-quality?latitude=" + fmt(LAT, 4) +
                      "&longitude=" + fmt(LON, 4) + "&current=european_aqi&timezone=auto";
    std::string resp = execCurl(url, 15);
    double aqi = 0;
    if (!readScalar(getSection(resp, "current"), "european_aqi", aqi)) return "";

    std::string level;
    if (aqi <= 20) level = "добра";
    else if (aqi <= 40) level = "прийнятна";
    else if (aqi <= 60) level = "помірна";
    else if (aqi <= 80) level = "погана";
    else if (aqi <= 100) level = "дуже погана";
    else level = "небезпечна";

    return "Якість повітря 🌳 " + fmt(aqi, 0) + " AQI (" + level + ")\n";
}

// dayOffset: 0 — сьогодні, 1 — завтра
static std::string buildWeather(int dayOffset) {
    std::string url = "https://api.open-meteo.com/v1/forecast?latitude=" + fmt(LAT, 4) +
                      "&longitude=" + fmt(LON, 4) +
                      "&current=temperature_2m,relative_humidity_2m,apparent_temperature,surface_pressure,"
                      "wind_speed_10m,wind_direction_10m,weather_code"
                      "&hourly=temperature_2m,precipitation_probability,precipitation,weather_code,"
                      "wind_speed_10m,wind_direction_10m"
                      "&daily=sunrise,sunset&wind_speed_unit=ms&forecast_days=2&timezone=auto";

    std::string resp = execCurl(url, 30);
    std::vector<std::string> hTemp = readArray(resp, "temperature_2m");
    if (hTemp.empty()) return "⚠️ Помилка отримання даних від погодного сервера.";

    time_t t = time(nullptr) + dayOffset * 86400;
    tm lt = *localtime(&t);
    char dateBuf[16];
    strftime(dateBuf, sizeof(dateBuf), "%d.%m.%Y", &lt);

    std::string result = (dayOffset == 0 ? "Погода " : "Погода на завтра: ");
    result += PLACE_NAME + ", " + dateBuf + "\n\n";

    // --- Схід / захід сонця (з масиву daily) ---
    std::vector<std::string> sunrises = readArray(resp, "sunrise");
    std::vector<std::string> sunsets  = readArray(resp, "sunset");
    std::string sunriseTime = ((size_t)dayOffset < sunrises.size() && sunrises[dayOffset].size() >= 16)
                                  ? sunrises[dayOffset].substr(11, 5) : "--:--";
    std::string sunsetTime  = ((size_t)dayOffset < sunsets.size() && sunsets[dayOffset].size() >= 16)
                                  ? sunsets[dayOffset].substr(11, 5) : "--:--";

    // --- Поточна погода (тільки для сьогодні) ---
    if (dayOffset == 0) {
        std::string cur = getSection(resp, "current");
        double temp, app, hum, press, wind, windDir, code;
        if (readScalar(cur, "temperature_2m", temp)) {
            if (!readScalar(cur, "apparent_temperature", app)) app = temp;
            if (!readScalar(cur, "relative_humidity_2m", hum)) hum = 0;
            if (!readScalar(cur, "surface_pressure", press)) press = 0;
            if (!readScalar(cur, "wind_speed_10m", wind)) wind = 0;
            if (!readScalar(cur, "wind_direction_10m", windDir)) windDir = 0;
            if (!readScalar(cur, "weather_code", code)) code = 0;

            std::string icon, desc;
            getWeatherIconAndDesc((int)code, icon, desc);

            result += "Поточна\n";
            result += icon + " " + fmtTemp(temp) + " (Відчувається як " + fmtTemp(app) + ")\n";
            result += desc + "\n";
            if (press > 0) result += "Тиск: " + std::to_string((int)std::lround(press / 1.33322)) + " мм рт.ст.\n";
            result += "Вологість: " + fmt(hum, 0) + "%\n";
            result += "Вітер: " + getWindDirection(windDir) + ", " + fmt(wind, 1) + " м/с.\n";
        }
    }

    result += "Схід Сонця: " + sunriseTime + " 🌞 Захід Сонця: " + sunsetTime + "\n";

    if (dayOffset == 0) {
        std::string aq = getAirQualityLine();
        if (!aq.empty()) result += "\n" + aq;
    }

    result += "\nПрогноз на весь день (00:00 - 23:00)\n";

    std::vector<std::string> hWind = readArray(resp, "wind_speed_10m");
    std::vector<std::string> hDir  = readArray(resp, "wind_direction_10m");
    std::vector<std::string> hPrec = readArray(resp, "precipitation");
    std::vector<std::string> hProb = readArray(resp, "precipitation_probability");
    std::vector<std::string> hCode = readArray(resp, "weather_code");

    for (int h = 0; h < 24; ++h) {
        size_t i = (size_t)(dayOffset * 24 + h);
        double temp;
        if (!arrayDouble(hTemp, i, temp)) continue;

        double wind = 0, dir = 0, prec = 0, prob = -1, code = 0;
        arrayDouble(hWind, i, wind);
        arrayDouble(hDir, i, dir);
        arrayDouble(hPrec, i, prec);
        if (!arrayDouble(hProb, i, prob)) prob = -1;
        arrayDouble(hCode, i, code);

        std::string icon, desc;
        getWeatherIconAndDesc((int)code, icon, desc);

        char hourBuf[8];
        snprintf(hourBuf, sizeof(hourBuf), "%02d:00", h);

        result += std::string(hourBuf) + " " + icon + " " + fmtTemp(temp) + ", " +
                  getWindDirection(dir) + " " + fmt(wind, 1) + " м/с.";
        if (prec > 0.0) {
            result += " опади: " + fmt(prec, 1) + " мм";
            if (prob >= 0) result += " (~" + fmt(prob, 0) + "%)";
        }
        result += "\n";
    }

    result += "\n🔗 Джерело: " + SOURCE_URL;
    return result;
}

// ======================= Випадковість і фрази =======================
static std::mt19937& rng() {
    static std::mt19937 g((unsigned)time(nullptr) ^
        (unsigned)std::chrono::steady_clock::now().time_since_epoch().count());
    return g;
}

static int randInt(int a, int b) {
    std::uniform_int_distribution<int> d(a, b);
    return d(rng());
}

// Вибір фрази, що не повторює попередню
static const std::string& pickPhrase(const std::vector<std::string>& v, int& last) {
    int n = (int)v.size();
    int i = randInt(0, n - 1);
    if (n > 1 && i == last) i = (i + 1 + randInt(0, n - 2)) % n;
    last = i;
    return v[i];
}

static const std::vector<std::string>& morningOpenings() {
    static const std::vector<std::string> v = {
      "☀️ Доброго ранку! Чем гушє лес тим больше if else if else ",

  "🌅 Добрий ранок! Запам'ятай: всього одна помилка — і ти помилився.",
  "☕️ Добрий ранок! Краще посрати й спізнитися, ніж прийти вчасно й обісратися.",
  "🔪 Добрий ранок! Взяв ніж — ріж, взяв дошик — їж. Якщо заблукав у лісі — йди додому.",
  "🌸 Добрий ранок! Ми повинні залишатися мими, а вони — оними.",
  "🍀 Добрий ранок! Ніколи не відкладай на завтра те, на що можна забити сьогодні.",
  "🚗 Добрий ранок! У житті завжди є дві дороги: одна — перша, а друга — друга.",
  "💩 Добрий ранок! Не поспішайте витягувати людей із лайна. Можливо, це їхнє природне середовище існування.",
  "🐦 Добрий ранок! Слово — не горобець. Взагалі ніщо не горобець, крім самого горобця.",
  "🚰 Добрий ранок! Базар — як вода. Чим більше фільтруєш, тим менше проблем з нирками.",
  "🧍 Добрий ранок! Якщо тебе впустили — впади. Якщо тебе підняли — встань.",
  "🛏 Добрий ранок! Ніколи не здавайся, іди до своєї мети. А якщо втомився — ляж і лежи.",
  "🧭 Добрий ранок! Кожен з нас кудись іде, але не кожен знає, куди прийде.",
  "🚘 Добрий ранок! Життя — це як водіння авто: якщо їхати назад, то попереду буде те, що було ззаду.",
  "😂 Добрий ранок! Якщо твій друг упав — допоможи йому підвестися. Але спочатку добряче посмійся.",
  "💸 Добрий ранок! Гроші не купиш за гроші.",
  "😴 Добрий ранок! Хто рано встає — той цілий день хоче спати.",
  "🚪 Добрий ранок! Якщо двері зачинені — спробуй відкрити. Якщо відкриті — спробуй зачинити.",
  "🎯 Добрий ранок! Краще бути останнім у черзі за щастям, ніж першим у черзі за неприємностями.",
  "🐺 Добрий ранок! Вовк слабший за лева й тигра, але у цирку вовк не виступає. Він просто спить.",
  "💼 Добрий ранок! Робота — це не волк. Робота — ворк. А волк — це ходити.",
  "⚰️ Добрий ранок! «Безнадійно — це коли на кришку труни падає земля. Все інше можна виправити.»",
  "💬 Добрий ранок! «Хоч би якими прекрасними були ваші слова, судити про вас будуть за вашими вчинками.»",
  "🛡 Добрий ранок! «Будь самим собою, май свою точку зору, вмій постояти за себе і за своїх близьких — і тебе будуть поважати.»",
  "⚡️ Добрий ранок! «Чи панікую я? Ні. Але щодня я відчуваю страх із найрізноманітніших причин — і саме він мене мотивує.»",
  "🏋️ Добрий ранок! «Багато хто ходить до тренажерного залу виключно заради зовнішнього ефекту. Я роблю тільки ті вправи, які допомагають краще бігати, стрибати, бити й ухилятися.»",
  "🔥 Добрий ранок! «Якщо ти збираєшся щось зробити, роби це на повну або взагалі не берися.»",
  "🏙 Добрий ранок! «Я виріс на вулиці, тому знаю, що повагу не купують — її заробляють.»",
  "🎯 Добрий ранок! «Найкращий спосіб навчитися чомусь — це кинути себе в центр подій і розібратися на місці.»",
  "🚫 Добрий ранок! «Не витрачай час на виправдання перед тими, хто заздалегідь вирішив тебе не розуміти.»",
  "🤝 Добрий ранок! «Усі мої ролі — це просто екшн та розвага, але в реальному житті найважливіше — це залишатися спокійним і надійним чоловіком.»"

    };
    return v;
}

static const std::vector<std::string>& morningWishes() {
    static const std::vector<std::string> v = {
        "Нехай усе вдається з першої спроби.",
        "Бажаю легких пар і м'яких дедлайнів.",
        "Нехай інтернет не підводить, а Zoom не глючить.",
        "Усміхніться — вам це личить 😊",
        "Нехай сьогодні буде більше приємного, ніж потрібного.",
        "Хай день буде продуктивним, а настрій — відмінним.",
        "Ви молодці, і сьогодні це знову стане очевидним.",
        "Не забудьте поснідати й випити води 💧",
        "Хай сьогодні вам щастить у всьому, навіть у дрібницях.",
        "Нехай цей день принесе хоча б три приводи для радості.",
        "Нехай кожна пара буде цікавою, а перерва — довшою.",
        "Бажаю спокійних нервів і чіткого інтернету.",
        "Нехай усе заплановане сьогодні здійсниться без зайвих клопотів.",
        "Не забудьте посміхнутися людям навколо — це заразно 😊",
        "Хай сьогодні вам трапляться лише приємні люди й гарні новини.",
        "Бажаю енергії на весь день і тепла на душі.",
        "Нехай ваш настрій сьогодні тримається на висоті.",
        "Хай вдача супроводжує кожен ваш крок.",
        "Бажаю не загубити нічого важливого і знайти щось приємне.",
        "Нехай день пройде легко, а вечір порадує.",
        "Хай завдання здаються простішими, а дедлайни — далі.",
        "Бажаю чашку смачної кави й добре слово від близьких ☕️",
        "Нехай у вас усе складається так, як ви задумали.",
        "Не забувайте відпочивати між справами — це теж важливо.",
        "Бажаю знайти час для себе навіть у найзавантаженіший день.",
        "Хай сьогодні вас оточує турбота й підтримка.",
        "Нехай кожна маленька справа приносить задоволення.",
        "Бажаю, щоб цей день запам'ятався чимось хорошим.",
        "Хай ваші ідеї сьогодні знаходять відгук.",
        "Нехай ранкова енергія затримається до самого вечора.",
        "Бажаю бути в потрібний час у потрібному місці.",
        "Хай сьогодні вас радують дрібниці — вони найкращі.",
        "Нехай пари минають непомітно, а оцінки тішать.",
        "Бажаю бадьорості й гарного настрою всій команді!",
        "Хай цей день буде добрим до вас так само, як ви до інших 💛"
    };
    return v;
}

static std::string buildMorningGreeting() {
    static int lo = -1, lw = -1;
    return pickPhrase(morningOpenings(), lo) + "\n\n" + pickPhrase(morningWishes(), lw);
}

// ======================= Олівець =======================
static const int  PENCIL_MAX_GAIN     = 10;   // максимум +10 см
static const int  PENCIL_MAX_LOSS     = 5;    // максимум -5 см

// tries — додаткові спроби, які видав власник бота (витрачаються, коли безкоштовна спроба на сьогодні вже була).
// Файл: id|см|остання_дата|спроби  (старі рядки без 4-го поля читаються як 0 спроб)
struct Pencil {
    long long id; int cm; std::string lastDate; int tries;
    Pencil() : id(0), cm(0), tries(0) {}
};

static std::vector<Pencil> loadPencils(const std::string& path) {
    std::vector<Pencil> v;
    std::ifstream f(path.c_str());
    std::string line;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty()) continue;
        std::vector<std::string> p = splitBar(line, 4);
        if (p.size() < 2) continue;
        Pencil x;
        x.id = std::strtoll(p[0].c_str(), nullptr, 10);
        x.cm = std::atoi(p[1].c_str());
        x.lastDate = p.size() > 2 ? p[2] : "";
        x.tries = p.size() > 3 ? std::max(0, std::atoi(p[3].c_str())) : 0;
        v.push_back(x);
    }
    return v;
}

static bool savePencils(const std::string& path, const std::vector<Pencil>& v) {
    std::ofstream f(path.c_str(), std::ios::trunc);
    if (!f.is_open()) return false;
    for (size_t i = 0; i < v.size(); ++i)
        f << v[i].id << "|" << v[i].cm << "|" << v[i].lastDate << "|" << v[i].tries << "\n";
    f.flush();
    return f.good();
}

static std::string rollPencil(const std::string& path, long long id, const std::string& name) {
    std::vector<Pencil> v = loadPencils(path);
    std::string today = dateStr(0);
    size_t idx = v.size();
    for (size_t i = 0; i < v.size(); ++i) if (v[i].id == id) { idx = i; break; }
    if (idx == v.size()) { Pencil n; n.id = id; v.push_back(n); }
    Pencil& p = v[idx];

    bool usedBonus = false;
    if (p.lastDate == today) {   // безкоштовна спроба на сьогодні вже була
        if (p.tries <= 0)
            return "✏️ " + name + ", сьогодні ти вже міряв олівець. Зараз він " +
                   std::to_string(p.cm) + " см. Приходь завтра!";
        --p.tries;               // є додаткова спроба від власника — витрачаємо її
        usedBonus = true;
    }

    int before = p.cm;
    // Зміна ЗАВЖДИ ≠ 0: або -5..-1, або +1..+10 (мінус не опустить нижче 0 см)
    int maxLoss = std::min(PENCIL_MAX_LOSS, before);
    int total   = maxLoss + PENCIL_MAX_GAIN;
    int rIdx    = randInt(0, total - 1);
    int delta   = (rIdx < maxLoss) ? -(maxLoss - rIdx) : (rIdx - maxLoss + 1);
    p.cm = before + delta;
    int real = p.cm - before;
    p.lastDate = today;
    int now = p.cm;
    int triesLeft = p.tries;
    if (!savePencils(path, v))
        return "❌ Не вдалося зберегти олівець: немає доступу до сховища (перевір DATA_DIR / том).";

    std::string head;
    if (real > 0)      head = "📈 Олівець " + name + " виріс на +" + std::to_string(real) + " см!";
    else if (real < 0) head = "📉 Олівець " + name + " зменшився на " + std::to_string(-real) + " см...";
    else               head = "😐 Олівець " + name + " не змінився.";
    std::string res = "✏️ " + head + "\nТепер він: " + std::to_string(now) + " см";
    if (usedBonus)
        res += "\n🎟 Витрачено додаткову спробу. Залишилось: " + std::to_string(triesLeft);
    else if (triesLeft > 0)
        res += "\n🎟 Додаткових спроб: " + std::to_string(triesLeft) + " — напиши «Збільшити олівець» ще раз";
    return res;
}

// Адмін: встановити точний розмір олівця будь-якому учаснику
static bool setPencil(const std::string& path, long long id, int cm) {
    std::vector<Pencil> v = loadPencils(path);
    size_t idx = v.size();
    for (size_t i = 0; i < v.size(); ++i) if (v[i].id == id) { idx = i; break; }
    if (idx == v.size()) { Pencil n; n.id = id; v.push_back(n); }
    v[idx].cm = cm;
    return savePencils(path, v);
}

// Адмін: додати (delta > 0) або відняти (delta < 0) см від поточного розміру. Нижче 0 не опускається.
static bool adjustPencil(const std::string& path, long long id, long long delta, long long& newCm) {
    std::vector<Pencil> v = loadPencils(path);
    size_t idx = v.size();
    for (size_t i = 0; i < v.size(); ++i) if (v[i].id == id) { idx = i; break; }
    if (idx == v.size()) { Pencil n; n.id = id; v.push_back(n); }
    long long r = (long long)v[idx].cm + delta;
    if (r < 0) r = 0;
    if (r > 1000000) r = 1000000;
    v[idx].cm = (int)r;
    newCm = r;
    return savePencils(path, v);
}

// Власник: додати (delta > 0) або забрати (delta < 0) додаткові спроби. Нижче 0 не опускається.
static bool addPencilTries(const std::string& path, long long id, long long delta, long long& total) {
    std::vector<Pencil> v = loadPencils(path);
    size_t idx = v.size();
    for (size_t i = 0; i < v.size(); ++i) if (v[i].id == id) { idx = i; break; }
    if (idx == v.size()) { Pencil n; n.id = id; v.push_back(n); }
    long long r = (long long)v[idx].tries + delta;
    if (r < 0) r = 0;
    if (r > 100000) r = 100000;
    v[idx].tries = (int)r;
    total = r;
    return savePencils(path, v);
}

// ---- Олівці для тих, кого бот ще не знає (ніколи не писав у чаті) ----
// Telegram не дає боту знайти людину за ніком, поки вона не з'явилась у чаті. Тому зміну записуємо
// у файл pencil_pending_<чат>.txt (рядок: нік|дія|см, дія: s=встановити, a=додати, m=відняти)
// і застосовуємо автоматично, коли ця людина вперше напише в чаті.
// (дія t = додати додаткові спроби, їх видає лише власник)
static std::string pencilPendingPath(const std::string& dataDir, long long chatId) {
    return dataPath(dataDir, "pencil_pending_" + std::to_string(chatId) + ".txt");
}

static bool addPencilPending(const std::string& path, const std::string& usernameLow, char op, long long cm) {
    std::ofstream f(path.c_str(), std::ios::app);
    if (!f.is_open()) return false;
    f << usernameLow << "|" << op << "|" << cm << "\n";
    f.flush();
    return f.good();
}

// Повертає true, якщо щось було застосовано
static bool applyPencilPending(const std::string& pendingPath, const std::string& pencilPath, const Member& m) {
    const std::string uname = toLowerUa(m.username);
    if (uname.empty()) return false;
    std::vector<std::string> keep;
    bool applied = false;
    {
        std::ifstream f(pendingPath.c_str());
        std::string line;
        while (std::getline(f, line)) {
            line = trim(line);
            if (line.empty()) continue;
            std::vector<std::string> p = splitBar(line, 3);
            if (p.size() < 3 || p[0] != uname || p[1].empty()) { keep.push_back(line); continue; }
            long long cm = std::strtoll(p[2].c_str(), nullptr, 10);
            long long tmp = 0;
            bool ok = false;
            if (p[1][0] == 's')      ok = setPencil(pencilPath, m.id, (int)cm);
            else if (p[1][0] == 'a') ok = adjustPencil(pencilPath, m.id, cm, tmp);
            else if (p[1][0] == 'm') ok = adjustPencil(pencilPath, m.id, -cm, tmp);
            else if (p[1][0] == 't') ok = addPencilTries(pencilPath, m.id, cm, tmp);
            if (ok) applied = true; else keep.push_back(line);
        }
    }
    if (applied) {
        std::ofstream f(pendingPath.c_str(), std::ios::trunc);
        for (size_t i = 0; i < keep.size(); ++i) f << keep[i] << "\n";
    }
    return applied;
}

static std::string buildPencilTop(const std::string& path, const std::vector<Member>& members) {
    std::vector<Pencil> v = loadPencils(path);
    if (v.empty()) return "✏️ Ще ніхто не міряв олівець.\nНапиши: Збільшити олівець";
    std::vector<std::pair<int, long long> > order;
    for (size_t i = 0; i < v.size(); ++i) order.push_back(std::make_pair(-v[i].cm, v[i].id));
    std::sort(order.begin(), order.end());
    static const char* medals[3] = {"🥇", "🥈", "🥉"};
    std::string s = "✏️ Рейтинг олівців\n\n";
    for (size_t i = 0; i < order.size(); ++i) {
        s += (i < 3 ? std::string(medals[i]) : std::to_string(i + 1) + ".") + " " +
             nameOf(members, order[i].second) + " — " + std::to_string(-order[i].first) + " см\n";
    }
    return s;
}

// Рейтинг олівців перезаписується у файл щоразу, коли змінюються дані (старий вміст стирається),
// а за командою бот просто читає цей файл.
static std::string pencilTopFilePath(const std::string& dataDir, long long chatId) {
    return dataPath(dataDir, "pencil_top_" + std::to_string(chatId) + ".txt");
}

// Будує рейтинг олівців заново й перезаписує файл
static std::string refreshPencilTopFile(const std::string& dataDir, long long chatId,
                                        const std::string& pencilPath, const std::string& membersPath) {
    std::string text = buildPencilTop(pencilPath, loadMembers(membersPath));
    writeTextFile(pencilTopFilePath(dataDir, chatId), text);
    return text;
}

// Читає рейтинг олівців з файлу (якщо файлу ще немає — створює)
static std::string readPencilTop(const std::string& dataDir, long long chatId,
                                 const std::string& pencilPath, const std::string& membersPath) {
    std::string s = readTextFile(pencilTopFilePath(dataDir, chatId));
    if (s.empty()) return refreshPencilTopFile(dataDir, chatId, pencilPath, membersPath);
    return s;
}

// ======================= Відео та фото з TikTok / Instagram =======================
static const long long TG_VIDEO_LIMIT  = 49000000LL;  // Telegram дозволяє боту до 50 МБ — лишаємо запас
static const long long TG_VIDEO_TARGET = 46000000LL;  // до цього розміру стискаємо завеликі відео
static const long long TG_PHOTO_LIMIT  = 9500000LL;   // ліміт фото в Telegram — 10 МБ
static const size_t    MAX_MEDIA_ITEMS = 40;          // скільки файлів максимум беремо з одного посилання
static const char*     BROWSER_UA = "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
                                    "(KHTML, like Gecko) Chrome/124.0.0.0 Safari/537.36";

struct MediaItem { std::string url; bool isVideo; MediaItem() : isVideo(false) {} MediaItem(const std::string& u, bool v) : url(u), isVideo(v) {} };
struct PreparedMedia { std::string file; bool isVideo; PreparedMedia() : isVideo(false) {} PreparedMedia(const std::string& f, bool v) : file(f), isVideo(v) {} };
struct MediaLink { std::string url, source; };

static long long fileSize(const std::string& path) {
    std::ifstream f(path.c_str(), std::ios::binary | std::ios::ate);
    if (!f.is_open()) return -1;
    return (long long)f.tellg();
}

static std::string runAndRead(const std::string& cmd) {
    std::string f = tmpName("run_");
    system((cmd + " > \"" + f + "\" 2>&1").c_str());
    std::string r = readTextFile(f);
    remove(f.c_str());
    return r;
}

static std::string firstLine(const std::string& s) {
    std::string t = trim(s);
    size_t p = t.find('\n');
    return trim(p == std::string::npos ? t : t.substr(0, p));
}

static std::string lastLine(const std::string& s) {
    std::string t = trim(s);
    size_t p = t.rfind('\n');
    return trim(p == std::string::npos ? t : t.substr(p + 1));
}

static std::string shortText(const std::string& s, size_t n) {
    return s.size() <= n ? s : s.substr(0, n) + "…";
}

static void sleepMs(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

// ---------- URL ----------
// Хост із URL (порожній рядок, якщо URL підозрілий: userinfo "@" або порт)
static std::string getHost(const std::string& url) {
    size_t p = url.find("://");
    if (p == std::string::npos) return "";
    p += 3;
    size_t e = url.find_first_of("/?#", p);
    std::string h = (e == std::string::npos) ? url.substr(p) : url.substr(p, e - p);
    if (h.find('@') != std::string::npos || h.find(':') != std::string::npos) return "";
    return toLowerUa(h);
}

static std::string getPath(const std::string& url) {
    size_t p = url.find("://");
    if (p == std::string::npos) return "";
    p += 3;
    size_t e = url.find('/', p);
    return e == std::string::npos ? "" : url.substr(e);
}

// host == domain або є його піддоменом (www.tiktok.com, vm.tiktok.com)
static bool hostIs(const std::string& h, const std::string& d) {
    if (h == d) return true;
    return h.size() > d.size() &&
           h.compare(h.size() - d.size(), d.size(), d) == 0 &&
           h[h.size() - d.size() - 1] == '.';
}

// URL потрапляє в командний рядок (yt-dlp / gallery-dl), тому пропускаємо лише безпечні символи
static bool safeUrlChars(const std::string& u) {
    static const std::string extra = "-._~:/?=&+@,#%";
    for (size_t i = 0; i < u.size(); ++i) {
        unsigned char c = (unsigned char)u[i];
        if (!(std::isalnum(c) || extra.find((char)c) != std::string::npos)) return false;
    }
    return true;
}

// Посилання на медіа (CDN) ми передаємо в curl через файл-конфіг, а не через командний рядок,
// тому довгі підписані посилання з %, *, ! тощо — це нормально. Забороняємо лише небезпечне.
static bool safeMediaUrl(const std::string& u) {
    if (u.empty() || u.size() > 6000) return false;
    for (size_t i = 0; i < u.size(); ++i) {
        unsigned char c = (unsigned char)u[i];
        if (c <= 0x20 || c == 0x7F || c == '"' || c == '\\' || c == '`' || c == '<' || c == '>') return false;
    }
    return startsWith(u, "https://");
}

// Приводить слово до вигляду https://host/path (без ?параметрів і #якорів).
// Повертає false, якщо це не посилання на пост TikTok / Instagram.
static bool classifyMediaUrl(std::string tok, std::string& clean, std::string& source) {
    // прибираємо розділові знаки та не-ASCII символи (лапки «», …, емодзі), що прилипли до посилання
    while (!tok.empty() && ((unsigned char)tok[tok.size() - 1] >= 0x80 ||
                            std::string(".,;:!?)>]}'\"").find(tok[tok.size() - 1]) != std::string::npos))
        tok.erase(tok.size() - 1);
    while (!tok.empty() && ((unsigned char)tok[0] >= 0x80 ||
                            std::string("(<[{'\"").find(tok[0]) != std::string::npos)) tok.erase(0, 1);
    if (tok.empty()) return false;

    std::string low = toLowerUa(tok);
    if (startsWith(low, "http://")) tok = "https://" + tok.substr(7);
    else if (!startsWith(low, "https://")) {
        static const char* pre[] = { "www.tiktok.com/", "vm.tiktok.com/", "vt.tiktok.com/", "m.tiktok.com/",
                                     "tiktok.com/", "www.instagram.com/", "instagram.com/", "instagr.am/",
                                     "www.instagr.am/" };
        bool ok = false;
        for (size_t i = 0; i < sizeof(pre) / sizeof(pre[0]); ++i) if (startsWith(low, pre[i])) ok = true;
        if (!ok) return false;
        tok = "https://" + tok;
    }
    // параметри (?igsh=..., ?utm_...) та якорі не потрібні — з ними посилання лише довше і ламкіше
    size_t q = tok.find_first_of("?#");
    if (q != std::string::npos) tok.erase(q);
    if (tok.size() > 600 || !safeUrlChars(tok)) return false;

    std::string host = getHost(tok);
    if (host.empty()) return false;
    std::string path = getPath(tok);

    if (hostIs(host, "tiktok.com")) {
        if (path.size() <= 1) return false;
        if (startsWith(path, "/@") && !contains(path, "/video/") && !contains(path, "/photo/")) return false; // профіль
        source = "TikTok"; clean = tok; return true;
    }
    if (hostIs(host, "instagram.com") || hostIs(host, "instagr.am")) {
        if (path == "/reels" || path == "/reels/") return false;
        if (contains(path, "/reel/") || contains(path, "/reels/") || contains(path, "/p/") ||
            contains(path, "/tv/") || contains(path, "/share/")) {
            source = "Instagram"; clean = tok; return true;
        }
    }
    return false;
}

// Усі (до maxLinks) посилання TikTok / Instagram у тексті
static std::vector<MediaLink> extractMediaLinks(const std::string& text, size_t maxLinks = 3) {
    std::vector<MediaLink> res;
    std::string cur;
    for (size_t i = 0; i <= text.size(); ++i) {
        if (i == text.size() || std::isspace((unsigned char)text[i])) {
            std::string clean, source;
            if (!cur.empty() && classifyMediaUrl(cur, clean, source)) {
                bool dup = false;
                for (size_t k = 0; k < res.size(); ++k) if (res[k].url == clean) dup = true;
                if (!dup) {
                    MediaLink l; l.url = clean; l.source = source;
                    res.push_back(l);
                    if (res.size() >= maxLinks) break;
                }
            }
            cur.clear();
        } else cur += text[i];
    }
    return res;
}

// ---------- curl через файл-конфіг (без проблем з лапками й спецсимволами в командному рядку) ----------
static std::string cfgEscape(const std::string& s) {
    std::string r;
    for (size_t i = 0; i < s.size(); ++i) {
        char c = s[i];
        if (c == '\\') r += "\\\\";
        else if (c == '"') r += "\\\"";
        else if (c == '\n') r += "\\n";
        else if (c == '\r') {}
        else r += c;
    }
    return r;
}

static int runCurlCfg(const std::string& cfgBody, const std::string& stdoutFile = "") {
    std::string cfg = tmpName("cfg_");
    writeTextFile(cfg, cfgBody);
    std::string cmd = "curl -K \"" + cfg + "\"";
    if (!stdoutFile.empty()) cmd += " > \"" + stdoutFile + "\"";
    int code = system(cmd.c_str());
    remove(cfg.c_str());
    return code;
}

static bool downloadFileCurl(const std::string& url, const std::string& file, int maxTimeSec,
                             long long maxBytes, const std::string& referer = "") {
    std::string cfg = "url = \"" + cfgEscape(url) + "\"\n"
                      "output = \"" + cfgEscape(file) + "\"\n"
                      "silent\nlocation\nfail\n"
                      "retry = 2\nretry-delay = 1\n"
                      "max-time = " + std::to_string(maxTimeSec) + "\n"
                      "max-filesize = " + std::to_string(maxBytes) + "\n"
                      "user-agent = \"" + std::string(BROWSER_UA) + "\"\n";
    if (!referer.empty()) cfg += "referer = \"" + cfgEscape(referer) + "\"\n";
    int code = runCurlCfg(cfg);
    long long sz = fileSize(file);
    if (code != 0 || sz <= 0) { remove(file.c_str()); return false; }
    return true;
}

static std::string fetchTextCurl(const std::string& url, int maxTimeSec = 30) {
    std::string res = tmpName("ft_");
    std::string cfg = "url = \"" + cfgEscape(url) + "\"\nsilent\nlocation\n"
                      "max-time = " + std::to_string(maxTimeSec) + "\n"
                      "user-agent = \"" + std::string(BROWSER_UA) + "\"\n";
    runCurlCfg(cfg, res);
    std::string r = readTextFile(res);
    remove(res.c_str());
    return r;
}

// Короткі посилання (vm.tiktok.com, tiktok.com/t/..., instagram.com/share/...) розгортаємо до повних
static bool needsResolve(const std::string& url, const std::string& source) {
    std::string path = getPath(url);
    if (source == "TikTok") return !contains(path, "/video/") && !contains(path, "/photo/");
    return contains(path, "/share/");
}

static std::string resolveUrl(const std::string& url, const std::string& source) {
    if (!needsResolve(url, source)) return url;
    std::string body = tmpName("rb_"), res = tmpName("rr_");
    std::string cfg = "url = \"" + cfgEscape(url) + "\"\n"
                      "output = \"" + cfgEscape(body) + "\"\n"
                      "write-out = \"%{url_effective}\"\n"
                      "location\nsilent\nmax-time = 20\n"
                      "user-agent = \"" + std::string(BROWSER_UA) + "\"\n";
    runCurlCfg(cfg, res);
    std::string eff = readTextFile(res);
    remove(res.c_str());
    remove(body.c_str());
    std::string clean, src2;
    if (!eff.empty() && classifyMediaUrl(eff, clean, src2) && src2 == source && !needsResolve(clean, source))
        return clean;
    return url;
}

// Важке перекодування (libx264) на слабкому сервері з'їдає весь CPU і пам'ять, тому за замовчуванням воно ВИМКНЕНЕ:
// бот шле лише ті відео, що вже підходять Telegram (H.264, до ~49 МБ), або дешево переупаковує їх.
// Увімкнути перекодування: змінна середовища ALLOW_TRANSCODE=1 (потрібен потужніший сервер).
static bool allowTranscode() {
    static const bool v = (getEnv("ALLOW_TRANSCODE") == "1");
    return v;
}

// ---------- yt-dlp ----------
// err — остання рядок помилки від yt-dlp (для діагностики)
static bool downloadVideo(const std::string& url, const std::string& outFile,
                          const std::string& cookies, std::string& err, bool impersonate = false) {
    std::string errFile = tmpName("err_");
    std::string cmd;
#ifndef _WIN32
    cmd = "timeout 300 nice -n 10 ";
#endif
    // bv*+ba/b — найкраще відео + найкращий звук (Instagram часто віддає їх окремо), інакше готовий файл;
    // -S віддає перевагу H.264 (його Telegram програє без перекодування)
    cmd += "yt-dlp --no-playlist --no-warnings -q --socket-timeout 20 --retries 1 --max-filesize " + std::string(allowTranscode() ? "100M" : "49M") + " "
           "--merge-output-format mp4 -f \"bv*+ba/b\" -S \"vcodec:h264,res:720,acodec:m4a\" "
           "-o \"" + outFile + "\" ";
    if (impersonate) cmd += "--impersonate chrome ";
    if (!cookies.empty()) cmd += "--cookies \"" + cookies + "\" ";
    cmd += "\"" + url + "\"";
#ifdef _WIN32
    cmd += " > NUL 2> " + errFile;
#else
    cmd += " > /dev/null 2> " + errFile;
#endif
    int code = system(cmd.c_str());
    std::string errText = readTextFile(errFile);
    remove(errFile.c_str());
    long long sz = fileSize(outFile);
    bool ok = (code == 0 && sz > 0);
    if (!ok) {
        std::cerr << "❌ yt-dlp: код " << code << ", розмір файлу " << sz << ", помилка:\n" << errText << std::endl;
        err = lastLine(errText);
        if (err.empty()) err = "yt-dlp завершився з кодом " + std::to_string(code);
        remove((outFile + ".part").c_str());
        remove((outFile + ".ytdl").c_str());
    }
    return ok;
}

// ---------- tikwm.com (запасний варіант для TikTok: відео без вотермарки і фото-пости) ----------
// Пробуємо обидва домени API (якщо один не відповідає або віддає сторінку-заглушку Cloudflare — другий може спрацювати)
static bool tikwmQuery(const std::string& url, std::string& resp) {
    static const char* const apiUrls[] = { "https://www.tikwm.com/api/", "https://tikwm.com/api/" };
    for (size_t h = 0; h < sizeof(apiUrls) / sizeof(apiUrls[0]); ++h) {
        for (int attempt = 0; attempt < 3; ++attempt) {
            std::string res = tmpName("tw_");
            std::string cfg = "get\nurl = \"" + std::string(apiUrls[h]) + "\"\n"
                              "data-urlencode = \"url=" + cfgEscape(url) + "\"\n"
                              "data-urlencode = \"hd=1\"\n"
                              "silent\nlocation\nmax-time = 30\n"
                              "header = \"Accept: application/json, text/plain, */*\"\n"
                              "user-agent = \"" + std::string(BROWSER_UA) + "\"\n";
            runCurlCfg(cfg, res);
            resp = readTextFile(res);
            remove(res.c_str());
            size_t cp = findKey(resp, "code");
            if (cp != std::string::npos && cp < resp.size() && resp[cp] == '0') return true;
            if (contains(resp, "imit")) sleepMs(1500);   // «Free Api Limit: 1 request/second»
            else if (resp.empty()) sleepMs(800);
            else break;                                  // дивна відповідь — пробуємо інший домен
        }
    }
    return false;
}

// Значення ключа tikwm (до блоку music_info, бо там теж є "play" — це mp3)
static std::string tikwmField(const std::string& resp, const std::string& key) {
    size_t p = findKey(resp, key);
    size_t lim = resp.find("\"music_info\"");
    if (p == std::string::npos || p >= resp.size() || resp[p] != '"') return "";
    if (lim != std::string::npos && p > lim) return "";
    std::string u = readJsonString(resp, p);
    if (startsWith(u, "/")) u = "https://www.tikwm.com" + u;
    return u;
}

// Дістає масив "images":["https://...","https://..."] з відповіді tikwm (фото-пости TikTok)
static std::vector<std::string> extractTikwmImages(const std::string& resp) {
    std::vector<std::string> v;
    size_t p = findKey(resp, "images");
    if (p == std::string::npos || p >= resp.size() || resp[p] != '[') return v;
    ++p;
    while (p < resp.size() && resp[p] != ']') {
        if (resp[p] == '"') {
            std::string u = readJsonString(resp, p);
            if (safeMediaUrl(u)) v.push_back(u);
            ++p; // повз відкриваючу лапку
            while (p < resp.size() && resp[p] != '"') { if (resp[p] == '\\') ++p; ++p; }
        }
        ++p;
    }
    return v;
}

// ---------- gallery-dl / Instagram ----------
static bool pathHasExt(const std::string& lowPath, const char* const* exts, size_t n) {
    for (size_t k = 0; k < n; ++k) {
        std::string e = exts[k];
        if (lowPath.size() >= e.size() && lowPath.compare(lowPath.size() - e.size(), e.size(), e) == 0) return true;
    }
    return false;
}

// Рядки виводу gallery-dl -g -> список фото/відео (карусель може містити і те, і те)
static void parseMediaLines(const std::string& text, std::vector<MediaItem>& out, std::string* lastErr = nullptr) {
    static const char* const imgExt[] = { ".jpg", ".jpeg", ".png", ".webp", ".heic" };
    static const char* const vidExt[] = { ".mp4", ".mov", ".m4v", ".webm" };
    std::string cur;
    for (size_t i = 0; i <= text.size(); ++i) {
        if (i == text.size() || text[i] == '\n') {
            std::string line = trim(cur);
            cur.clear();
            if (startsWith(line, "| ")) line = trim(line.substr(2));   // «дочірні» посилання gallery-dl
            if (line.empty()) continue;
            if (!startsWith(line, "https://")) {
                if (lastErr && (contains(line, "error") || contains(line, "Error") || startsWith(line, "["))) *lastErr = line;
                continue;
            }
            if (!safeMediaUrl(line)) continue;
            std::string lowPath = toLowerUa(line.substr(0, line.find('?')));
            bool isImg = pathHasExt(lowPath, imgExt, 5), isVid = pathHasExt(lowPath, vidExt, 4);
            if (!isImg && !isVid) continue;
            bool dup = false;
            for (size_t k = 0; k < out.size(); ++k) if (out[k].url == line) dup = true;
            if (!dup) out.push_back(MediaItem(line, isVid));
        } else cur += text[i];
    }
}

static void fetchInstagramItems(const std::string& url, const std::string& cookies,
                                std::vector<MediaItem>& out, std::string& err) {
    std::string cmd;
#ifndef _WIN32
    cmd = "timeout 60 ";
#endif
    // -R 1 і sleep-429=0: при 429 (Instagram обмежив IP) не чекаємо хвилинами, а одразу йдемо до запасного варіанта
    cmd += "gallery-dl -R 1 -o sleep-429=0 -g ";
    if (!cookies.empty()) cmd += "--cookies \"" + cookies + "\" ";
    cmd += "\"" + url + "\"";
    std::string lastErr;
    std::string raw = runAndRead(cmd);
    parseMediaLines(raw, out, &lastErr);
    if (out.empty() && lastErr.empty()) lastErr = shortText(lastLine(raw), 200);
    if (out.empty()) {
        std::cerr << "❌ gallery-dl: " << (trim(raw).empty() ? std::string("(порожній вивід — gallery-dl не встановлений або не відповів)")
                                                              : shortText(raw, 500)) << std::endl;
        if (trim(lastErr).empty()) lastErr = "gallery-dl нічого не повернув (перевір, що він встановлений і заданий IG_COOKIES)";
        if (contains(raw, "429") || contains(raw, "Too Many Requests"))
            lastErr = "Instagram тимчасово обмежив запити з IP сервера (429). Допомагає cookies.txt (IG_COOKIES) або проксі.";
        err = lastErr;
    }
}

static std::string igShortcode(const std::string& url) {
    static const char* const marks[] = { "/p/", "/reel/", "/reels/", "/tv/" };
    for (size_t i = 0; i < 4; ++i) {
        size_t p = url.find(marks[i]);
        if (p == std::string::npos) continue;
        p += std::strlen(marks[i]);
        size_t e = url.find_first_of("/?#", p);
        return url.substr(p, e == std::string::npos ? std::string::npos : e - p);
    }
    return "";
}

// Запасний варіант для Instagram без cookies: публічна embed-сторінка (дає перше фото/відео поста)
static void fetchInstagramEmbed(const std::string& url, std::vector<MediaItem>& out) {
    std::string code = igShortcode(url);
    if (code.empty() || !safeUrlChars(code)) return;
    std::string html = fetchTextCurl("https://www.instagram.com/p/" + code + "/embed/captioned/", 30);
    if (html.empty()) return;

    size_t v = html.find("\"video_url\":\"");
    if (v != std::string::npos) {
        std::string u = readJsonString(html, v + 12);
        if (safeMediaUrl(u)) { out.push_back(MediaItem(u, true)); return; }
    }
    size_t c = html.find("class=\"EmbeddedMediaImage\"");
    if (c != std::string::npos) {
        size_t s = html.find("src=\"", c);
        if (s != std::string::npos) {
            s += 5;
            size_t e = html.find('"', s);
            if (e != std::string::npos) {
                std::string u = html.substr(s, e - s);
                size_t a;
                while ((a = u.find("&amp;")) != std::string::npos) u.replace(a, 5, "&");
                if (safeMediaUrl(u)) out.push_back(MediaItem(u, false));
            }
        }
    }
}

// ---------- Підготовка файлів під вимоги Telegram ----------
static std::string sniffKind(const std::string& path) {
    std::ifstream f(path.c_str(), std::ios::binary);
    unsigned char b[16] = {0};
    f.read((char*)b, 16);
    if (b[0] == 0xFF && b[1] == 0xD8 && b[2] == 0xFF) return "jpg";
    if (b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G') return "png";
    if (b[0] == 'G' && b[1] == 'I' && b[2] == 'F') return "gif";
    if (std::memcmp(b, "RIFF", 4) == 0 && std::memcmp(b + 8, "WEBP", 4) == 0) return "webp";
    return "other";
}

static bool probeImageSize(const std::string& f, int& w, int& h) {
    std::string out = firstLine(runAndRead("ffprobe -v error -select_streams v:0 -show_entries stream=width,height "
                                           "-of csv=p=0 \"" + f + "\""));
    size_t c = out.find(',');
    if (c == std::string::npos) return false;
    w = std::atoi(out.substr(0, c).c_str());
    h = std::atoi(out.substr(c + 1).c_str());
    return w > 0 && h > 0;
}

// Telegram приймає як фото лише JPEG/PNG до 10 МБ і з розумними розмірами; решту (webp, heic, величезні) перекодовуємо
static std::string prepareImage(const std::string& in, std::vector<std::string>& trash) {
    std::string kind = sniffKind(in);
    long long sz = fileSize(in);
    int w = 0, h = 0;
    bool haveDims = probeImageSize(in, w, h);
    bool fine = (kind == "jpg" || kind == "png") && sz > 0 && sz <= TG_PHOTO_LIMIT &&
                (!haveDims || ((long long)w + h <= 9000 && w <= h * 19 && h <= w * 19));
    if (fine) return in;

    for (int attempt = 0; attempt < 2; ++attempt) {
        std::string out = tmpName("pi_") + ".jpg";
        trash.push_back(out);
        std::string side = attempt == 0 ? "2560" : "1600";
        std::string cmd = "ffmpeg -y -v error -i \"" + in + "\" -frames:v 1 "
                          "-vf \"scale=w='min(" + side + ",iw)':h='min(" + side + ",ih)':force_original_aspect_ratio=decrease\" "
                          "-q:v " + (attempt == 0 ? "3" : "8") + " \"" + out + "\"";
        system(cmd.c_str());
        long long s2 = fileSize(out);
        if (s2 > 0 && s2 <= TG_PHOTO_LIMIT) return out;
    }
    return in;   // не вийшло — спробуємо надіслати як є (далі є запас: надсилання документом)
}

struct VideoInfo {
    std::string vcodec, acodec;
    double dur;
    bool ok;
    VideoInfo() : dur(0), ok(false) {}
};

static VideoInfo probeVideo(const std::string& f) {
    VideoInfo vi;
    std::string out = runAndRead("ffprobe -v error -show_entries stream=codec_name,codec_type:format=duration "
                                 "-of default=nw=1 \"" + f + "\"");
    std::string lastCodec, cur;
    for (size_t i = 0; i <= out.size(); ++i) {
        if (i == out.size() || out[i] == '\n') {
            std::string line = trim(cur);
            cur.clear();
            if (startsWith(line, "codec_name=")) lastCodec = line.substr(11);
            else if (line == "codec_type=video") { if (vi.vcodec.empty()) vi.vcodec = lastCodec; }
            else if (line == "codec_type=audio") { if (vi.acodec.empty()) vi.acodec = lastCodec; }
            else if (startsWith(line, "duration=")) vi.dur = std::atof(line.c_str() + 9);
        } else cur += out[i];
    }
    vi.ok = !vi.vcodec.empty();
    return vi;
}

static std::string ffmpegPrefix() {
#ifndef _WIN32
    return "timeout 900 nice -n 10 ";
#else
    return "";
#endif
}

// Робить із завантаженого файлу відео, яке Telegram точно покаже: H.264 + AAC, mp4, faststart, до ~49 МБ.
// Якщо файл уже підходить — лише швидко переупаковує (без втрати якості).
static bool makeTelegramVideo(const std::string& in, const std::string& out, std::string& finalFile, std::string& err) {
    VideoInfo vi = probeVideo(in);
    long long sz = fileSize(in);
    if (!vi.ok) { err = "завантажений файл не схожий на відео"; return false; }

    const bool codecOk = (vi.vcodec == "h264") &&
                         (vi.acodec.empty() || vi.acodec == "aac" || vi.acodec == "mp3");
    if (codecOk && sz > 0 && sz <= TG_VIDEO_LIMIT) {
        std::string cmd = ffmpegPrefix() + "ffmpeg -y -v error -i \"" + in + "\" -map 0:v:0 -map 0:a:0? -c copy "
                          "-movflags +faststart \"" + out + "\"";
        system(cmd.c_str());
        long long s2 = fileSize(out);
        finalFile = (s2 > 0 && s2 <= TG_VIDEO_LIMIT) ? out : in;
        return true;
    }

    if (!allowTranscode()) {
        // дешевий варіант: відео вже H.264 і влазить у ліміт — міняємо лише звук на AAC (майже без CPU)
        if (vi.vcodec == "h264" && sz > 0 && sz <= TG_VIDEO_LIMIT) {
            std::string cmd = ffmpegPrefix() + "ffmpeg -y -v error -i \"" + in + "\" -map 0:v:0 -map 0:a:0? -c:v copy "
                              "-c:a aac -b:a 128k -ac 2 -movflags +faststart \"" + out + "\"";
            system(cmd.c_str());
            long long s2 = fileSize(out);
            if (s2 > 0 && s2 <= TG_VIDEO_LIMIT) { finalFile = out; return true; }
        }
        err = (sz > TG_VIDEO_LIMIT) ? "відео завелике (понад 49 МБ), а перекодування вимкнене"
                                    : "формат відео не підходить, а перекодування вимкнене";
        return false;
    }

    bool bounded = sz > TG_VIDEO_LIMIT;   // потрібно стиснути за розміром
    int vk = 0;
    for (int attempt = 0; attempt < 3; ++attempt) {
        std::string rate, maxSide = "1280";
        if (bounded) {
            if (vi.dur < 1) { err = "відео завелике, а тривалість невідома — не можу стиснути"; return false; }
            if (vk == 0) vk = (int)((double)TG_VIDEO_TARGET * 8.0 / 1000.0 / vi.dur) - 128;
            else vk = (int)(vk * 0.7);
            if (vk < 150) { err = "відео надто довге, щоб стиснути до 50 МБ"; return false; }
            rate = "-b:v " + std::to_string(vk) + "k -maxrate " + std::to_string((int)(vk * 1.3)) + "k -bufsize " +
                   std::to_string(vk * 2) + "k ";
            maxSide = vk < 900 ? "960" : "1280";
        } else {
            rate = "-crf 23 ";
        }
        std::string vf = "scale='if(gt(iw,ih),min(" + maxSide + ",iw),-2)':'if(gt(iw,ih),-2,min(" + maxSide +
                         ",ih))',scale=trunc(iw/2)*2:trunc(ih/2)*2";
        std::string cmd = ffmpegPrefix() + "ffmpeg -y -v error -i \"" + in + "\" -map 0:v:0 -map 0:a:0? -vf \"" + vf +
                          "\" -threads 1 -c:v libx264 -preset veryfast -pix_fmt yuv420p " + rate +
                          "-c:a aac -b:a 128k -ac 2 -movflags +faststart \"" + out + "\"";
        std::cout << "🎞 Перекодовую відео (спроба " << (attempt + 1) << ")" << std::endl;
        system(cmd.c_str());
        long long s2 = fileSize(out);
        if (s2 > 0 && s2 <= TG_VIDEO_LIMIT) { finalFile = out; return true; }
        if (s2 <= 0) { err = "ffmpeg не зміг обробити відео"; return false; }
        if (!bounded) { bounded = true; vk = 0; }   // CRF-версія завелика — тепер стискаємо за розміром
    }
    err = "не вдалося стиснути відео до 50 МБ";
    return false;
}

// Завантажує один елемент (фото чи відео) і готує його до надсилання
// referer — сторінка-«джерело» для CDN, які без неї віддають 403 (картинки TikTok)
static bool fetchMediaItem(const MediaItem& it, std::vector<std::string>& trash, PreparedMedia& out, std::string& err,
                           const std::string& referer = "") {
    std::string raw = tmpName(it.isVideo ? "mv_" : "mi_") + (it.isVideo ? ".mp4" : ".img");
    trash.push_back(raw);
    const int tmo = it.isVideo ? 240 : 90;
    const long long maxBytes = it.isVideo ? (allowTranscode() ? 100000000LL : TG_VIDEO_LIMIT) : 40000000LL;
    bool got = downloadFileCurl(it.url, raw, tmo, maxBytes, referer);
    if (!got && !referer.empty()) got = downloadFileCurl(it.url, raw, tmo, maxBytes, "");   // раптом Referer лише заважає
    if (!got) {
        err = it.isVideo ? "не вдалося завантажити відео-файл" : "не вдалося завантажити фото";
        return false;
    }
    if (it.isVideo) {
        std::string outFile = tmpName("tv_") + ".mp4";
        trash.push_back(outFile);
        std::string fin;
        if (!makeTelegramVideo(raw, outFile, fin, err)) return false;
        out = PreparedMedia(fin, true);
    } else {
        if (fileSize(raw) < 200) { err = "фото завантажилось порожнім"; return false; }
        out = PreparedMedia(prepareImage(raw, trash), false);
    }
    return true;
}

// Качає всі елементи; повертає, скільки їх було знайдено (у out — скільки вдалося підготувати)
static int downloadItems(const std::vector<MediaItem>& items, std::vector<std::string>& trash,
                         std::vector<PreparedMedia>& out, std::string& err, const std::string& referer = "") {
    size_t n = std::min<size_t>(items.size(), MAX_MEDIA_ITEMS);
    for (size_t i = 0; i < n; ++i) {
        PreparedMedia pm;
        std::string e;
        if (fetchMediaItem(items[i], trash, pm, e, referer)) out.push_back(pm);
        else { std::cerr << "⚠️ Елемент " << (i + 1) << "/" << n << ": " << e << std::endl; err = e; }
    }
    return (int)n;
}

// yt-dlp -> готове відео
static bool tryYtdlpVideo(const std::string& url, const std::string& cookies, bool impersonate,
                          std::vector<std::string>& trash, std::vector<PreparedMedia>& out, std::string& err) {
    std::string raw = tmpName("vid_") + ".mp4";
    trash.push_back(raw);
    trash.push_back(raw + ".part");
    bool got = downloadVideo(url, raw, cookies, err, impersonate);
    if (!got && impersonate && contains(err, "mpersonat")) {   // curl_cffi не встановлено
        remove(raw.c_str());
        got = downloadVideo(url, raw, cookies, err, false);
    }
    if (!got && !cookies.empty()) {                            // застарілі cookies інколи ламають усе — пробуємо без них
        remove(raw.c_str());
        got = downloadVideo(url, raw, "", err, false);
    }
    if (!got) return false;
    std::string outFile = tmpName("tv_") + ".mp4";
    trash.push_back(outFile);
    std::string fin, e2;
    if (!makeTelegramVideo(raw, outFile, fin, e2)) { err = e2; return false; }
    out.push_back(PreparedMedia(fin, true));
    return true;
}

// ---------- Збір медіа з посилання ----------
// Повертає, скільки файлів було знайдено (out — те, що вдалося підготувати)
static int gatherTikTok(const std::string& url, std::vector<std::string>& trash,
                        std::vector<PreparedMedia>& out, std::string& err) {
    const bool photoLink = contains(url, "/photo/");
    // 1) tikwm — легкий варіант (лише curl, майже без пам'яті): фото-пости і відео без вотермарки
    std::string resp;
    if (tikwmQuery(url, resp)) {
        std::vector<std::string> imgs = extractTikwmImages(resp);
        if (!imgs.empty()) {
            std::vector<MediaItem> items;
            for (size_t i = 0; i < imgs.size(); ++i) items.push_back(MediaItem(imgs[i], false));
            return downloadItems(items, trash, out, err, "https://www.tiktok.com/");   // CDN TikTok без Referer інколи дає 403
        }
        // відео: спершу звичайне (менше), потім HD
        const char* const keys[2] = { "play", "hdplay" };
        for (int k = 0; k < 2; ++k) {
            std::string u = tikwmField(resp, keys[k]);
            if (!safeMediaUrl(u)) continue;
            std::vector<MediaItem> items(1, MediaItem(u, true));
            std::string e;
            if (downloadItems(items, trash, out, e) > 0 && !out.empty()) return 1;
            err += "\ntikwm: " + e;
        }
        if (err.empty()) err = "tikwm: нічого не знайдено";
    } else {
        err += "\ntikwm: " + (trim(resp).empty() ? std::string("немає відповіді (мережа або блокування)") : shortText(resp, 150));
    }
    // 2) запасний варіант — важкий yt-dlp (Python), лише якщо tikwm не впорався
    std::cout << "↪️ tikwm не впорався з TikTok, пробую yt-dlp" << std::endl;
    (void)photoLink;
    if (tryYtdlpVideo(url, "", true, trash, out, err)) return 1;
    return 0;
}

static int gatherInstagram(const std::string& url, const std::string& cookies, std::vector<std::string>& trash,
                           std::vector<PreparedMedia>& out, std::string& err) {
    const bool reel = contains(url, "/reel/") || contains(url, "/reels/") || contains(url, "/tv/");
    // Reels / IGTV — майже завжди одне відео: yt-dlp
    if (reel && tryYtdlpVideo(url, cookies, false, trash, out, err)) return 1;

    // Пост (фото, відео або карусель із фото та відео разом): gallery-dl віддає всі елементи
    std::vector<MediaItem> items;
    std::string gErr;
    std::cout << "🖼 Дивлюсь вміст поста Instagram через gallery-dl" << std::endl;
    fetchInstagramItems(url, cookies, items, gErr);
    if (items.empty() && !reel) {
        std::string e2;
        if (tryYtdlpVideo(url, cookies, false, trash, out, e2)) return 1;   // пост з одним відео
        if (!contains(e2, "no video")) err = e2;   // для фото-постів ця помилка нічого не означає
    }
    if (items.empty()) fetchInstagramEmbed(url, items);                      // без cookies: хоча б перший елемент
    if (items.empty()) {
        if (!gErr.empty()) err = gErr;             // показуємо причину від gallery-dl
        return 0;
    }
    return downloadItems(items, trash, out, err);
}

// ---------- Надсилання в Telegram ----------
// Остання відповідь Telegram на завантаження: потрібна, щоб відрізнити «Telegram точно відмовив»
// від «відповіді нема (таймаут), але файл міг дійти» — інакше надсилаємо дубль.
static std::string& lastTgRes() { static std::string r; return r; }
static bool tgDefinitelyFailed(const std::string& res) { return contains(res, "\"ok\":false"); }

// Режим «усе файлом»: SEND_AS_FILE = "1" (усе файлом) або "ig" (лише Instagram)
static std::string g_asFileMode;   // "", "1" або "ig"
static bool g_asFile = false;      // для поточного посилання

// Правильне ім'я файлу для завантаження (без нього файл прийде як mi_123.img)
static std::string uploadName(const std::string& file, size_t idx) {
    std::string n = "media_" + std::to_string(idx + 1);
    if (file.size() >= 4 && file.compare(file.size() - 4, 4, ".mp4") == 0) return n + ".mp4";
    std::string k = sniffKind(file);
    return n + "." + (k == "other" ? "jpg" : k);
}

static bool tgUpload(const std::string& token, const std::string& method, const std::string& form,
                     int maxTimeSec, std::string& res) {
    std::string resFile = tmpName("res_");
    std::string cmd = "curl -s --max-time " + std::to_string(maxTimeSec) + " -X POST \"https://api.telegram.org/bot" +
                      token + "/" + method + "\" " + form + " > \"" + resFile + "\"";
    system(cmd.c_str());
    res = readTextFile(resFile);
    remove(resFile.c_str());
    lastTgRes() = res;
    return contains(res, "\"ok\":true");
}

static bool sendVideo(const std::string& token, long long chatId, const std::string& file, const std::string& caption) {
    std::string capFile = tmpName("cap_");
    writeTextFile(capFile, caption);
    std::string res;
    bool ok = tgUpload(token, "sendVideo",
                       "-F \"chat_id=" + std::to_string(chatId) + "\" -F \"supports_streaming=true\" -F \"video=@" + file +
                       ";filename=" + uploadName(file, 0) + "\" -F \"caption=<" + capFile + "\"", 300, res);
    remove(capFile.c_str());
    if (!ok) std::cerr << "⚠️ Не вдалося надіслати відео: " << res << std::endl;
    return ok;
}

static bool sendPhoto(const std::string& token, long long chatId, const std::string& file, const std::string& caption) {
    std::string capFile = tmpName("cap_");
    writeTextFile(capFile, caption);
    std::string res;
    bool ok = tgUpload(token, "sendPhoto",
                       "-F \"chat_id=" + std::to_string(chatId) + "\" -F \"photo=@" + file +
                       ";filename=" + uploadName(file, 0) + "\" -F \"caption=<" + capFile + "\"", 120, res);
    remove(capFile.c_str());
    if (!ok) std::cerr << "⚠️ Не вдалося надіслати фото: " << res << std::endl;
    return ok;
}

// Запасний варіант, якщо Telegram не прийняв фото/відео як медіа (дивні розміри, формат): надсилаємо файлом
static bool sendDocumentFile(const std::string& token, long long chatId, const std::string& file, const std::string& caption) {
    std::string capFile = tmpName("cap_");
    writeTextFile(capFile, caption);
    std::string res;
    bool ok = tgUpload(token, "sendDocument",
                       "-F \"chat_id=" + std::to_string(chatId) + "\" -F \"document=@" + file + ";filename=" +
                       uploadName(file, 0) + "\" -F \"caption=<" + capFile + "\"", 300, res);
    remove(capFile.c_str());
    if (!ok) std::cerr << "⚠️ Не вдалося надіслати файл: " << res << std::endl;
    return ok;
}

static std::string jsonEscape(const std::string& s) {
    std::string r;
    for (size_t i = 0; i < s.size(); ++i) {
        unsigned char c = (unsigned char)s[i];
        if (c == '"') r += "\\\"";
        else if (c == '\\') r += "\\\\";
        else if (c == '\n') r += "\\n";
        else if (c == '\r') {}
        else if (c == '\t') r += "\\t";
        else if (c < 0x20) r += ' ';
        else r += (char)c;
    }
    return r;
}

// Альбом із 2–10 елементів (фото і відео можна змішувати) одним повідомленням
static bool sendMediaGroup(const std::string& token, long long chatId,
                           const std::vector<PreparedMedia>& items, const std::string& caption) {
    std::string mediaFile = tmpName("media_");
    std::string media = "[";
    for (size_t i = 0; i < items.size(); ++i) {
        if (i) media += ",";
        media += std::string("{\"type\":\"") + (g_asFile ? "document" : (items[i].isVideo ? "video" : "photo")) +
                 "\",\"media\":\"attach://p" + std::to_string(i) + "\"";
        if (items[i].isVideo && !g_asFile) media += ",\"supports_streaming\":true";
        if (i == 0 && !caption.empty()) media += ",\"caption\":\"" + jsonEscape(caption) + "\"";
        media += "}";
    }
    media += "]";
    writeTextFile(mediaFile, media);

    std::string form = "-F \"chat_id=" + std::to_string(chatId) + "\" -F \"media=<" + mediaFile + "\"";
    for (size_t i = 0; i < items.size(); ++i)
        form += " -F \"p" + std::to_string(i) + "=@" + items[i].file + ";filename=" + uploadName(items[i].file, i) + "\"";
    std::string res;
    bool ok = tgUpload(token, "sendMediaGroup", form, 120 + 60 * (int)items.size(), res);
    remove(mediaFile.c_str());
    if (!ok) std::cerr << "⚠️ Не вдалося надіслати альбом: " << res << std::endl;
    return ok;
}

static bool sendOneMedia(const std::string& token, long long chatId, const PreparedMedia& m, const std::string& cap) {
    bool ok = g_asFile ? sendDocumentFile(token, chatId, m.file, cap)
                       : (m.isVideo ? sendVideo(token, chatId, m.file, cap) : sendPhoto(token, chatId, m.file, cap));
    if (!ok) {
        if (tgDefinitelyFailed(lastTgRes())) {
            if (g_asFile) return false;                          // документом уже пробували — дубль не шлемо
            // Telegram справді відмовив — шлемо файлом
            ok = sendDocumentFile(token, chatId, m.file, cap);   // Telegram справді відмовив — шлемо файлом
        } else {
            // таймаут/порожня відповідь: файл, скоріш за все, уже дійшов — повторно НЕ шлемо
            std::cerr << "⚠️ Відповіді від Telegram немає, не дублюю відправку" << std::endl;
            ok = true;
        }
    }
    return ok;
}

// Надсилає все: 1 файл — окремо, більше — альбомами по 10 (фото і відео разом). Повертає кількість надісланих.
// sentVideos / sentPhotos (необов'язково) — скільки відео й фото реально надіслано (для статистики бота)
static int sendPreparedMedia(const std::string& token, long long chatId,
                             const std::vector<PreparedMedia>& v, const std::string& caption,
                             int* sentVideos = nullptr, int* sentPhotos = nullptr) {
    int sent = 0;
    bool first = true;
    for (size_t i = 0; i < v.size(); ) {
        size_t n = std::min<size_t>(10, v.size() - i);
        std::vector<PreparedMedia> chunk;
        for (size_t k = 0; k < n; ++k) chunk.push_back(v[i + k]);
        std::string cap = first ? caption : "";
        bool delivered[10] = { false, false, false, false, false, false, false, false, false, false };
        if (n == 1) {
            if (sendOneMedia(token, chatId, chunk[0], cap)) { ++sent; delivered[0] = true; }
        } else if (sendMediaGroup(token, chatId, chunk, cap)) {
            sent += (int)n;
            for (size_t k = 0; k < n; ++k) delivered[k] = true;
        } else if (!tgDefinitelyFailed(lastTgRes())) {
            std::cerr << "⚠️ Відповіді від Telegram на альбом немає, не дублюю відправку" << std::endl;
            sent += (int)n;
            for (size_t k = 0; k < n; ++k) delivered[k] = true;
        } else {
            for (size_t k = 0; k < n; ++k)
                if (sendOneMedia(token, chatId, chunk[k], k == 0 ? cap : "")) { ++sent; delivered[k] = true; }
        }
        for (size_t k = 0; k < n; ++k) {
            if (!delivered[k]) continue;
            if (chunk[k].isVideo) { if (sentVideos) ++*sentVideos; }
            else if (sentPhotos) ++*sentPhotos;
        }
        first = false;
        i += n;
    }
    return sent;
}

// ======================= Відкладене видалення повідомлень =======================
struct PendingDelete { time_t due; long long chatId, msgId; };

static std::vector<PendingDelete>& pendingDeletes() {
    static std::vector<PendingDelete> v;
    return v;
}

static void scheduleDelete(long long chatId, long long msgId, int afterSec) {
    PendingDelete d;
    d.due = time(nullptr) + afterSec;
    d.chatId = chatId;
    d.msgId = msgId;
    pendingDeletes().push_back(d);
}

// Видаляє повідомлення, час яких настав
static void runPendingDeletes(const std::string& token) {
    std::vector<PendingDelete>& v = pendingDeletes();
    time_t now = time(nullptr);
    for (size_t i = 0; i < v.size(); ) {
        if (v[i].due <= now) {
            execCurl("https://api.telegram.org/bot" + token + "/deleteMessage?chat_id=" +
                     std::to_string(v[i].chatId) + "&message_id=" + std::to_string(v[i].msgId), 10);
            v.erase(v.begin() + i);
        } else ++i;
    }
}

// (чат|повне посилання) -> коли востаннє оброблялось. Те саме посилання в тому ж чаті
// протягом DEDUP_SEC секунд ігноруємо (це той самий пост, а не нове прохання).
static std::map<std::string, time_t>& recentLinks() { static std::map<std::string, time_t> m; return m; }
static const int DEDUP_SEC = 180;

// Один і той самий пост може мати різні посилання (/reel/ABC, /p/ABC, /reels/ABC, share-посилання, www/без www).
// Тому порівнюємо за ідентифікатором поста, а не за текстом посилання.
static std::string mediaPostId(const std::string& link, const std::string& source) {
    if (source == "Instagram") {
        std::string c = igShortcode(link);
        if (!c.empty()) return "ig:" + c;
    } else {
        const char* const marks[] = { "/video/", "/photo/" };
        for (int i = 0; i < 2; ++i) {
            size_t p = link.find(marks[i]);
            if (p == std::string::npos) continue;
            p += std::strlen(marks[i]);
            size_t e = p;
            while (e < link.size() && std::isdigit((unsigned char)link[e])) ++e;
            if (e > p) return "tt:" + link.substr(p, e - p);
        }
    }
    return link;
}

static void processVideoLink(const std::string& token, long long chatId, long long msgId,
                             const std::string& url, const std::string& source, const std::string& who,
                             const std::string& cookies, bool deleteOriginal) {
    // короткі посилання (vm.tiktok.com, instagram.com/share/...) -> повні
    const std::string link = resolveUrl(url, source);

    // --- антидубль ---
    const std::string dedupKey = std::to_string(chatId) + "|" + mediaPostId(link, source);
    {
        time_t nowT = time(nullptr);
        std::map<std::string, time_t>& rl = recentLinks();
        for (std::map<std::string, time_t>::iterator it = rl.begin(); it != rl.end(); ) {
            if (it->second < nowT - DEDUP_SEC) rl.erase(it++); else ++it;
        }
        if (rl.count(dedupKey)) {
            std::cout << "♻️ Дубль посилання, пропускаю: " << link << std::endl;
            return;
        }
        rl[dedupKey] = nowT;
    }

    // показуємо в чаті "надсилає…"
    g_asFile = (g_asFileMode == "1") || (g_asFileMode == "ig" && source == "Instagram");
    execCurl("https://api.telegram.org/bot" + token + "/sendChatAction?chat_id=" +
             std::to_string(chatId) + "&action=" + (g_asFile ? "upload_document" : "upload_video"), 10);
    std::cout << "🎬 Качаю " << source << ": " << link << (link != url ? "  (розгорнуто з " + url + ")" : "") << std::endl;

    std::vector<std::string> trash;          // усі тимчасові файли — приберемо в кінці
    std::vector<PreparedMedia> media;
    std::string err;
    int expected = (source == "TikTok") ? gatherTikTok(link, trash, media, err)
                                        : gatherInstagram(link, cookies, trash, media, err);

    if (media.empty()) {
        std::string msg = "⚠️ Не вдалося завантажити відео чи фото з " + source + ".";
        if (!trim(err).empty()) msg += "\nПричина: " + shortText(trim(err), 300);
        if (source == "Instagram" && cookies.empty())
            msg += "\nПідказка: Instagram часто вимагає вхід — додай cookies.txt і змінну IG_COOKIES.";
        else if (source == "Instagram")
            msg += "\nПідказка: можливо, застарів cookies.txt (IG_COOKIES) або пост приватний.";
        // Повідомлення з помилкою прибираємо самі, а повідомлення з посиланням користувача НЕ чіпаємо
        long long errMsgId = 0;
        if (sendMessageGetId(token, chatId, msg, errMsgId) && errMsgId != 0)
            scheduleDelete(chatId, errMsgId, DELETE_ERROR_AFTER_SEC);
        botStatBump(g_dataDir, chatId, "fails", 1);
        recentLinks().erase(dedupKey);   // не вийшло — дозволяємо спробувати ще раз
    } else {
        int photos = 0, videos = 0;
        for (size_t i = 0; i < media.size(); ++i) { if (media[i].isVideo) ++videos; else ++photos; }

        std::string cap = std::string(videos > 0 && photos == 0 ? "🎬 " : "🖼 ") + source + (who.empty() ? "" : " • від " + who);
        if (media.size() > 1) {
            cap += " (";
            if (photos) cap += std::to_string(photos) + " фото";
            if (photos && videos) cap += " + ";
            if (videos) cap += std::to_string(videos) + " відео";
            cap += ")";
        }
        if (expected > (int)media.size())
            cap += "\n⚠️ Завантажилось " + std::to_string(media.size()) + " з " + std::to_string(expected);

        int sentVideos = 0, sentPhotos = 0;
        int sent = sendPreparedMedia(token, chatId, media, cap, &sentVideos, &sentPhotos);
        if (sent > 0) {   // статистика бота: скільки відео/фото скинув і з скількох посилань
            botStatBump(g_dataDir, chatId, "videos", sentVideos);
            botStatBump(g_dataDir, chatId, "photos", sentPhotos);
            botStatBump(g_dataDir, chatId, "links", 1);
        }
        if (sent == 0) {
            long long errMsgId = 0;   // посилання лишається, повідомлення про помилку видалимо
            if (sendMessageGetId(token, chatId, "⚠️ Файли завантажено, але Telegram їх не прийняв.", errMsgId) && errMsgId != 0)
                scheduleDelete(chatId, errMsgId, DELETE_ERROR_AFTER_SEC);
            recentLinks().erase(dedupKey);
        } else if (photos == 0 && deleteOriginal && msgId != 0) {
            // ТІЛЬКИ ВІДЕО: повідомлення з посиланням видалиться через DELETE_LINK_AFTER_SEC секунд.
            // Якщо є хоч одне фото — посилання НЕ видаляємо.
            scheduleDelete(chatId, msgId, DELETE_LINK_AFTER_SEC);
        }
    }
    for (size_t i = 0; i < trash.size(); ++i) remove(trash[i].c_str());
}

// ======================= Вибір дати дедлайну кнопками =======================
// «увести дедлайн <текст>» -> кнопки: місяць -> число -> година -> хвилини -> «Готово».
// Кожен крок замінює попередній (те саме повідомлення редагується), стрілки ◀ ▶ гортають сторінки.
struct Btn {
    std::string text, data;
    Btn() {}
    Btn(const std::string& t, const std::string& d) : text(t), data(d) {}
};
typedef std::vector<Btn> BtnRow;

static std::string kbJson(const std::vector<BtnRow>& rows) {
    std::string s = "{\"inline_keyboard\":[";
    for (size_t i = 0; i < rows.size(); ++i) {
        if (i) s += ",";
        s += "[";
        for (size_t j = 0; j < rows[i].size(); ++j) {
            if (j) s += ",";
            s += "{\"text\":\"" + jsonEscape(rows[i][j].text) + "\",\"callback_data\":\"" +
                 jsonEscape(rows[i][j].data) + "\"}";
        }
        s += "]";
    }
    s += "]}";
    return s;
}

// Надсилає повідомлення з кнопками, повертає message_id (0 — помилка)
static long long tgSendKb(const std::string& token, long long chatId, const std::string& text, const std::string& kb) {
    std::string msgFile = tmpName("msg_"), kbFile = tmpName("kb_"), resFile = tmpName("res_");
    writeTextFile(msgFile, text);
    writeTextFile(kbFile, kb);
    std::string cmd = "curl -s --max-time 20 -X POST \"https://api.telegram.org/bot" + token +
                      "/sendMessage\" -F \"chat_id=" + std::to_string(chatId) +
                      "\" -F \"text=<" + msgFile + "\" -F \"reply_markup=<" + kbFile + "\" > " + resFile;
    system(cmd.c_str());
    std::string res = readTextFile(resFile);
    remove(msgFile.c_str());
    remove(kbFile.c_str());
    remove(resFile.c_str());
    if (!contains(res, "\"ok\":true")) {
        std::cerr << "⚠️ Не вдалося надіслати кнопки: " << res << std::endl;
        return 0;
    }
    size_t p = findKey(res, "message_id");
    return p == std::string::npos ? 0 : std::strtoll(res.c_str() + p, nullptr, 10);
}

// Редагує текст і кнопки повідомлення
static bool tgEditKb(const std::string& token, long long chatId, long long msgId,
                     const std::string& text, const std::string& kb) {
    std::string msgFile = tmpName("msg_"), kbFile = tmpName("kb_"), resFile = tmpName("res_");
    writeTextFile(msgFile, text);
    writeTextFile(kbFile, kb);
    std::string cmd = "curl -s --max-time 20 -X POST \"https://api.telegram.org/bot" + token +
                      "/editMessageText\" -F \"chat_id=" + std::to_string(chatId) +
                      "\" -F \"message_id=" + std::to_string(msgId) +
                      "\" -F \"text=<" + msgFile + "\" -F \"reply_markup=<" + kbFile + "\" > " + resFile;
    system(cmd.c_str());
    std::string res = readTextFile(resFile);
    remove(msgFile.c_str());
    remove(kbFile.c_str());
    remove(resFile.c_str());
    bool ok = contains(res, "\"ok\":true");
    if (!ok && !contains(res, "not modified")) std::cerr << "⚠️ Не вдалося змінити повідомлення: " << res << std::endl;
    return ok;
}

// Відповідь на натискання кнопки (прибирає «годинник»); text — необов'язкове спливаюче повідомлення
static void tgAnswerCb(const std::string& token, const std::string& cbId, const std::string& text) {
    if (cbId.empty()) return;
    for (size_t i = 0; i < cbId.size(); ++i)
        if (!std::isdigit((unsigned char)cbId[i])) return;   // id йде в командний рядок — лише цифри
    std::string txtFile = tmpName("cb_");
    std::string cmd = "curl -s --max-time 10 -X POST \"https://api.telegram.org/bot" + token +
                      "/answerCallbackQuery\" -F \"callback_query_id=" + cbId + "\"";
    if (!text.empty()) {
        writeTextFile(txtFile, text);
        cmd += " -F \"text=<" + txtFile + "\"";
    }
    cmd += " > " + std::string(
#ifdef _WIN32
        "NUL"
#else
        "/dev/null"
#endif
    );
    system(cmd.c_str());
    remove(txtFile.c_str());
}

struct DlPick {
    long long owner;          // хто почав вибір (тільки він може тиснути кнопки)
    std::string text;         // текст дедлайну
    int y, m, d, h;
    time_t created;
    DlPick() : owner(0), y(0), m(0), d(0), h(0), created(0) {}
};
typedef std::pair<long long, long long> ChatMsg;

static std::map<ChatMsg, DlPick>& dlPicks() { static std::map<ChatMsg, DlPick> m; return m; }
// (чат, користувач) -> коли написав «увести дедлайн» без тексту
static std::map<ChatMsg, time_t>& dlAwaiting() { static std::map<ChatMsg, time_t> m; return m; }

static const char* const MONTH_FULL[12] = {"Січень", "Лютий", "Березень", "Квітень", "Травень", "Червень",
                                           "Липень", "Серпень", "Вересень", "Жовтень", "Листопад", "Грудень"};
static const char* const MONTH_SHORT[12] = {"Січ", "Лют", "Бер", "Кві", "Тра", "Чер",
                                            "Лип", "Сер", "Вер", "Жов", "Лис", "Гру"};

static int daysInMonth(int y, int m) {
    static const int dm[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return dm[m - 1];
}

static std::string pad2(int v) {
    char b[16];
    snprintf(b, sizeof(b), "%02d", v);
    return b;
}

static BtnRow navRow(const std::string& kind, int page, int pages) {
    BtnRow r;
    r.push_back(page > 0 ? Btn("◀️", "dl|" + kind + "|" + std::to_string(page - 1)) : Btn("·", "dl|noop|0"));
    r.push_back(Btn(std::to_string(page + 1) + "/" + std::to_string(pages), "dl|noop|0"));
    r.push_back(page + 1 < pages ? Btn("▶️", "dl|" + kind + "|" + std::to_string(page + 1)) : Btn("·", "dl|noop|0"));
    return r;
}

static BtnRow backCancelRow(const std::string& backLabel, const std::string& backStep) {
    BtnRow r;
    if (!backStep.empty()) r.push_back(Btn(backLabel, "dl|bk|" + backStep));
    r.push_back(Btn("✖️ Скасувати", "dl|x|0"));
    return r;
}

// Будує текст і клавіатуру потрібного кроку: month | day | hour | min
static void dlRender(const DlPick& st, const std::string& step, int page, std::string& text, std::string& kbOut) {
    std::vector<BtnRow> rows;
    time_t now = time(nullptr);
    tm lt = *localtime(&now);
    const int curY = lt.tm_year + 1900, curM = lt.tm_mon + 1, curD = lt.tm_mday;
    const std::string head = "📝 Дедлайн: " + st.text + "\n\n";
    const std::string dateTxt = pad2(st.d) + "." + pad2(st.m) + "." + std::to_string(st.y);

    if (step == "month") {
        text = head + "📅 Обери місяць:";
        const int per = 6, pages = 2;
        if (page < 0) page = 0;
        if (page >= pages) page = pages - 1;
        BtnRow row;
        for (int i = page * per; i < (page + 1) * per; ++i) {
            int mm = (curM - 1 + i) % 12 + 1, yy = curY + (curM - 1 + i) / 12;
            std::string label = MONTH_SHORT[mm - 1];
            if (yy != curY) label += " " + std::to_string(yy);
            row.push_back(Btn(label, "dl|m|" + std::to_string(i)));
            if (row.size() == 3) { rows.push_back(row); row.clear(); }
        }
        if (!row.empty()) rows.push_back(row);
        rows.push_back(navRow("mp", page, pages));
        rows.push_back(backCancelRow("", ""));
    } else if (step == "day") {
        text = head + "📅 " + MONTH_FULL[st.m - 1] + " " + std::to_string(st.y) + "\nОбери число:";
        const int first = (st.y == curY && st.m == curM) ? curD : 1;
        const int last = daysInMonth(st.y, st.m);
        const int cnt = last - first + 1, per = 14;
        const int pages = (cnt + per - 1) / per;
        if (page < 0) page = 0;
        if (page >= pages) page = pages - 1;
        BtnRow row;
        for (int k = page * per; k < std::min(cnt, (page + 1) * per); ++k) {
            int d = first + k;
            row.push_back(Btn(std::to_string(d), "dl|d|" + std::to_string(d)));
            if (row.size() == 7) { rows.push_back(row); row.clear(); }
        }
        if (!row.empty()) rows.push_back(row);
        if (pages > 1) rows.push_back(navRow("dp", page, pages));
        rows.push_back(backCancelRow("⬅️ Місяць", "month"));
    } else if (step == "hour") {
        text = head + "📅 " + dateTxt + "\n🕐 Обери годину:";
        const int per = 12, pages = 2;
        if (page < 0) page = 0;
        if (page >= pages) page = pages - 1;
        BtnRow row;
        for (int h = page * per; h < (page + 1) * per; ++h) {
            row.push_back(Btn(pad2(h), "dl|h|" + std::to_string(h)));
            if (row.size() == 6) { rows.push_back(row); row.clear(); }
        }
        if (!row.empty()) rows.push_back(row);
        rows.push_back(navRow("hp", page, pages));
        rows.push_back(BtnRow(1, Btn("⏭ Без часу (до 23:59)", "dl|nt|0")));
        rows.push_back(backCancelRow("⬅️ Число", "day"));
    } else { // min
        text = head + "📅 " + dateTxt + "\n🕐 " + pad2(st.h) + ":__ — обери хвилини:";
        BtnRow row;
        const int mins[4] = {0, 15, 30, 45};
        for (int i = 0; i < 4; ++i)
            row.push_back(Btn(pad2(st.h) + ":" + pad2(mins[i]), "dl|mi|" + std::to_string(mins[i])));
        rows.push_back(row);
        rows.push_back(backCancelRow("⬅️ Година", "hour"));
    }
    kbOut = kbJson(rows);
}

static void startDeadlinePicker(const std::string& token, long long chatId, long long userId, const std::string& text) {
    time_t now = time(nullptr);
    for (std::map<ChatMsg, DlPick>::iterator it = dlPicks().begin(); it != dlPicks().end(); ) {
        if (it->second.created < now - 86400) it = dlPicks().erase(it);
        else ++it;
    }
    DlPick st;
    st.owner = userId;
    st.text = text;
    st.created = now;
    std::string t, kb;
    dlRender(st, "month", 0, t, kb);
    long long id = tgSendKb(token, chatId, t, kb);
    if (id == 0) {
        sendMessage(token, chatId, "⚠️ Не вдалося показати кнопки. Спробуй дописати дату в тексті: 05.11 18:00");
        return;
    }
    dlPicks()[ChatMsg(chatId, id)] = st;
}

// Якщо дата вже є в тексті — зберігаємо одразу, інакше показуємо кнопки вибору
static void addDeadlineOrPick(const std::string& token, const std::string& dataDir, long long chatId,
                              long long userId, const std::string& body) {
    time_t tmp;
    if (parseDeadlineDate(body, tmp)) {
        const std::string dlPath = deadlinesPath(dataDir, chatId);
        std::vector<std::string> v = loadDeadlines(dlPath);
        v.push_back(body);
        saveDeadlines(dlPath, v);
        sendMessage(token, chatId, "✅ Дедлайн записано під номером " + std::to_string(v.size()) + ":\n" + body +
                                   "\n" + formatRemaining((long long)difftime(tmp, time(nullptr))));
    } else {
        startDeadlinePicker(token, chatId, userId, body);
    }
}

// Розбирає номери з слова: "3", "1,2,3", "2-4" -> множина
static void parseNumberList(const std::string& w, std::set<int>& out) {
    size_t i = 0;
    while (i < w.size()) {
        if (!std::isdigit((unsigned char)w[i])) { ++i; continue; }
        long a = 0;
        while (i < w.size() && std::isdigit((unsigned char)w[i])) { a = a * 10 + (w[i] - '0'); if (a > 100000) a = 100000; ++i; }
        long b = a;
        if (i + 1 < w.size() && w[i] == '-' && std::isdigit((unsigned char)w[i + 1])) {
            ++i;
            b = 0;
            while (i < w.size() && std::isdigit((unsigned char)w[i])) { b = b * 10 + (w[i] - '0'); if (b > 100000) b = 100000; ++i; }
        }
        if (b < a) std::swap(a, b);
        if (b - a > 1000) b = a + 1000;
        for (long x = a; x <= b; ++x) out.insert((int)x);
    }
}

// ================= Промокоди =================
// promos.txt: код|см|до_якого_часу (0 — безстроково); promo_used.txt: код|чат|користувач
struct Promo { std::string code; int cm; long long until; };
struct PromoDraft { std::string code; int cm; };
static std::map<ChatMsg, PromoDraft>& promoDrafts() { static std::map<ChatMsg, PromoDraft> m; return m; }

static std::vector<Promo> loadPromos(const std::string& dataDir) {
    std::vector<Promo> v;
    std::ifstream f(dataPath(dataDir, "promos.txt").c_str());
    std::string line;
    while (std::getline(f, line)) {
        std::vector<std::string> p = splitBar(trim(line), 3);
        if (p.size() < 3) continue;
        Promo x; x.code = p[0]; x.cm = std::atoi(p[1].c_str()); x.until = std::strtoll(p[2].c_str(), nullptr, 10);
        v.push_back(x);
    }
    return v;
}

static bool savePromos(const std::string& dataDir, const std::vector<Promo>& v) {
    std::ofstream f(dataPath(dataDir, "promos.txt").c_str(), std::ios::trunc);
    for (size_t i = 0; i < v.size(); ++i) f << v[i].code << "|" << v[i].cm << "|" << v[i].until << "\n";
    f.flush();
    return f.good();
}

static std::string promoLeft(long long until) {
    if (until == 0) return "безстроково";
    long long s = until - (long long)std::time(nullptr);
    if (s <= 0) return "вже не діє";
    long long d = s / 86400, h = s % 86400 / 3600, m = (s % 3600 + 59) / 60;
    if (m == 60) { m = 0; ++h; }
    if (h == 24) { h = 0; ++d; }
    std::string r;
    if (d) r += std::to_string(d) + " дн ";
    if (h) r += std::to_string(h) + " год ";
    if (m && !d) r += std::to_string(m) + " хв";
    return trim(r);
}

static std::string promoCopyKb(const std::string& code) {
    return "{\"inline_keyboard\":[[{\"text\":\"📋 Скопіювати промокод\",\"copy_text\":{\"text\":\"" +
           jsonEscape(code) + "\"}}]]}";
}

// Власник обирає термін дії кнопками
static void promoAskTerm(const std::string& token, long long chatId, const std::string& code, int cm) {
    std::vector<BtnRow> rows;
    BtnRow a; a.push_back(Btn("1 год", "pr|3600")); a.push_back(Btn("6 год", "pr|21600")); a.push_back(Btn("1 день", "pr|86400"));
    BtnRow c; c.push_back(Btn("3 дні", "pr|259200")); c.push_back(Btn("7 днів", "pr|604800")); c.push_back(Btn("30 днів", "pr|2592000"));
    BtnRow d; d.push_back(Btn("♾ Безстроково", "pr|0")); d.push_back(Btn("✖️ Скасувати", "pr|x"));
    rows.push_back(a); rows.push_back(c); rows.push_back(d);
    long long id = tgSendKb(token, chatId,
        "🎁 НОВИЙ ПРОМОКОД\n━━━━━━━━━━━━\n🔑 Код: " + code + "\n📏 Приз: +" + std::to_string(cm) +
        " см\n━━━━━━━━━━━━\n⏳ Скільки він буде дійсний?", kbJson(rows));
    if (id) { PromoDraft dr; dr.code = code; dr.cm = cm; promoDrafts()[ChatMsg(chatId, id)] = dr; }
}

static void handlePromoCallback(const std::string& token, const std::string& dataDir,
                                const std::string& chunk, size_t cbPos) {
    const std::string idPat = "\"callback_query\":{\"id\":\"";
    std::string cbId = readJsonString(chunk, cbPos + idPat.size() - 1);
    Member from;
    if (!parseUserAt(chunk, cbPos, from) || !isOwnerUsername(from.username)) {
        tgAnswerCb(token, cbId, "⛔ Це кнопки власника бота"); return;
    }
    const std::string chatPat = "\"chat\":{\"id\":";
    size_t cp = chunk.find(chatPat, cbPos);
    size_t mp = findKey(chunk, "message_id", cbPos);
    size_t dp = chunk.rfind("\"data\":\"");
    if (cp == std::string::npos || mp == std::string::npos || dp == std::string::npos) return;
    long long chatId = std::strtoll(chunk.c_str() + cp + chatPat.size(), nullptr, 10);
    long long msgId = std::strtoll(chunk.c_str() + mp, nullptr, 10);
    std::string data = readJsonString(chunk, dp + 7);
    std::map<ChatMsg, PromoDraft>::iterator it = promoDrafts().find(ChatMsg(chatId, msgId));
    if (it == promoDrafts().end()) { tgAnswerCb(token, cbId, "⌛ Меню застаріло, створи код ще раз"); return; }
    const std::string emptyKb = kbJson(std::vector<BtnRow>());
    PromoDraft dr = it->second;
    if (data == "pr|x") {
        promoDrafts().erase(it);
        tgEditKb(token, chatId, msgId, "✖️ Створення промокоду скасовано.", emptyKb);
        tgAnswerCb(token, cbId, ""); return;
    }
    long long secs = std::strtoll(data.c_str() + 3, nullptr, 10);
    std::vector<Promo> v = loadPromos(dataDir);
    for (size_t i = v.size(); i-- > 0; ) if (v[i].code == dr.code) v.erase(v.begin() + i);
    Promo p; p.code = dr.code; p.cm = dr.cm;
    p.until = secs == 0 ? 0 : (long long)std::time(nullptr) + secs;
    v.push_back(p);
    if (!savePromos(dataDir, v)) { tgAnswerCb(token, cbId, "❌ Не вдалося зберегти"); return; }
    promoDrafts().erase(it);
    tgEditKb(token, chatId, msgId,
        "✅ ПРОМОКОД АКТИВНИЙ\n━━━━━━━━━━━━\n🔑 " + p.code + "\n📏 +" + std::to_string(p.cm) +
        " см\n⏳ " + promoLeft(p.until) + "\n━━━━━━━━━━━━\n💬 Щоб забрати приз, треба просто написати код у груповому чаті.",
        promoCopyKb(p.code));
    tgAnswerCb(token, cbId, "Готово 🎉");
}

// Повертає true, якщо повідомлення було про промокод і вже оброблене
static bool handlePromoMessage(const std::string& token, const std::string& dataDir, long long chatId,
                               const ParsedMsg& pm, const Member& sender,
                               const std::string& pencilPath, const std::string& membersPath) {
    const std::vector<std::string>& w = pm.low;
    const bool owner = isOwnerUsername(sender.username);
    size_t a = 0;   // де починаються аргументи
    bool cmd = false;
    if (w[0] == "промо" || w[0] == "промокод" || w[0] == "promo") { cmd = true; a = 1; }
    else if (w.size() > 1 && (w[0] == "додати" || w[0] == "add") &&
             (w[1] == "промо" || w[1] == "промокод" || w[1] == "promo")) {
        cmd = true; a = 2;
        if (!owner) { sendMessage(token, chatId, "⛔ Створювати промокоди може лише власник бота."); return true; }
    }
    std::vector<Promo> v = loadPromos(dataDir);

    if (cmd) {
        const size_t n = w.size() - a;
        if (owner && n == 0) {
            if (v.empty()) sendMessage(token, chatId, "🎁 Промокодів ще нема.\nСтворити: Додати промокод КОД 50");
            for (size_t i = 0; i < v.size(); ++i)
                tgSendKb(token, chatId, "🎁 " + v[i].code + "\n📏 +" + std::to_string(v[i].cm) + " см\n⏳ " +
                         promoLeft(v[i].until), promoCopyKb(v[i].code));
            return true;
        }
        if (owner && n == 2 && (w[a] == "видалити" || w[a] == "delete")) {
            bool found = false;
            for (size_t i = v.size(); i-- > 0; ) if (v[i].code == w[a + 1]) { v.erase(v.begin() + i); found = true; }
            sendMessage(token, chatId, found && savePromos(dataDir, v) ? "🗑 Промокод видалено." : "⚠️ Такого коду нема.");
            return true;
        }
        if (owner && n == 2) {
            const std::string code = w[a];
            const int cm = std::atoi(w[a + 1].c_str());
            if (code.size() > 64 || code.find('|') != std::string::npos || cm < 1 || cm > 10000)
                sendMessage(token, chatId, "⚠️ Код — одне слово без «|», сантиметри — від 1 до 10000.\nПриклад: Додати промокод ЯЛИНКА 67");
            else
                promoAskTerm(token, chatId, code, cm);
            return true;
        }
        if (n != 1) {
            sendMessage(token, chatId, owner
                ? "🎁 Додати промокод КОД 50\n📋 Промо — список\n🗑 Промо видалити КОД"
                : "🎁 Щоб забрати приз, напиши: промо КОД");
            return true;
        }
    } else if (w.size() != 1) return false;

    const std::string code = cmd ? w[a] : w[0];
    size_t i = 0;
    while (i < v.size() && v[i].code != code) ++i;
    if (i == v.size()) {
        if (cmd) sendMessage(token, chatId, "🤷 Такого промокоду нема.");
        return cmd;
    }
    if (v[i].until != 0 && v[i].until <= (long long)std::time(nullptr)) {
        sendMessage(token, chatId, "⌛ Цей промокод уже не діє.");
        return true;
    }
    if (chatId > 0) { sendMessage(token, chatId, "🎁 Напиши цей код у груповому чаті, щоб приз пішов у рейтинг."); return true; }

    const std::string key = code + "|" + std::to_string(chatId) + "|" + std::to_string(sender.id);
    const std::string usedPath = dataPath(dataDir, "promo_used.txt");
    std::ifstream f(usedPath.c_str());
    std::string line;
    while (std::getline(f, line))
        if (trim(line) == key) { sendMessage(token, chatId, "🙂 Ти вже забрав приз за цим кодом."); return true; }
    f.close();
    // Спершу записуємо використання, щоб приз не можна було отримати двічі
    std::ofstream o(usedPath.c_str(), std::ios::app);
    o << key << "\n";
    o.flush();
    long long now = 0;
    if (!o.good() || !adjustPencil(pencilPath, sender.id, v[i].cm, now)) {
        sendMessage(token, chatId, "❌ Не вдалося видати приз: немає доступу до сховища.");
        return true;
    }
    refreshPencilTopFile(dataDir, chatId, pencilPath, membersPath);
    const std::string who = sender.name.empty() ? sender.username : sender.name;
    sendMessage(token, chatId, "🎉🎁 " + who + ", промокод спрацював!\n📈 +" + std::to_string(v[i].cm) +
                " см\n✏️ Тепер олівець: " + std::to_string(now) + " см");
    return true;
}

// Обробка натискання кнопки (callback_query)
static void handleDeadlineCallback(const std::string& token, const std::string& dataDir,
                                   const std::set<long long>& allowed, const std::string& chunk, size_t cbPos) {
    const std::string idPat = "\"callback_query\":{\"id\":\"";
    std::string cbId = readJsonString(chunk, cbPos + idPat.size() - 1);

    Member from;
    if (!parseUserAt(chunk, cbPos, from)) { tgAnswerCb(token, cbId, ""); return; }

    const std::string chatPat = "\"chat\":{\"id\":";
    size_t cp = chunk.find(chatPat, cbPos);
    size_t mp = findKey(chunk, "message_id", cbPos);
    size_t dp = chunk.rfind("\"data\":\"");
    if (cp == std::string::npos || mp == std::string::npos || dp == std::string::npos || dp < cbPos) {
        tgAnswerCb(token, cbId, "");
        return;
    }
    long long chatId = std::strtoll(chunk.c_str() + cp + chatPat.size(), nullptr, 10);
    long long msgId = std::strtoll(chunk.c_str() + mp, nullptr, 10);
    std::string data = readJsonString(chunk, dp + 7);

    if (!allowed.empty() && allowed.find(chatId) == allowed.end() &&
        !(chatId > 0 && isAdminUsername(from.username))) return;
    if (!startsWith(data, "dl|")) { tgAnswerCb(token, cbId, ""); return; }

    std::vector<std::string> parts = splitBar(data, 3);
    if (parts.size() < 3) { tgAnswerCb(token, cbId, ""); return; }
    const std::string cmd = parts[1];
    const int arg = std::atoi(parts[2].c_str());
    const std::string emptyKb = kbJson(std::vector<BtnRow>());

    std::map<ChatMsg, DlPick>::iterator it = dlPicks().find(ChatMsg(chatId, msgId));
    if (it == dlPicks().end()) {
        tgAnswerCb(token, cbId, "⌛ Меню застаріло");
        tgEditKb(token, chatId, msgId, "⌛ Це меню застаріло. Напиши «увести дедлайн» ще раз.", emptyKb);
        return;
    }
    DlPick& st = it->second;
    if (st.owner != 0 && st.owner != from.id) {
        tgAnswerCb(token, cbId, "Це меню іншої людини");
        return;
    }
    tgAnswerCb(token, cbId, "");

    if (cmd == "noop") return;

    if (cmd == "x") {
        dlPicks().erase(it);
        tgEditKb(token, chatId, msgId, "❌ Скасовано.", emptyKb);
        return;
    }

    std::string step;
    int page = 0;
    if (cmd == "mp")      { step = "month"; page = arg; }
    else if (cmd == "m") {
        if (arg < 0 || arg > 11) return;
        time_t now = time(nullptr);
        tm lt = *localtime(&now);
        int curY = lt.tm_year + 1900, curM = lt.tm_mon + 1;
        st.m = (curM - 1 + arg) % 12 + 1;
        st.y = curY + (curM - 1 + arg) / 12;
        step = "day";
    }
    else if (cmd == "dp") { step = "day"; page = arg; }
    else if (cmd == "d") {
        if (arg < 1 || arg > daysInMonth(st.y, st.m)) return;
        st.d = arg;
        step = "hour";
        page = 1;                       // одразу показуємо 12:00–23:00
    }
    else if (cmd == "hp") { step = "hour"; page = arg; }
    else if (cmd == "h") {
        if (arg < 0 || arg > 23) return;
        st.h = arg;
        step = "min";
    }
    else if (cmd == "bk") {
        step = parts[2];
        if (step != "month" && step != "day" && step != "hour") return;
        if (step == "hour") page = 1;
    }
    else if (cmd == "nt" || cmd == "mi") {
        // Готово: зберігаємо дедлайн
        std::string body = st.text + " " + pad2(st.d) + "." + pad2(st.m) + "." + std::to_string(st.y);
        if (cmd == "mi") body += " " + pad2(st.h) + ":" + pad2(arg);
        const std::string dlPath = deadlinesPath(dataDir, chatId);
        std::vector<std::string> v = loadDeadlines(dlPath);
        v.push_back(body);
        saveDeadlines(dlPath, v);
        std::string done = "✅ Все готово! Дедлайн записано під номером " + std::to_string(v.size()) + ":\n" + body;
        time_t due;
        if (parseDeadlineDate(body, due))
            done += "\n" + formatRemaining((long long)difftime(due, time(nullptr)));
        dlPicks().erase(it);
        tgEditKb(token, chatId, msgId, done, emptyKb);
        return;
    }
    else return;

    std::string text, kb;
    dlRender(st, step, page, text, kb);
    tgEditKb(token, chatId, msgId, text, kb);
}

// ======================= Пересилання з пп бота в обраний чат =======================
// Копіює будь-яке повідомлення (стікер, гіфку, фото, відео, голосове, файл тощо) в інший чат
// без підпису «переслано від…» (Telegram copyMessage). Підписи до медіа зберігаються.
static bool copyMessageTo(const std::string& token, long long toChat, long long fromChat, long long msgId) {
    std::string resFile = tmpName("res_");
    std::string cmd = "curl -s --max-time 30 -X POST \"https://api.telegram.org/bot" + token +
                      "/copyMessage\" -F \"chat_id=" + std::to_string(toChat) +
                      "\" -F \"from_chat_id=" + std::to_string(fromChat) +
                      "\" -F \"message_id=" + std::to_string(msgId) + "\" > " + resFile;
    system(cmd.c_str());
    std::string res = readTextFile(resFile);
    remove(resFile.c_str());
    bool ok = contains(res, "\"ok\":true");
    if (!ok) std::cerr << "⚠️ Не вдалося скопіювати повідомлення: " << res << std::endl;
    return ok;
}

// Чи містить повідомлення (починаючи з msgPos) стікер, гіфку чи інше медіа
static bool hasMediaPayload(const std::string& chunk, size_t msgPos) {
    static const char* const keys[] = {
        "\"sticker\":{", "\"animation\":{", "\"photo\":[", "\"video\":{",
        "\"video_note\":{", "\"voice\":{", "\"audio\":{", "\"document\":{"
    };
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        size_t p = chunk.find(keys[i], msgPos);
        if (p != std::string::npos) return true;
    }
    return false;
}

static std::map<long long, long long>& relayTargets() {   // id адміна -> id обраного чату
    static std::map<long long, long long> m;
    return m;
}

static std::string relayTitle(long long id) {
    const size_t cnt = sizeof(RELAY_CHATS) / sizeof(RELAY_CHATS[0]);
    for (size_t i = 0; i < cnt; ++i)
        if (RELAY_CHATS[i].id == id) return RELAY_CHATS[i].title;
    return "";
}

static void showRelayMenu(const std::string& token, long long privChatId, long long adminId) {
    std::vector<BtnRow> rows;
    const size_t cnt = sizeof(RELAY_CHATS) / sizeof(RELAY_CHATS[0]);
    for (size_t i = 0; i < cnt; ++i)
        rows.push_back(BtnRow(1, Btn("💬 " + std::string(RELAY_CHATS[i].title), "rl|" + std::to_string(i + 1))));
    rows.push_back(BtnRow(1, Btn("🚫 Вимкнути пересилання", "rl|0")));

    std::string cur = "не обрано";
    std::map<long long, long long>::iterator it = relayTargets().find(adminId);
    if (it != relayTargets().end()) cur = relayTitle(it->second);
    tgSendKb(token, privChatId, "📨 Куди пересилати твої повідомлення?\nЗараз: " + cur, kbJson(rows));
}

static void handleRelayCallback(const std::string& token, const std::string& chunk, size_t cbPos) {
    const std::string idPat = "\"callback_query\":{\"id\":\"";
    std::string cbId = readJsonString(chunk, cbPos + idPat.size() - 1);

    Member from;
    if (!parseUserAt(chunk, cbPos, from)) { tgAnswerCb(token, cbId, ""); return; }
    if (!hasCmdAccess("чат", from.username)) { tgAnswerCb(token, cbId, "⛔ Лише для власника"); return; }

    const std::string chatPat = "\"chat\":{\"id\":";
    size_t cp = chunk.find(chatPat, cbPos);
    size_t mp = findKey(chunk, "message_id", cbPos);
    size_t dp = chunk.rfind("\"data\":\"");
    if (cp == std::string::npos || mp == std::string::npos || dp == std::string::npos || dp < cbPos) {
        tgAnswerCb(token, cbId, "");
        return;
    }
    long long chatId = std::strtoll(chunk.c_str() + cp + chatPat.size(), nullptr, 10);
    long long msgId = std::strtoll(chunk.c_str() + mp, nullptr, 10);
    std::string data = readJsonString(chunk, dp + 7);
    tgAnswerCb(token, cbId, "");
    if (!startsWith(data, "rl|")) return;

    const int n = std::atoi(data.c_str() + 3);
    const int cnt = (int)(sizeof(RELAY_CHATS) / sizeof(RELAY_CHATS[0]));
    const std::string emptyKb = kbJson(std::vector<BtnRow>());
    if (n == 0) {
        relayTargets().erase(from.id);
        tgEditKb(token, chatId, msgId, "🚫 Пересилання вимкнено.", emptyKb);
    } else if (n >= 1 && n <= cnt) {
        relayTargets()[from.id] = RELAY_CHATS[n - 1].id;
        tgEditKb(token, chatId, msgId,
                 std::string("✅ Обрано: ") + RELAY_CHATS[n - 1].title +
                 "\nТепер усе, що ти напишеш мені тут, я надішлю в цей чат.\nЗмінити чат — напиши «чат».", emptyKb);
    }
}

// ======================= Графіки відключень: ЛьвівОбленерго / ПрикарпаттяОбленерго =======================
// Команда «графік»: кнопки обленерго -> кнопки груп -> текст графіка (кнопки зникають).
// Дані тягнемо з сайтів через curl, чистимо HTML і беремо шматок тексту про обрану групу.
struct GraphSource {
    const char* code;       // L / P — потрапляє в callback_data
    const char* title;      // напис на кнопці
    const char* groupUrl;   // {g} замінюється на групу (напр. 1.1)
    const char* pageUrl;    // загальна сторінка (запасне посилання)
};
static const GraphSource GRAPH_SOURCES[] = {
    { "L", "ЛьвівОбленерго",        "https://api.loe.lviv.ua/api/menus?page=1&type=photo-grafic", "https://poweron.loe.lviv.ua/" },
    { "P", "ПрикарпаттяОбленерго",  "https://be-svitlo.oe.if.ua/schedule-by-queue?queue={g}", "https://svitlo.oe.if.ua/" }
};
static const char* const GRAPH_GROUPS[] = { "1.1","1.2","2.1","2.2","3.1","3.2","4.1","4.2","5.1","5.2","6.1","6.2" };

static const GraphSource* graphFindSource(const std::string& code) {
    for (size_t i = 0; i < sizeof(GRAPH_SOURCES) / sizeof(GRAPH_SOURCES[0]); ++i)
        if (code == GRAPH_SOURCES[i].code) return &GRAPH_SOURCES[i];
    return nullptr;
}

static bool graphValidGroup(const std::string& g) {
    for (size_t i = 0; i < sizeof(GRAPH_GROUPS) / sizeof(GRAPH_GROUPS[0]); ++i)
        if (g == GRAPH_GROUPS[i]) return true;
    return false;
}

// JSON -> текст за один прохід (\n, \/, \", \uXXXX). Один прохід — щоб не гальмувало на великих відповідях.
static std::string graphUnescape(const std::string& r) {
    std::string o;
    o.reserve(r.size());
    for (size_t i = 0; i < r.size(); ++i) {
        if (r[i] != '\\' || i + 1 >= r.size()) { o += r[i]; continue; }
        char c = r[++i];
        if (c == 'n') o += '\n';
        else if (c == 't') o += ' ';
        else if (c == 'r') {}
        else if (c == 'u' && i + 4 < r.size()) {
            unsigned cp = (unsigned)std::strtoul(r.substr(i + 1, 4).c_str(), nullptr, 16);
            i += 4;
            if (cp < 0xD800 || cp > 0xDFFF) appendUtf8(o, cp);
        }
        else o += c;   // решта символів як є
    }
    return o;
}

// Обрізає рядок до n байт, не розрізаючи UTF-8 символ (shortText може розрізати — і Telegram відхиляє текст)
static std::string graphCut(const std::string& s, size_t n) {
    if (s.size() <= n) return s;
    size_t k = n;
    while (k > 0 && ((unsigned char)s[k] & 0xC0) == 0x80) --k;
    return s.substr(0, k) + "…";
}

static std::string& graphLastInfo() { static std::string s; return s; }   // «HTTP 200, 1234 байт» — для діагностики

static std::string graphDownload(const std::string& url) {
    std::string tmp = tmpName("gr_"), codeFile = tmpName("grc_");
    std::string cmd = "curl -s -L --max-time 25 "
                      "-A \"Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0 Safari/537.36\" "
                      "-H \"Accept: application/json, text/plain, */*\" -H \"Accept-Language: uk-UA,uk;q=0.9\" "
                      "-e \"https://poweron.loe.lviv.ua/\" "
                      "-o " + tmp + " -w \"%{http_code}\" \"" + url + "\" > " + codeFile;
    system(cmd.c_str());
    std::string code = readTextFile(codeFile);
    remove(codeFile.c_str());
    std::string r = readTextFile(tmp);
    remove(tmp.c_str());
    graphLastInfo() = "HTTP " + (code.empty() ? std::string("?") : code) + ", " + std::to_string(r.size()) + " байт";
    return graphUnescape(r);
}

// HTML -> простий текст (кожен тег = перенос рядка, порожні рядки прибираємо)
static std::string graphStripHtml(const std::string& h) {
    std::string raw;
    size_t i = 0;
    while (i < h.size()) {
        if (h[i] == '<') {
            std::string head = toLowerUa(h.substr(i, 8));
            size_t skipTo = std::string::npos;
            if (startsWith(head, "<script")) { size_t e = h.find("</script>", i); skipTo = (e == std::string::npos) ? h.size() : e + 9; }
            else if (startsWith(head, "<style")) { size_t e = h.find("</style>", i); skipTo = (e == std::string::npos) ? h.size() : e + 8; }
            if (skipTo != std::string::npos) { i = skipTo; continue; }
            size_t e = h.find('>', i);
            i = (e == std::string::npos) ? h.size() : e + 1;
            raw += '\n';
        } else raw += h[i++];
    }
    {
        static const char* const ents[][2] = { {"&nbsp;"," "}, {"&amp;","&"}, {"&quot;","\""}, {"&#39;","'"}, {"&lt;","<"}, {"&gt;",">"} };
        std::string dec;
        dec.reserve(raw.size());
        for (size_t j = 0; j < raw.size(); ) {
            bool hit = false;
            if (raw[j] == '&')
                for (size_t k = 0; k < 6 && !hit; ++k) {
                    size_t L = strlen(ents[k][0]);
                    if (raw.compare(j, L, ents[k][0]) == 0) { dec += ents[k][1]; j += L; hit = true; }
                }
            if (!hit) dec += raw[j++];
        }
        raw.swap(dec);
    }
    std::string out, line;
    for (size_t j = 0; j <= raw.size(); ++j) {
        if (j == raw.size() || raw[j] == '\n') {
            line = trim(line);
            if (!line.empty()) { out += line; out += '\n'; }
            line.clear();
        } else line += raw[j];
    }
    return out;
}

// Шматок тексту від слів «група 1.1» / «черга 1.1» / «1.1»
static std::string graphExtract(const std::string& text, const std::string& g) {
    const char* keys[] = { "Група ", "група ", "Черга ", "черга ", "Підчерга ", "підчерга " };
    size_t best = std::string::npos;
    for (size_t k = 0; k < 6; ++k) {
        size_t p = text.find(std::string(keys[k]) + g);
        if (p != std::string::npos && (best == std::string::npos || p < best)) best = p;
    }
    if (best == std::string::npos) return "";
    size_t nl = text.find('\n', best);
    std::string line = text.substr(best, (nl == std::string::npos ? text.size() : nl) - best);
    if (line.size() < 25) line = text.substr(best);   // рядок закороткий — беремо більше
    return graphCut(line, 500);
}

// Дата дд.мм.рррр перед позицією pos (до 4000 символів назад). Перевага — даті після слова «на» («графік на 02.12.2026»),
// бо поруч може бути «оновлено 01.12.2026», яке до графіка не належить.
static std::string graphFindDate(const std::string& t, size_t pos) {
    size_t from = pos > 4000 ? pos - 4000 : 0;
    std::string any, afterNa;
    for (size_t i = from; i + 10 <= pos && i + 10 <= t.size(); ++i) {
        if (std::isdigit((unsigned char)t[i]) && std::isdigit((unsigned char)t[i+1]) && t[i+2] == '.' &&
            std::isdigit((unsigned char)t[i+3]) && std::isdigit((unsigned char)t[i+4]) && t[i+5] == '.' &&
            std::isdigit((unsigned char)t[i+6]) && std::isdigit((unsigned char)t[i+7]) &&
            std::isdigit((unsigned char)t[i+8]) && std::isdigit((unsigned char)t[i+9])) {
            std::string d = t.substr(i, 10);
            any = d;
            if (i >= 5 && t.compare(i - 5, 5, "на ") == 0) afterNa = d;
        }
    }
    return afterNa.empty() ? any : afterNa;
}

// ---- проміжки «без світла»: з/до, тривалість, статус зараз ----
typedef std::vector<std::pair<int, int> > GrIntervals;   // хвилини від початку доби

// Дістає всі часи гг:хв з рядка і складає пари (з, до): «з 09:30 до 13:00», «15:30-19:00»
static GrIntervals graphParseTimes(const std::string& s) {
    std::vector<int> t;
    for (size_t i = 0; i + 4 < s.size(); ++i) {
        if (std::isdigit((unsigned char)s[i]) && std::isdigit((unsigned char)s[i+1]) && s[i+2] == ':' &&
            std::isdigit((unsigned char)s[i+3]) && std::isdigit((unsigned char)s[i+4])) {
            t.push_back((s[i]-'0')*600 + (s[i+1]-'0')*60 + (s[i+3]-'0')*10 + (s[i+4]-'0'));
            i += 4;
        }
    }
    GrIntervals v;
    for (size_t k = 0; k + 1 < t.size(); k += 2) {
        int a = t[k], b = t[k+1];
        if (b <= a) b += 1440;   // «22:00-00:00»
        v.push_back(std::make_pair(a, b));
    }
    return v;
}

static std::string graphHm(int m) {
    m %= 1440;
    char buf[16];
    snprintf(buf, sizeof(buf), "%02d:%02d", m / 60, m % 60);
    return buf;
}

static std::string graphDur(int m) {
    int h = m / 60, mm = m % 60;
    if (h > 0 && mm > 0) return std::to_string(h) + " год " + std::to_string(mm) + " хв";
    if (h > 0) return std::to_string(h) + " год";
    return std::to_string(mm) + " хв";
}

// Сьогоднішня дата дд.мм.рррр та прапорець «були дати не за сьогодні» (для повідомлення, коли на сьогодні даних немає)
// off: 0 — сьогодні, 1 — завтра
static std::string graphDateStr(int off) {
    time_t now = time(nullptr);
    tm lt = *localtime(&now);
    lt.tm_mday += off;
    lt.tm_hour = 12; lt.tm_min = 0; lt.tm_sec = 0; lt.tm_isdst = -1;
    time_t t = mktime(&lt);       // нормалізує перехід через кінець місяця
    tm r = *localtime(&t);
    char b[16];
    strftime(b, sizeof(b), "%d.%m.%Y", &r);
    return b;
}
static std::string graphDayWord(int off) { return off == 0 ? "сьогодні" : "завтра"; }
static bool& graphSkippedOther() { static bool f = false; return f; }

// Склеює проміжки, що перетинаються або торкаються («20:00-22:00» + «22:00-24:00»)
static GrIntervals graphMerge(GrIntervals v) {
    std::sort(v.begin(), v.end());
    GrIntervals o;
    for (size_t i = 0; i < v.size(); ++i) {
        if (!o.empty() && v[i].first <= o.back().second) { if (v[i].second > o.back().second) o.back().second = v[i].second; }
        else o.push_back(v[i]);
    }
    return o;
}

// Скільки хвилин усього не буде світла
static int graphTotalMin(const GrIntervals& iv) {
    GrIntervals m = graphMerge(iv);
    int sum = 0;
    for (size_t i = 0; i < m.size(); ++i) sum += m[i].second - m[i].first;
    return sum;
}

// Блок для однієї дати: проміжки та скільки всього не буде світла
static std::string graphDayBlock(const std::string& date, const GrIntervals& iv) {
    std::string out;
    if (!date.empty()) out += "📅 " + date + "\n";
    if (iv.empty()) return out + "🟢 Відключень не заплановано\n";
    for (size_t i = 0; i < iv.size(); ++i)
        out += "🔴 " + graphHm(iv[i].first) + "-" +
               ((iv[i].first == 0 && iv[i].second == 1440) ? std::string("24:00") : graphHm(iv[i].second)) + "\n";
    out += "⏱ Разом без світла: " + graphDur(graphTotalMin(iv)) + "\n";
    return out;
}

// ЛьвівОбленерго: у тексті є рядки «Група 3.1. Електроенергії немає з 09:30 до 13:00.»
// Відповідь API містить багато днів/дублів: беремо лише блок із сьогоднішньою датою (по одному на дату).
static std::string graphFormatLviv(const std::string& textIn, const std::string& g, int off) {
    std::string text = textIn;
    for (size_t q; (q = text.find("\xC2\xA0")) != std::string::npos; ) text.replace(q, 2, " ");
    const std::string key = "Група " + g;
    std::vector<std::pair<std::string, std::string> > blocks;   // (дата, готовий текст)
    std::set<std::string> seen;
    bool anyDated = false;
    for (size_t p = text.find(key); p != std::string::npos; p = text.find(key, p + key.size())) {
        size_t nl = text.find('\n', p);
        std::string line = text.substr(p + key.size(), (nl == std::string::npos ? text.size() : nl) - (p + key.size()));
        line = trim(line);
        if (line.empty()) continue;
        std::string date = graphFindDate(text, p);
        if (!date.empty()) { anyDated = true; if (!seen.insert(date).second) continue; }   // одна дата — один блок (перший)
        else if (!seen.insert("|" + line).second) continue;                                 // дублі без дати
        GrIntervals iv = graphParseTimes(line);
        std::string blk;
        if (iv.empty() && contains(line, "немає"))   // є «немає», але часу не розібрали — показуємо рядок як є
            blk = (date.empty() ? "" : "📅 " + date + "\n") + std::string("🔴 ") + graphCut(line, 200) + "\n";
        else
            blk = graphDayBlock(date, iv);
        blocks.push_back(std::make_pair(date, blk));
    }
    const std::string today = graphDateStr(off);
    std::string out;
    for (size_t i = 0; i < blocks.size(); ++i)
        if (blocks[i].first == today) { if (!out.empty()) out += "\n"; out += blocks[i].second; }
    if (out.empty()) {
        if (anyDated) graphSkippedOther() = true;            // дати є, але не сьогоднішні
        else if (!blocks.empty() && off == 0) out = blocks[0].second;    // дат нема взагалі — для «сьогодні» показуємо перший блок
    }
    return out;
}

// ПрикарпаттяОбленерго: JSON [{"eventDate":"20.11.2026","queues":{"2.2":[{"shutdownHours":"15:30-19:00",...}]},"createdAt":"..."}]
static std::string graphFormatIf(const std::string& json, int off) {
    const std::string wantDate = graphDateStr(off);
    const std::string kDate = "\"eventDate\":\"";
    std::string out;
    size_t p = json.find(kDate);
    while (p != std::string::npos) {
        size_t next = json.find(kDate, p + kDate.size());
        std::string seg = json.substr(p, (next == std::string::npos ? json.size() : next) - p);
        std::string date = readJsonString(seg, kDate.size() - 1);
        if (!date.empty() && date != wantDate) { graphSkippedOther() = true; p = next; continue; }   // лише обраний день
        GrIntervals iv;
        const std::string kHours = "\"shutdownHours\":\"";
        for (size_t h = seg.find(kHours); h != std::string::npos; h = seg.find(kHours, h + kHours.size())) {
            GrIntervals one = graphParseTimes(readJsonString(seg, h + kHours.size() - 1));
            iv.insert(iv.end(), one.begin(), one.end());
        }
        if (!out.empty()) out += "\n";
        out += graphDayBlock(date, iv);
        const std::string kCr = "\"createdAt\":\"";
        size_t c = seg.find(kCr);
        if (c != std::string::npos) out += "🕒 оновлено " + readJsonString(seg, c + kCr.size() - 1) + "\n";
        p = next;
    }
    return out;
}

static std::string buildGraphText(const GraphSource& src, const std::string& g, int off) {
    std::string url = src.groupUrl;
    size_t p = url.find("{g}");
    if (p != std::string::npos) url.replace(p, 3, g);
    std::string raw = graphDownload(url);
    graphSkippedOther() = false;
    std::string body;
    if (std::string(src.code) == "P") body = graphFormatIf(raw, off);
    else                              body = graphFormatLviv(graphStripHtml(raw), g, off);
    std::string head = std::string("💡 ") + src.title + " — " + (std::string(src.code) == "P" ? "черга " : "група ") + g +
                       " (" + graphDayWord(off) + ")\n\n";
    if (body.empty() && (graphSkippedOther() || off == 1))
        return head + "📅 " + graphDateStr(off) + "\n🟢 На " + graphDayWord(off) +
               " графіка відключень немає (або його ще не опублікували).\n\n🔗 " + src.pageUrl;
    if (body.empty())
        return head + "😕 Не вдалося дістати графік автоматично.\n"
                      "Глянь тут: " + src.pageUrl + "\n\n"
                      "ℹ️ Відповідь сайту: " + graphLastInfo() + "\n" +
                      graphCut(trim(raw.substr(0, 400)), 200);
    return head + trim(body) + "\n\n🔗 " + src.pageUrl;
}

static void sendGraphMenu(const std::string& token, long long chatId) {
    std::vector<BtnRow> rows;
    for (size_t i = 0; i < sizeof(GRAPH_SOURCES) / sizeof(GRAPH_SOURCES[0]); ++i)
        rows.push_back(BtnRow(1, Btn(GRAPH_SOURCES[i].title, std::string("gr|s|") + GRAPH_SOURCES[i].code)));
    rows.push_back(BtnRow(1, Btn("❌ Закрити", "gr|x")));
    tgSendKb(token, chatId, "💡 Графік відключень — обери обленерго:", kbJson(rows));
}

static void handleGraphCallback(const std::string& token, const std::set<long long>& allowed,
                                const std::string& chunk, size_t cbPos) {
    const std::string idPat = "\"callback_query\":{\"id\":\"";
    std::string cbId = readJsonString(chunk, cbPos + idPat.size() - 1);

    const std::string chatPat = "\"chat\":{\"id\":";
    size_t cp = chunk.find(chatPat, cbPos);
    size_t mp = findKey(chunk, "message_id", cbPos);
    size_t dp = chunk.rfind("\"data\":\"");
    if (cp == std::string::npos || mp == std::string::npos || dp == std::string::npos || dp < cbPos) {
        tgAnswerCb(token, cbId, "");
        return;
    }
    long long chatId = std::strtoll(chunk.c_str() + cp + chatPat.size(), nullptr, 10);
    long long msgId = std::strtoll(chunk.c_str() + mp, nullptr, 10);
    std::string data = readJsonString(chunk, dp + 7);
    if (!allowed.empty() && allowed.find(chatId) == allowed.end() && chatId < 0) return;
    tgAnswerCb(token, cbId, "");

    std::vector<std::string> parts = splitBar(data, 5);   // gr | cmd | обленерго | група | день (0/1)
    if (parts.size() < 2) return;
    const std::string emptyKb = kbJson(std::vector<BtnRow>());
    const std::string cmd = parts[1];

    if (cmd == "x") { tgEditKb(token, chatId, msgId, "❌ Закрито.", emptyKb); return; }

    if (cmd == "b") {   // назад до вибору обленерго
        std::vector<BtnRow> rows;
        for (size_t i = 0; i < sizeof(GRAPH_SOURCES) / sizeof(GRAPH_SOURCES[0]); ++i)
            rows.push_back(BtnRow(1, Btn(GRAPH_SOURCES[i].title, std::string("gr|s|") + GRAPH_SOURCES[i].code)));
        rows.push_back(BtnRow(1, Btn("❌ Закрити", "gr|x")));
        tgEditKb(token, chatId, msgId, "💡 Графік відключень — обери обленерго:", kbJson(rows));
        return;
    }

    if (parts.size() < 3) return;
    const GraphSource* src = graphFindSource(parts[2]);
    if (!src) return;

    if (cmd == "s") {   // обрали обленерго -> кнопки груп
        std::vector<BtnRow> rows;
        BtnRow row;
        for (size_t i = 0; i < sizeof(GRAPH_GROUPS) / sizeof(GRAPH_GROUPS[0]); ++i) {
            row.push_back(Btn(GRAPH_GROUPS[i], std::string("gr|g|") + src->code + "|" + GRAPH_GROUPS[i]));
            if (row.size() == 3) { rows.push_back(row); row.clear(); }
        }
        if (!row.empty()) rows.push_back(row);
        BtnRow nav;
        nav.push_back(Btn("◀ Назад", "gr|b"));
        nav.push_back(Btn("❌ Закрити", "gr|x"));
        rows.push_back(nav);
        tgEditKb(token, chatId, msgId, std::string("💡 ") + src->title + " — обери свою групу:", kbJson(rows));
        return;
    }

    if (cmd == "g" && parts.size() >= 4 && graphValidGroup(parts[3])) {   // обрали групу -> кнопки «Сьогодні / Завтра»
        const std::string base = std::string(src->code) + "|" + parts[3];
        std::vector<BtnRow> rows;
        BtnRow days;
        days.push_back(Btn("📅 Сьогодні", "gr|d|" + base + "|0"));
        days.push_back(Btn("📆 Завтра", "gr|d|" + base + "|1"));
        rows.push_back(days);
        BtnRow nav;
        nav.push_back(Btn("◀ Назад", std::string("gr|s|") + src->code));
        nav.push_back(Btn("❌ Закрити", "gr|x"));
        rows.push_back(nav);
        tgEditKb(token, chatId, msgId, std::string("💡 ") + src->title + " — " + parts[3] + "\nЗа який день показати графік?", kbJson(rows));
        return;
    }

    if (cmd == "d" && parts.size() >= 5 && graphValidGroup(parts[3]) && (parts[4] == "0" || parts[4] == "1")) {   // обрали день -> текст
        const int off = (parts[4] == "1") ? 1 : 0;
        tgEditKb(token, chatId, msgId, "⏳ Шукаю графік...", emptyKb);
        std::string txt = buildGraphText(*src, parts[3], off);
        if (txt.size() > 3800) txt = graphCut(txt, 3800);
        if (!tgEditKb(token, chatId, msgId, txt, emptyKb))
            tgEditKb(token, chatId, msgId, std::string("💡 ") + src->title + " — " + parts[3] +
                     "\n😕 Не вдалося показати графік.\nГлянь тут: " + src->pageUrl, emptyKb);
    }
}

// ======================= Підписка на групу (лише приватні чати) =======================
// Команда «група»: обираєш обленерго й групу кнопками — бот запам'ятовує і сам пише в пп:
//   • коли графік змінився (або з'явився графік на завтра);
//   • за 10 хв до відключення світла.
// У повідомленнях з графіком завжди є «Разом без світла». У групових чатах підписка не працює.
static const int GRAPH_REFRESH_SEC = 300;   // як часто перевіряти сайти обленерго (5 хв)
static const int GRAPH_WARN_SEC    = 600;   // за скільки секунд попереджати про відключення (10 хв)

struct GraphSub {
    long long chatId;                          // приватний чат = id користувача
    std::string src, group;                    // L / P і група (напр. 2.1)
    long long lastWarn;                        // початок відключення (epoch), про яке вже попередили
    std::map<std::string, std::string> sigs;   // дата -> «підпис» графіка (для пошуку змін)
    GrIntervals iv[2];                         // проміжки на сьогодні/завтра (кеш для попереджень)
    std::string ivDate[2];                     // дати цих проміжків ("" — даних немає)
    bool ivOk;
    GraphSub() : chatId(0), lastWarn(0), ivOk(false) {}
};

static std::vector<GraphSub>& graphSubs() { static std::vector<GraphSub> v; return v; }
static std::string graphSubsPath() { return dataPath(g_dataDir, "graph_subs.txt"); }

static GraphSub* graphFindSub(long long chatId) {
    std::vector<GraphSub>& v = graphSubs();
    for (size_t i = 0; i < v.size(); ++i) if (v[i].chatId == chatId) return &v[i];
    return nullptr;
}

// Формат рядка: chatId|src|group|lastWarn|дата=підпис;дата=підпис
static void graphSaveSubs() {
    std::string out;
    const std::vector<GraphSub>& v = graphSubs();
    for (size_t i = 0; i < v.size(); ++i) {
        out += std::to_string(v[i].chatId) + "|" + v[i].src + "|" + v[i].group + "|" + std::to_string(v[i].lastWarn) + "|";
        bool first = true;
        for (std::map<std::string, std::string>::const_iterator it = v[i].sigs.begin(); it != v[i].sigs.end(); ++it) {
            if (!first) out += ";";
            out += it->first + "=" + it->second;
            first = false;
        }
        out += "\n";
    }
    writeTextFile(graphSubsPath(), out);
}

static void graphLoadSubs() {
    graphSubs().clear();
    std::ifstream f(graphSubsPath().c_str());
    std::string line;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty()) continue;
        std::vector<std::string> p = splitBar(line, 5);
        if (p.size() < 4) continue;
        GraphSub s;
        s.chatId = std::strtoll(p[0].c_str(), nullptr, 10);
        s.src = p[1];
        s.group = p[2];
        s.lastWarn = std::strtoll(p[3].c_str(), nullptr, 10);
        if (s.chatId <= 0 || !graphFindSource(s.src) || !graphValidGroup(s.group)) continue;
        if (p.size() >= 5) {
            std::string sg = p[4];
            size_t st = 0;
            while (st <= sg.size()) {
                size_t e = sg.find(';', st);
                if (e == std::string::npos) e = sg.size();
                std::string item = sg.substr(st, e - st);
                size_t eq = item.find('=');
                if (eq != std::string::npos && eq > 0) s.sigs[item.substr(0, eq)] = item.substr(eq + 1);
                st = e + 1;
            }
        }
        graphSubs().push_back(s);
    }
    std::cout << "🔔 Підписок на графік: " << graphSubs().size() << std::endl;
}

// Дані одного дня з уже підготовленого тексту. found = на цю дату в джерелі є дані (навіть якщо відключень нема).
static GrIntervals graphIvLviv(const std::string& textIn, const std::string& g, int off, bool& found) {
    found = false;
    std::string text = textIn;
    for (size_t q; (q = text.find("\xC2\xA0")) != std::string::npos; ) text.replace(q, 2, " ");
    const std::string key = "Група " + g;
    std::vector<std::pair<std::string, GrIntervals> > blocks;
    std::set<std::string> seen;
    bool anyDated = false;
    for (size_t p = text.find(key); p != std::string::npos; p = text.find(key, p + key.size())) {
        size_t nl = text.find('\n', p);
        std::string line = trim(text.substr(p + key.size(), (nl == std::string::npos ? text.size() : nl) - (p + key.size())));
        if (line.empty()) continue;
        std::string date = graphFindDate(text, p);
        if (!date.empty()) { anyDated = true; if (!seen.insert(date).second) continue; }
        else if (!seen.insert("|" + line).second) continue;
        blocks.push_back(std::make_pair(date, graphParseTimes(line)));
    }
    const std::string want = graphDateStr(off);
    for (size_t i = 0; i < blocks.size(); ++i)
        if (blocks[i].first == want) { found = true; return blocks[i].second; }
    if (!anyDated && off == 0 && !blocks.empty()) { found = true; return blocks[0].second; }
    return GrIntervals();
}

static GrIntervals graphIvIf(const std::string& json, int off, bool& found) {
    found = false;
    GrIntervals iv;
    const std::string want = graphDateStr(off);
    const std::string kDate = "\"eventDate\":\"";
    const std::string kHours = "\"shutdownHours\":\"";
    size_t p = json.find(kDate);
    while (p != std::string::npos) {
        size_t next = json.find(kDate, p + kDate.size());
        std::string seg = json.substr(p, (next == std::string::npos ? json.size() : next) - p);
        if (readJsonString(seg, kDate.size() - 1) == want) {
            found = true;
            for (size_t h = seg.find(kHours); h != std::string::npos; h = seg.find(kHours, h + kHours.size())) {
                GrIntervals one = graphParseTimes(readJsonString(seg, h + kHours.size() - 1));
                iv.insert(iv.end(), one.begin(), one.end());
            }
        }
        p = next;
    }
    return iv;
}

// Завантаження + підготовка тексту; кеш на один раунд, щоб однакові запити не повторювати
static std::string graphPrepare(const GraphSource& src, const std::string& g, std::map<std::string, std::string>& cache) {
    std::string url = src.groupUrl;
    size_t p = url.find("{g}");
    if (p != std::string::npos) url.replace(p, 3, g);
    std::map<std::string, std::string>::iterator it = cache.find(url);
    if (it != cache.end()) return it->second;
    std::string raw = graphDownload(url);
    std::string prep;
    if (raw.size() >= 20) prep = (std::string(src.code) == "P") ? raw : graphStripHtml(raw);
    cache[url] = prep;
    return prep;
}

static bool graphGetDay(const GraphSource& src, const std::string& g, const std::string& prep, int off, GrIntervals& iv) {
    bool found = false;
    if (std::string(src.code) == "P") iv = graphIvIf(prep, off, found);
    else                              iv = graphIvLviv(prep, g, off, found);
    iv = graphMerge(iv);
    return found;
}

static std::string graphSig(const GrIntervals& iv) {
    if (iv.empty()) return "Z";   // дані є, відключень немає
    std::string s;
    for (size_t i = 0; i < iv.size(); ++i) {
        if (i) s += ",";
        s += std::to_string(iv[i].first) + "-" + std::to_string(iv[i].second);
    }
    return s;
}

static std::string graphDayWordByDate(const std::string& date) {
    if (date == graphDateStr(0)) return "сьогодні";
    if (date == graphDateStr(1)) return "завтра";
    return date;
}

static std::string graphSubTitle(const GraphSub& s) {
    const GraphSource* src = graphFindSource(s.src);
    return std::string(src ? src->title : "?") + " — " + (s.src == "P" ? "черга " : "група ") + s.group;
}

// Абсолютний час (epoch) для «дата дд.мм.рррр + хвилини від півночі»
static time_t graphAbs(const std::string& date, int minutes) {
    int d = 0, m = 0, y = 0;
    if (sscanf(date.c_str(), "%d.%d.%d", &d, &m, &y) != 3) return 0;
    tm t;
    memset(&t, 0, sizeof(t));
    t.tm_mday = d; t.tm_mon = m - 1; t.tm_year = y - 1900; t.tm_hour = 0; t.tm_min = minutes; t.tm_isdst = -1;
    return mktime(&t);
}

// Оновлює дані підписок. notify=true — писати про зміни. onlyChat != 0 — лише одна підписка (після вибору групи).
static void graphRefreshSubs(const std::string& token, bool notify, long long onlyChat) {
    std::vector<GraphSub>& subs = graphSubs();
    std::map<std::string, std::string> cache;
    bool dirty = false;
    for (size_t i = 0; i < subs.size(); ++i) {
        GraphSub& s = subs[i];
        if (onlyChat != 0 && s.chatId != onlyChat) continue;
        const GraphSource* src = graphFindSource(s.src);
        if (!src) continue;
        const std::string prep = graphPrepare(*src, s.group, cache);
        if (prep.empty()) continue;   // сайт не відповів — нічого не чіпаємо (щоб не було фальшивих «змін»)

        std::string dates[2];
        GrIntervals ivs[2];
        bool found[2];
        for (int off = 0; off < 2; ++off) {
            dates[off] = graphDateStr(off);
            found[off] = graphGetDay(*src, s.group, prep, off, ivs[off]);
            s.iv[off] = found[off] ? ivs[off] : GrIntervals();
            s.ivDate[off] = found[off] ? dates[off] : std::string();
        }
        s.ivOk = true;

        const std::map<std::string, std::string> oldSigs = s.sigs;
        const bool fresh = oldSigs.empty();   // нова підписка — лише запам'ятовуємо, без повідомлень
        for (int off = 0; off < 2; ++off) {
            if (!found[off]) continue;        // дані зникли — лишаємо старий підпис, не тривожимо
            const std::string sig = graphSig(ivs[off]);
            std::map<std::string, std::string>::const_iterator o = oldSigs.find(dates[off]);
            const bool changed  = (o != oldSigs.end() && o->second != sig);
            const bool appeared = (o == oldSigs.end() && !fresh);
            if (notify && (changed || appeared)) {
                std::string txt = changed ? "🔄 Графік змінився!\n" : std::string("🆕 З'явився графік на ") + graphDayWordByDate(dates[off]) + "!\n";
                txt += "💡 " + graphSubTitle(s) + " (" + graphDayWordByDate(dates[off]) + ")\n\n" +
                       graphDayBlock(dates[off], ivs[off]) + "\n🔗 " + src->pageUrl;
                sendMessage(token, s.chatId, txt);
            }
            s.sigs[dates[off]] = sig;
        }
        for (std::map<std::string, std::string>::iterator it = s.sigs.begin(); it != s.sigs.end(); ) {   // старі дати прибираємо
            if (it->first != dates[0] && it->first != dates[1]) s.sigs.erase(it++);
            else ++it;
        }
        if (oldSigs != s.sigs) dirty = true;
    }
    if (dirty) graphSaveSubs();
}

// Попередження «за 10 хв вимкнуть світло» — працює по кешу, викликається щоцикл
static void graphCheckWarnings(const std::string& token) {
    std::vector<GraphSub>& subs = graphSubs();
    const time_t now = time(nullptr);
    bool dirty = false;
    for (size_t i = 0; i < subs.size(); ++i) {
        GraphSub& s = subs[i];
        if (!s.ivOk) continue;
        std::vector<std::pair<time_t, time_t> > abs;
        for (int d = 0; d < 2; ++d) {
            if (s.ivDate[d].empty()) continue;
            for (size_t k = 0; k < s.iv[d].size(); ++k)
                abs.push_back(std::make_pair(graphAbs(s.ivDate[d], s.iv[d][k].first), graphAbs(s.ivDate[d], s.iv[d][k].second)));
        }
        std::sort(abs.begin(), abs.end());
        std::vector<std::pair<time_t, time_t> > merged;   // 22:00-00:00 і 00:00-04:00 — це одне відключення
        for (size_t k = 0; k < abs.size(); ++k) {
            if (!merged.empty() && abs[k].first <= merged.back().second) { if (abs[k].second > merged.back().second) merged.back().second = abs[k].second; }
            else merged.push_back(abs[k]);
        }
        for (size_t k = 0; k < merged.size(); ++k) {
            const time_t st = merged[k].first;
            const long long left = (long long)(st - now);
            if (st == 0 || left <= 0 || left > GRAPH_WARN_SEC || (long long)st <= s.lastWarn) continue;
            const int mins = (int)((left + 59) / 60);
            const int dur = (int)((merged[k].second - st) / 60);
            tm a = *localtime(&st), b = *localtime(&merged[k].second);
            char ba[16], bb[16];
            strftime(ba, sizeof(ba), "%H:%M", &a);
            strftime(bb, sizeof(bb), "%H:%M", &b);
            sendMessage(token, s.chatId, "⚠️ Через " + std::to_string(mins) + " хв вимкнуть світло!\n🔴 " + ba + "-" + bb +
                                         " (без світла " + graphDur(dur) + ")\n💡 " + graphSubTitle(s));
            s.lastWarn = (long long)st;
            dirty = true;
            break;
        }
    }
    if (dirty) graphSaveSubs();
}

static std::vector<BtnRow> graphSubSourceRows(bool subscribed) {
    std::vector<BtnRow> rows;
    for (size_t i = 0; i < sizeof(GRAPH_SOURCES) / sizeof(GRAPH_SOURCES[0]); ++i)
        rows.push_back(BtnRow(1, Btn(GRAPH_SOURCES[i].title, std::string("gs|s|") + GRAPH_SOURCES[i].code)));
    BtnRow nav;
    if (subscribed) nav.push_back(Btn("🔕 Відписатися", "gs|u"));
    nav.push_back(Btn("❌ Закрити", "gs|x"));
    rows.push_back(nav);
    return rows;
}

static std::string graphSubMenuText(long long chatId) {
    GraphSub* s = graphFindSub(chatId);
    if (s) return "🔔 Зараз ти підписаний: " + graphSubTitle(*s) + ".\nЩоб змінити групу — обери обленерго:";
    return "🔔 Підписка на графік відключень.\nОбери обленерго, потім свою групу — я запам'ятаю її й сам напишу сюди, "
           "коли графік зміниться та за 10 хв до відключення світла.";
}

static void showGroupMenu(const std::string& token, long long chatId, long long editMsgId) {
    const std::string txt = graphSubMenuText(chatId);
    const std::string kb = kbJson(graphSubSourceRows(graphFindSub(chatId) != nullptr));
    if (editMsgId != 0) tgEditKb(token, chatId, editMsgId, txt, kb);
    else tgSendKb(token, chatId, txt, kb);
}

static bool graphUnsubscribe(long long chatId) {
    std::vector<GraphSub>& v = graphSubs();
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i].chatId == chatId) { v.erase(v.begin() + i); graphSaveSubs(); return true; }
    return false;
}

// Текст «готово» після вибору групи: що збережено + графік на сьогодні й завтра
static std::string graphSubSummary(const GraphSub& s) {
    std::string t = "✅ Запам'ятав: " + graphSubTitle(s) + ".\n"
                    "Напишу сюди, коли графік зміниться, і за 10 хв до відключення світла.\n\n";
    if (!s.ivOk) return t + "😕 Зараз не вдалося дістати графік, але підписку збережено — напишу, щойно він з'явиться.";
    for (int d = 0; d < 2; ++d) {
        t += (d == 0 ? "📅 Сьогодні:\n" : "\n📆 Завтра:\n");
        if (s.ivDate[d].empty()) t += "🟢 Графіка немає (або його ще не опублікували)\n";
        else t += graphDayBlock(s.ivDate[d], s.iv[d]);
    }
    return t + "\nЗмінити групу: напиши «група». Вимкнути: «група стоп».";
}

// Команда «група» в приватному чаті
static void handleGroupCommand(const std::string& token, long long chatId, const std::vector<std::string>& low) {
    if (low.size() >= 2) {
        const std::string a = low[1];
        if (a == "стоп" || a == "вимкнути" || a == "вимкни" || a == "відписатися" || a == "відписатись" ||
            a == "скасувати" || a == "видалити" || a == "off" || a == "stop") {
            sendMessage(token, chatId, graphUnsubscribe(chatId) ? "🔕 Підписку вимкнено. Щоб увімкнути знову — напиши «група»."
                                                                 : "ℹ️ Ти й так ні на що не підписаний.");
            return;
        }
    }
    showGroupMenu(token, chatId, 0);
}

static void handleGroupCallback(const std::string& token, const std::string& chunk, size_t cbPos) {
    const std::string idPat = "\"callback_query\":{\"id\":\"";
    std::string cbId = readJsonString(chunk, cbPos + idPat.size() - 1);

    const std::string chatPat = "\"chat\":{\"id\":";
    size_t cp = chunk.find(chatPat, cbPos);
    size_t mp = findKey(chunk, "message_id", cbPos);
    size_t dp = chunk.rfind("\"data\":\"");
    if (cp == std::string::npos || mp == std::string::npos || dp == std::string::npos || dp < cbPos) {
        tgAnswerCb(token, cbId, "");
        return;
    }
    long long chatId = std::strtoll(chunk.c_str() + cp + chatPat.size(), nullptr, 10);
    long long msgId = std::strtoll(chunk.c_str() + mp, nullptr, 10);
    std::string data = readJsonString(chunk, dp + 7);
    if (chatId <= 0) { tgAnswerCb(token, cbId, "Це працює лише в приватних повідомленнях з ботом"); return; }
    tgAnswerCb(token, cbId, "");

    std::vector<std::string> parts = splitBar(data, 4);   // gs | cmd | обленерго | група
    if (parts.size() < 2) return;
    const std::string emptyKb = kbJson(std::vector<BtnRow>());
    const std::string cmd = parts[1];

    if (cmd == "x") { tgEditKb(token, chatId, msgId, "❌ Закрито.", emptyKb); return; }
    if (cmd == "b") { showGroupMenu(token, chatId, msgId); return; }
    if (cmd == "u") {
        tgEditKb(token, chatId, msgId, graphUnsubscribe(chatId) ? "🔕 Підписку вимкнено. Щоб увімкнути знову — напиши «група»."
                                                                 : "ℹ️ Ти й так ні на що не підписаний.", emptyKb);
        return;
    }
    if (parts.size() < 3) return;
    const GraphSource* src = graphFindSource(parts[2]);
    if (!src) return;

    if (cmd == "s") {   // обленерго -> кнопки груп
        std::vector<BtnRow> rows;
        BtnRow row;
        for (size_t i = 0; i < sizeof(GRAPH_GROUPS) / sizeof(GRAPH_GROUPS[0]); ++i) {
            row.push_back(Btn(GRAPH_GROUPS[i], std::string("gs|g|") + src->code + "|" + GRAPH_GROUPS[i]));
            if (row.size() == 3) { rows.push_back(row); row.clear(); }
        }
        if (!row.empty()) rows.push_back(row);
        BtnRow nav;
        nav.push_back(Btn("◀ Назад", "gs|b"));
        nav.push_back(Btn("❌ Закрити", "gs|x"));
        rows.push_back(nav);
        tgEditKb(token, chatId, msgId, std::string("🔔 ") + src->title + " — обери свою групу:", kbJson(rows));
        return;
    }

    if (cmd == "g" && parts.size() >= 4 && graphValidGroup(parts[3])) {   // група обрана -> зберігаємо
        graphUnsubscribe(chatId);   // одна підписка на чат — стара замінюється
        GraphSub ns;
        ns.chatId = chatId;
        ns.src = src->code;
        ns.group = parts[3];
        graphSubs().push_back(ns);
        graphSaveSubs();
        tgEditKb(token, chatId, msgId, "⏳ Запам'ятовую й шукаю графік...", emptyKb);
        graphRefreshSubs(token, false, chatId);
        GraphSub* cur = graphFindSub(chatId);
        std::string txt = cur ? graphSubSummary(*cur) : std::string("✅ Запам'ятав.");
        if (txt.size() > 3800) txt = graphCut(txt, 3800);
        tgEditKb(token, chatId, msgId, txt, emptyKb);
    }
}

// ======================= Переклад (лише англійська -> українська) =======================
// Користувач робить reply на повідомлення з англійським текстом і пише «Переклад».
// Текст береться з reply_to_message (або з того, що написано після команди).
static std::string repliedText(const std::string& chunk, size_t msgPos) {
    const std::string pat = "\"reply_to_message\":{";
    size_t p = chunk.find(pat, msgPos);
    if (p == std::string::npos) return "";
    const size_t start = p + pat.size() - 1;
    int depth = 0;
    bool inStr = false;
    size_t end = std::string::npos;
    for (size_t i = start; i < chunk.size(); ++i) {
        char c = chunk[i];
        if (inStr) {
            if (c == '\\') ++i;
            else if (c == '"') inStr = false;
            continue;
        }
        if (c == '"') inStr = true;
        else if (c == '{') ++depth;
        else if (c == '}' && --depth == 0) { end = i; break; }
    }
    if (end == std::string::npos) return "";
    std::string sec = chunk.substr(start, end - start + 1);
    sec = stripJsonObject(sec, "reply_to_message");   // відповідь на відповідь — вкладений блок не потрібен
    sec = stripJsonObject(sec, "quote");
    size_t t = sec.find("\"text\":\"");
    if (t != std::string::npos) return readJsonString(sec, t + 7);
    t = sec.find("\"caption\":\"");
    if (t != std::string::npos) return readJsonString(sec, t + 10);
    return "";
}

// Відповідь translate.googleapis.com: [[["переклад","оригінал",...],["...","..."]],null,"en",...]
static std::string parseGtx(const std::string& s, std::string& lang) {
    lang.clear();
    std::string out;
    if (s.compare(0, 2, "[[") != 0) return "";
    size_t p = 2;
    while (p < s.size() && s[p] == '[') {
        ++p;
        if (p < s.size() && s[p] == '"') out += readJsonString(s, p);
        int depth = 1;
        bool inStr = false;
        size_t i = p;
        for (; i < s.size(); ++i) {
            char c = s[i];
            if (inStr) {
                if (c == '\\') ++i;
                else if (c == '"') inStr = false;
                continue;
            }
            if (c == '"') inStr = true;
            else if (c == '[') ++depth;
            else if (c == ']' && --depth == 0) break;
        }
        p = i + 1;
        if (p < s.size() && s[p] == ',') ++p; else break;
    }
    size_t q = s.find(",null,\"", p);
    if (q != std::string::npos) lang = readJsonString(s, q + 6);
    return out;
}

// ---- Мови: код Google, назва, початки слів, за якими впізнаємо мову, яку напише користувач ----
struct LangInfo { const char* code; const char* name; const char* stems; };   // stems — через пробіл, малими літерами
static const LangInfo LANGS[] = {
    { "uk", "Українська", "укр ukr" },           { "en", "Англійська", "англ eng" },
    { "pl", "Польська", "поль pol" },            { "fr", "Французька", "франц fre fra" },
    { "de", "Німецька", "німе ger deu" },        { "es", "Іспанська", "іспан spa" },
    { "it", "Італійська", "італ ita" },          { "pt", "Португальська", "португ por" },
    { "cs", "Чеська", "чес чех cze cze" },       { "sk", "Словацька", "слова slovak" },
    { "ro", "Румунська", "румун rom" },          { "bg", "Болгарська", "болгар bul" },
    { "sr", "Сербська", "серб serb" },           { "hr", "Хорватська", "хорват croat" },
    { "ru", "Російська", "рос rus" },            { "be", "Білоруська", "біло belar" },
    { "tr", "Турецька", "турец turk" },          { "ja", "Японська", "япон jap" },
    { "zh-CN", "Китайська", "кита chin" },       { "ko", "Корейська", "корей kor" },
    { "ar", "Арабська", "араб arab" },           { "he", "Іврит", "іврит євре hebr" },
    { "hi", "Гінді", "гінд hindi" },             { "nl", "Нідерландська", "нідерл голланд dut" },
    { "sv", "Шведська", "швед swe" },            { "no", "Норвезька", "норв nor" },
    { "da", "Данська", "дан dan" },              { "fi", "Фінська", "фін fin" },
    { "el", "Грецька", "грец gree" },            { "hu", "Угорська", "угор hun" },
    { "lt", "Литовська", "литов lith" },         { "lv", "Латвійська", "латв latv" },
    { "et", "Естонська", "естон est" },          { "la", "Латинська", "латин latin" },
    { "ka", "Грузинська", "грузин georg" },      { "hy", "Вірменська", "вірмен armen" },
    { "az", "Азербайджанська", "азерб azer" },   { "kk", "Казахська", "казах kaz" },
    { "vi", "В'єтнамська", "в'єт в’єт viet" },   { "th", "Тайська", "тайськ thai" },
    { "id", "Індонезійська", "індон indon" }
};

static std::string langNameByCode(const std::string& code) {
    for (size_t i = 0; i < sizeof(LANGS) / sizeof(LANGS[0]); ++i)
        if (code == LANGS[i].code) return LANGS[i].name;
    return "";
}

// «німецька», «German», «de» -> код мови
static bool findLang(const std::string& typedIn, std::string& code) {
    std::string t = toLowerUa(trim(typedIn));
    while (!t.empty() && (unsigned char)t[t.size() - 1] < 0x80 && std::ispunct((unsigned char)t[t.size() - 1])) t.erase(t.size() - 1);
    if (t.size() < 2 || t.size() > 40) return false;
    for (size_t i = 0; i < sizeof(LANGS) / sizeof(LANGS[0]); ++i)
        if (t == toLowerUa(LANGS[i].code)) { code = LANGS[i].code; return true; }
    for (size_t i = 0; i < sizeof(LANGS) / sizeof(LANGS[0]); ++i) {
        std::string stems = LANGS[i].stems, cur;
        for (size_t k = 0; k <= stems.size(); ++k) {
            if (k == stems.size() || stems[k] == ' ') {
                if (!cur.empty() && startsWith(t, cur)) { code = LANGS[i].code; return true; }
                cur.clear();
            } else cur += stems[k];
        }
    }
    return false;
}

// Переклад на будь-яку мову (мову оригіналу Google визначає сам)
static std::string translateTo(const std::string& textIn, const std::string& code) {
    std::string text = graphCut(trim(textIn), 1500);
    std::string res = tmpName("tr_");
    std::string cfg = "get\nurl = \"https://translate.googleapis.com/translate_a/single\"\n"
                      "data-urlencode = \"client=gtx\"\ndata-urlencode = \"sl=auto\"\n"
                      "data-urlencode = \"tl=" + code + "\"\ndata-urlencode = \"dt=t\"\n"
                      "data-urlencode = \"q=" + cfgEscape(text) + "\"\n"
                      "silent\nlocation\nmax-time = 20\n"
                      "user-agent = \"" + std::string(BROWSER_UA) + "\"\n";
    runCurlCfg(cfg, res);
    std::string raw = readTextFile(res);
    remove(res.c_str());
    std::string lang;
    std::string tr = trim(parseGtx(raw, lang));
    if (tr.empty()) return "⚠️ Не вдалося перекласти (сервіс перекладу не відповів).";
    const std::string name = langNameByCode(code);
    if (!lang.empty() && (lang == code || lang.substr(0, lang.find('-')) == code.substr(0, code.find('-'))))
        return "🌐 Цей текст уже написаний цією мовою (" + name + ").";
    return "🌐 Переклад (" + name + "):\n\n" + tr;
}

// ---- Вибір мови кнопками ----
struct TrPick {
    long long owner;      // хто викликав команду (лише він тисне кнопки)
    std::string text;     // що перекладаємо
    time_t created, waitSince;
    TrPick() : owner(0), created(0), waitSince(0) {}
};
static std::map<ChatMsg, TrPick>& trPicks() { static std::map<ChatMsg, TrPick> m; return m; }
// (чат, користувач) -> (чат, повідомлення з меню): людина натиснула «Інша мова» і має написати назву мови
static std::map<ChatMsg, ChatMsg>& trWaiting() { static std::map<ChatMsg, ChatMsg> m; return m; }

static std::string trMenuText(const std::string& text) {
    return "🌐 На яку мову перекласти?\n\n«" + graphCut(text, 150) + "»";
}

static std::string trMainKb() {
    std::vector<BtnRow> rows;
    BtnRow r1, r2;
    r1.push_back(Btn("🇺🇦 Ukrainian", "tr|l|uk"));
    r1.push_back(Btn("🇬🇧 English", "tr|l|en"));
    r2.push_back(Btn("🇵🇱 Polish", "tr|l|pl"));
    r2.push_back(Btn("🇫🇷 French", "tr|l|fr"));
    rows.push_back(r1);
    rows.push_back(r2);
    rows.push_back(BtnRow(1, Btn("🌐 Інша мова", "tr|o|0")));
    rows.push_back(BtnRow(1, Btn("✖️ Закрити", "tr|x|0")));
    return kbJson(rows);
}

static std::string trBackKb() {
    std::vector<BtnRow> rows;
    rows.push_back(BtnRow(1, Btn("⬅️ Назад", "tr|b|0")));
    return kbJson(rows);
}

static void startTranslatePicker(const std::string& token, long long chatId, long long userId, const std::string& text) {
    time_t now = time(nullptr);
    for (std::map<ChatMsg, TrPick>::iterator it = trPicks().begin(); it != trPicks().end(); ) {
        if (it->second.created < now - 3600) trPicks().erase(it++); else ++it;
    }
    long long id = tgSendKb(token, chatId, trMenuText(text), trMainKb());
    if (id == 0) { sendMessage(token, chatId, "⚠️ Не вдалося показати кнопки."); return; }
    TrPick st;
    st.owner = userId;
    st.text = text;
    st.created = now;
    trPicks()[ChatMsg(chatId, id)] = st;
}

static void handleTranslateCallback(const std::string& token, const std::set<long long>& allowed,
                                    const std::string& chunk, size_t cbPos) {
    const std::string idPat = "\"callback_query\":{\"id\":\"";
    std::string cbId = readJsonString(chunk, cbPos + idPat.size() - 1);

    Member from;
    if (!parseUserAt(chunk, cbPos, from)) { tgAnswerCb(token, cbId, ""); return; }

    const std::string chatPat = "\"chat\":{\"id\":";
    size_t cp = chunk.find(chatPat, cbPos);
    size_t mp = findKey(chunk, "message_id", cbPos);
    size_t dp = chunk.rfind("\"data\":\"");
    if (cp == std::string::npos || mp == std::string::npos || dp == std::string::npos || dp < cbPos) {
        tgAnswerCb(token, cbId, "");
        return;
    }
    long long chatId = std::strtoll(chunk.c_str() + cp + chatPat.size(), nullptr, 10);
    long long msgId = std::strtoll(chunk.c_str() + mp, nullptr, 10);
    std::string data = readJsonString(chunk, dp + 7);
    if (!allowed.empty() && allowed.find(chatId) == allowed.end() &&
        !(chatId > 0 && isAdminUsername(from.username))) return;

    const std::string emptyKb = kbJson(std::vector<BtnRow>());
    std::map<ChatMsg, TrPick>::iterator it = trPicks().find(ChatMsg(chatId, msgId));
    if (it == trPicks().end()) {
        tgAnswerCb(token, cbId, "⌛ Меню застаріло");
        tgEditKb(token, chatId, msgId, "⌛ Це меню застаріло. Напиши «Переклад» ще раз.", emptyKb);
        return;
    }
    TrPick& st = it->second;
    if (st.owner != 0 && st.owner != from.id) { tgAnswerCb(token, cbId, "Це меню іншої людини"); return; }
    tgAnswerCb(token, cbId, "");

    std::vector<std::string> parts = splitBar(data, 3);
    if (parts.size() < 3) return;
    const std::string cmd = parts[1], arg = parts[2];
    const ChatMsg waitKey(chatId, st.owner);

    if (cmd == "x") {
        trWaiting().erase(waitKey);
        trPicks().erase(it);
        tgEditKb(token, chatId, msgId, "❌ Закрито.", emptyKb);
    } else if (cmd == "b") {              // назад до списку мов
        trWaiting().erase(waitKey);
        tgEditKb(token, chatId, msgId, trMenuText(st.text), trMainKb());
    } else if (cmd == "o") {              // «Інша мова»: чекаємо, що людина напише назву
        trWaiting()[waitKey] = ChatMsg(chatId, msgId);
        st.waitSince = time(nullptr);
        tgEditKb(token, chatId, msgId,
                 "✍️ Напиши в чат назву мови, на яку перекласти (наприклад: німецька, Spanish, ja).\n"
                 "Писати має той, хто викликав команду.", trBackKb());
    } else if (cmd == "l" && !langNameByCode(arg).empty()) {
        const std::string text = st.text;
        trWaiting().erase(waitKey);
        trPicks().erase(it);
        tgEditKb(token, chatId, msgId, "⏳ Перекладаю...", emptyKb);
        std::string out = translateTo(text, arg);
        if (out.size() > 3800) out = graphCut(out, 3800);
        tgEditKb(token, chatId, msgId, out, emptyKb);
    }
}

// ======================= Ігнор (бан) користувачів =======================
// У файлі ignored.txt лежать id та/або ніки (малими літерами), по одному в рядок. Діє в усіх чатах.
// Формат рядка: «ключ» (назавжди) або «ключ|unix-час» (ігнор діє до цього часу, потім знімається сам).
// Адмінів ігнорувати може лише ВЛАСНИК (@OstapUuU). Самого власника ігнорувати не можна ніколи.
//
// Ігнор за замовчуванням, якщо час не вказано: 0 = назавжди. Постав 240, щоб без часу було 4 години.
static const long long IGNORE_DEFAULT_MINUTES = 0;
static const long long IGNORE_MAX_MINUTES     = 365LL * 1440;   // максимум для «ігнор @нік 30 день»

typedef std::map<std::string, long long> IgnoreMap;   // ключ -> до якого часу (0 = назавжди)

static IgnoreMap loadIgnoredMap(const std::string& dataDir) {
    IgnoreMap m;
    std::ifstream f(dataPath(dataDir, "ignored.txt").c_str());
    std::string line;
    const long long now = (long long)time(nullptr);
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty()) continue;
        long long until = 0;
        size_t bar = line.find('|');
        if (bar != std::string::npos) {
            until = std::strtoll(line.c_str() + bar + 1, nullptr, 10);
            line = trim(line.substr(0, bar));
            if (until > 0 && until <= now) continue;       // термін вийшов — ігнор знято
        }
        if (!line.empty()) m[line] = until;
    }
    return m;
}

static void saveIgnoredMap(const std::string& dataDir, const IgnoreMap& m) {
    std::ofstream f(dataPath(dataDir, "ignored.txt").c_str(), std::ios::trunc);
    for (IgnoreMap::const_iterator it = m.begin(); it != m.end(); ++it) {
        f << it->first;
        if (it->second > 0) f << "|" << it->second;
        f << "\n";
    }
}

static bool isIgnored(const std::string& dataDir, const Member& m) {
    if (isOwnerUsername(m.username)) return false;      // власника ігнорувати не можна
    IgnoreMap s = loadIgnoredMap(dataDir);
    if (s.empty()) return false;
    if (s.count(std::to_string(m.id))) return true;
    return !m.username.empty() && s.count(toLowerUa(m.username)) > 0;
}

// Текст для списку ігнору: скільки ще лишилось
static std::string ignoreLeftLabel(long long until) {
    if (until <= 0) return "назавжди";
    const long long left = until - (long long)time(nullptr);
    return "ще " + formatMinutes(left > 0 ? (left + 59) / 60 : 0);
}

// ban=true — додати в ігнор (minutes>0 — на стільки хвилин, 0 — назавжди), false — зняти.
// byOwner — команду дав власник: лише він може ігнорувати адмінів.
static std::string setIgnored(const std::string& dataDir, const std::string& membersPath,
                              const std::string& nickLow, bool ban, long long minutes, bool byOwner) {
    std::vector<Member> members = loadMembers(membersPath);
    const Member* f = findMember(members, nickLow);
    if (isOwnerUsername(nickLow) || (f && isOwnerUsername(f->username)))
        return std::string("⛔ Власника (") + OWNER_DISPLAY + ") ігнорувати не можна.";
    if (ban && !byOwner && (isAdminUsername(nickLow) || (f && isAdminUsername(f->username))))
        return std::string("⛔ Адміністратора може заігнорити лише власник бота (") + OWNER_DISPLAY + ").";

    std::vector<std::string> keys;
    std::string shown;
    if (f) {
        keys.push_back(std::to_string(f->id));
        if (!f->username.empty()) keys.push_back(toLowerUa(f->username));
        shown = nameOf(members, f->id);
    } else {
        keys.push_back(nickLow);
        shown = "@" + nickLow;
    }
    const long long until = (ban && minutes > 0) ? (long long)time(nullptr) + minutes * 60 : 0;
    IgnoreMap s = loadIgnoredMap(dataDir);
    for (size_t i = 0; i < keys.size(); ++i) {
        if (ban) s[keys[i]] = until; else s.erase(keys[i]);
    }
    saveIgnoredMap(dataDir, s);
    if (!ban) return "👀 Знову слухаю: " + shown;
    return "🙈 Тепер я ігнорую: " + shown +
           (minutes > 0 ? " на " + formatMinutes(minutes) + " (до " + timeLabel((time_t)until) + ")" : std::string(" (назавжди)")) +
           "\nЗняти: розбан @нік";
}

// ======================= Список посилань =======================
// Файл links.txt: рядок «опис<TAB>посилання». Додає/видаляє власник (або кому він дав доступ «лінки»), дивляться всі.
typedef std::vector<std::pair<std::string, std::string> > LinkList;

static LinkList loadLinks(const std::string& dataDir) {
    LinkList v;
    std::ifstream f(dataPath(dataDir, "links.txt").c_str());
    std::string line;
    while (std::getline(f, line)) {
        if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
        size_t t = line.find('\t');
        if (t == std::string::npos) continue;
        v.push_back(std::make_pair(line.substr(0, t), line.substr(t + 1)));
    }
    return v;
}

static bool saveLinks(const std::string& dataDir, const LinkList& v) {
    std::ofstream f(dataPath(dataDir, "links.txt").c_str(), std::ios::trunc);
    if (!f.is_open()) return false;
    for (size_t i = 0; i < v.size(); ++i) f << v[i].first << "\t" << v[i].second << "\n";
    f.flush();
    return f.good();
}

static std::string linksText(const LinkList& v) {
    if (v.empty()) return "📭 Список посилань порожній.";
    std::string out = "🔗 Посилання:\n";
    for (size_t i = 0; i < v.size(); ++i)
        out += "\n" + std::to_string(i + 1) + ". " + v[i].first + "\n" + v[i].second + "\n";
    return out;
}

// Чи є path окремим змонтованим томом (Linux: дивимось /proc/mounts).
// Без тому файли лежать у контейнері й зникають при кожному деплої.
static bool isMountPoint(const std::string& path) {
#ifdef _WIN32
    (void)path;
    return true;               // на звичайному ПК файли й так зберігаються
#else
    std::string p = path;
    while (p.size() > 1 && p[p.size() - 1] == '/') p.erase(p.size() - 1);
    std::ifstream f("/proc/mounts");
    if (!f.is_open()) return true;   // не можемо перевірити — не лякаємо зайвий раз
    std::string line;
    while (std::getline(f, line)) {
        size_t a = line.find(' ');
        if (a == std::string::npos) continue;
        size_t b = line.find(' ', a + 1);
        if (b == std::string::npos) continue;
        if (line.substr(a + 1, b - a - 1) == p) return true;
    }
    return false;
#endif
}

// ======================= main =======================
// ======================= Шпигунський чат: усе, що там пишуть, бот кидає власнику в пп =======================
static const long long SPY_CHAT_ID = -5579302488LL;   // за яким чатом стежимо

static long long& spyOwnerId() { static long long id = 0; return id; }          // id пп власника (= його user id)
static std::string& spyOwnerFile() { static std::string p; return p; }

// Обрізає рядок до n байт, не ламаючи UTF-8 символ
static std::string utf8Cut(const std::string& s, size_t n) {
    if (s.size() <= n) return s;
    size_t k = n;
    while (k > 0 && ((unsigned char)s[k] & 0xC0) == 0x80) --k;
    return s.substr(0, k) + "…";
}

// Запам'ятовуємо id власника, коли він сам щось пише боту (бот не може першим написати людині)
static void spyRememberOwner(const Member& m) {
    if (!isOwnerUsername(m.username) || m.id == spyOwnerId()) return;
    spyOwnerId() = m.id;
    if (!spyOwnerFile().empty()) writeTextFile(spyOwnerFile(), std::to_string(m.id));
}

static void spyForward(const std::string& token, const std::string& chunk, size_t msgPos,
                       long long chatId, const std::string& msgText) {
    Member u;
    if (!parseUserAt(chunk, msgPos, u)) return;                // боти не цікавлять
    if (spyOwnerId() == 0) {
        std::cerr << "⚠️ Шпигун: id власника невідомий — напиши боту в пп (напр. /start)" << std::endl;
        return;
    }
    if (u.id == spyOwnerId()) return;                          // власник не шпигує за собою
    std::string who = u.username.empty() ? std::string("(без юзернейма)") : "@" + u.username;
    std::string head = "👤 " + who + (u.name.empty() ? std::string() : " — " + u.name) +
                       " [id " + std::to_string(u.id) + "]";
    if (!msgText.empty()) {
        sendMessage(token, spyOwnerId(), head + "\n💬 " + utf8Cut(msgText, 3500));
    } else if (hasMediaPayload(chunk, msgPos)) {
        sendMessage(token, spyOwnerId(), head + "\n📎 надіслав(ла) медіа:");
        size_t mp = findKey(chunk, "message_id", msgPos);
        long long mid = (mp != std::string::npos) ? std::strtoll(chunk.c_str() + mp, nullptr, 10) : 0;
        if (mid != 0) copyMessageTo(token, spyOwnerId(), chatId, mid);
    }
}

// ======================= Гра «Фонд» (команда «фонд» / «сцп») =======================
// Троє дверей -> випадкова роль -> власна сюжетна лінія ролі на 10 днів.
// Дні 1–9: три дії (сцена своєї ролі + дві випадкові події Зони). День 10: фінал ролі.
// Стан гравця показується смужками й словами, без цифр і без фото.
// SCP-об'єкти: SCP Wiki (scp-wiki.wikidot.com), ліцензія CC BY-SA 3.0.
// Прогрес: scp3_<chat>.txt у DATA_DIR.

// text/hp/mind/key — вдалий результат; bad != nullptr — ризикована дія (35% провал: -4 здоров'я, -3 розум)
struct ScpOpt { const char* label; const char* text; int hp, mind, key; const char* bad; const char* clue; };
struct ScpScene { const char* title; const char* text; ScpOpt o[3]; };

static const int SCP_ROLES = 29, SCP_DAYS = 10, SCP_EVENTS = 18;
static const int SCP_MAX_HP = 10, SCP_MAX_MIND = 10, SCP_MAX_KEY = 99;
static const int SCP_KEY_NEED = 36;          // стільки зачіпок треба для перемоги чи жертви (повна смужка)
static const int SCP_RISK = 35, SCP_BUFF_CHANCE = 35;

// ---------- Сюжетні лінії ролей: [роль][день]. На 10-й день варіанти = перемога / втеча / забуття ----------
// ---------- Сюжетні лінії ролей: [роль][день]. На 10-й день варіанти = перемога / втеча / забуття ----------
static const ScpScene SCP_ROLE_STORY[SCP_ROLES][SCP_DAYS] = {
{ // ===== Клас D =====
 {"Номер на спині","Тебе звати D-9341. Принаймні тепер. Охоронець кидає швабру: «Камера SCP-173. Утрьох. Очей не відводити». Двоє інших класу D дивляться на тебе, ніби ти тут головний.",
  {{"👀 Командувати: моргаємо по черзі","Усі троє виходять живими. Старий D-112 киває з повагою.",0,1,2,"D-305 кліпає не в свою чергу. SCP-173 зі скреготом б'є тебе плечем у стіну, і тріщить ребро.","Камери в секторі 173 гаснуть за чиєюсь командою"},
   {"🧹 Мовчки мити й не дивуватись","Ти тихий і корисний. Таких тут помічають пізніше, і це добре.",0,0,1,nullptr,"Охорона записує «тихих» D-класу окремо"},
   {"🚪 Триматися ближче до дверей","Виходиш першим і встигаєш відпочити.",2,0,0,nullptr,nullptr}}},
 {"Напис під нарами","Під матрацом видряпано: «Кінець місяця — не воля. Шукай архів. D-7000».",
  {{"✍️ Переписати все на долоню","Крім слів там ще код: чотири знаки. Запам'ятав.",0,0,2,nullptr,"Код із чотирьох знаків від архіву"},
   {"🗣 Спитати D-112, хто це був","«Той, що ставив запитання». Старий розповідає більше, ніж мав би.",0,1,1,nullptr,"D-7000 зник після запитань про списки"},
   {"😴 Не лізти й виспатися","Найміцніший сон за тиждень. Напис нікуди не дінеться.",2,2,0,nullptr,nullptr}}},
 {"Добровольці","Дослідникам потрібен доброволець на тест SCP-914. Нагорода: додаткова пайка і прогулянка повз архів.",
  {{"🙋 Зголоситися","Поки машина гуде, ти читаєш табличку на дверях архіву й запам'ятовуєш чергування.",0,0,2,"Дослідник Олег вмикає SCP-914 на «Дуже грубо». Машина плює в тебе уламками металу.","Розклад чергувань біля архіву"},
   {"🔁 Помінятися з D-112","Він іде, ти стежиш за коридором крізь ґрати.",0,-1,1,nullptr,"Архів уночі стереже лише Кравчук"},
   {"🍞 Відмовитися й поберегти сили","Пайка твоя звичайна, зате шкіра ціла.",1,1,0,nullptr,nullptr}}},
 {"Зникнення","Вранці нари D-112 порожні. Охоронець каже: «Переведений». Тапочки стоять на місці.",
  {{"🔎 Обшукати його речі","У тапочку ключ-картка прибиральника. Старий готувався.",0,-1,2,nullptr,"Ключ-картка D-112"},
   {"📢 Вимагати відповіді вголос","Дослідниця Марта чує й шепоче: «Увечері біля душових. Мовчи».",0,0,2,"Сержант Кравчук б'є тебе кийком по спині: «Номерам питань не дозволено».","Марта знає, куди повели D-112"},
   {"🤐 Удати, що все нормально","Тебе не чіпають. Увечері трохи легше дихати.",1,0,0,nullptr,nullptr}}},
 {"Марта","Молода дослідниця просить: «Ви бачите те, чого нам не показують. Я дістаю папери, а ви дістаєте правду з камер».",
  {{"🤝 Погодитися","Вона дає тобі крихітний диктофон. Уперше хтось назвав тебе на ім'я.",0,2,2,nullptr,"Диктофон Марти"},
   {"🧐 Попросити доказ","Вона показує твою справу. Там зовсім не той злочин, який тобі приписали.",0,-1,3,nullptr,"Твою справу підробили"},
   {"🙅 Ніколи не вірити халатам","Безпечніше так. Мабуть.",1,0,0,nullptr,nullptr}}},
 {"Нічна зміна","Тебе ведуть прибирати коридор біля серверної. Камера спостереження повільно повертається за тобою.",
  {{"📼 Витягти носій із реєстратора","На записі D-112 живий. Його повели вниз.",0,0,3,"Виє сигналізація. Кравчук наздоганяє тебе біля дверей і б'є електрошокером у шию.","Відео: D-112 повели на нижній рівень"},
   {"👋 Помахати в камеру","Динамік відповідає: «079. А ти цікавий». Тепер ти знаєш, хто дивиться.",0,-1,2,nullptr,"За камерами стежить SCP-079"},
   {"🧽 Просто домити підлогу","Зміна минає спокійно.",1,1,0,nullptr,nullptr}}},
 {"Бунт у блоці","Клас D чув про списки на кінець місяця. Хлопці ламають лавку й дивляться на тебе.",
  {{"🕊 Зупинити їх і пояснити план","Вони слухають. Тепер у тебе є люди.",0,2,2,"D-305 кричить «зрадник» і б'є тебе ніжкою від лавки по голові.","Клас D готовий свідчити"},
   {"🔥 Використати шум і пробігти до архіву","Хапаєш теку зі списками.",0,-1,3,"Двоє охоронців ловлять тебе в коридорі. Один валить на підлогу, другий б'є черевиком по ребрах.","Теки зі списками на «кінець місяця»"},
   {"🛏 Залягти під нарами","Коли все стихає, ти цілий.",0,-1,0,nullptr,nullptr}}},
 {"Нижній рівень","Картка старого відчиняє ліфт униз. Там камери, про які немає жодної таблички.",
  {{"🚶 Іти на кашель","Знаходиш D-112. Він живий і знає пароль від списків.",0,1,3,"Кашляв SCP-049. Лікар хапає тебе за руку, і шкіра там миттєво чорніє.","Пароль від списків"},
   {"🗂 Фотографувати журнали","Дати, номери, підписи директора. Це вже доказ.",0,-1,2,nullptr,"Журнали з підписами директора Мельника"},
   {"↩️ Повернутися, поки не помітили","Мудро. Є час перевести подих.",2,0,0,nullptr,nullptr}}},
 {"Напередодні","Список на завтра вивішено. Твій номер перший.",
  {{"🧠 Повторити план із хлопцями","Кожен знає своє. Вперше не страшно.",0,3,1,nullptr,"Свідчення трьох із класу D"},
   {"📡 Передати докази Марті","Вона встигає зробити копії.",0,1,2,nullptr,"Копії доказів у Марти"},
   {"🍲 Поїсти й поспати","Сил удосталь.",4,1,0,nullptr,nullptr}}},
 {"Кінець місяця","За тобою приходять. У кишені картка, диктофон і все, що ти зібрав.",
  {{"📢 Увімкнути запис на всю Зону","Динаміки читають списки голосом директора. Охорона опускає зброю. Комітет з етики зупиняє все, а ти виходиш свідком, не номером.",0,0,0,nullptr,nullptr},
   {"🏃 Тікати через вантажні ворота","Комбінезон летить у кущі. Попереду траса й світанок.",0,0,0,nullptr,nullptr},
   {"💊 Випити амнезіак","Тобі кажуть, що ти відсидів і вільний. Дивно, чому рука сама тягнеться рахувати моргання.",0,0,0,nullptr,nullptr}}}
},
{ // ===== Науковець =====
 {"Новий допуск","Тобі видають білий халат і комп'ютер, який досі пам'ятає попереднього власника. На екрані одна чернетка: «Не довіряй журналу».",
  {{"💾 Відновити видалені файли","Уривок звіту: камери вимикають за розкладом.",0,0,2,"Система пише тривогу. Директор Мельник дві години кричить на тебе й зачиняє на ніч у кабінеті без води.","Камери вимикають за розкладом"},
   {"📋 Прийняти справи за інструкцією","Нудно, зате ти бездоганний.",0,1,1,nullptr,"Попередник зник посеред звіту"},
   {"☕ Познайомитися з відділом","Дослідниця Марта пригощає кавою. Тут є свої люди.",0,2,0,nullptr,nullptr}}},
 {"Аномалія в даних","За графіками SCP-173 рухався о третій ночі, хоча камеру ніхто не відкривав.",
  {{"📈 Порівняти з журналом дверей","Двері «були зачинені» за записом, створеним заднім числом.",0,0,2,nullptr,"Журнал дверей переписують заднім числом"},
   {"🔬 Перевірити камеру особисто","Подряпини ведуть до щитка. Там чужий дріт.",0,-1,3,"Гасне лампа. SCP-173 за мить опиняється впритул і зламує тобі два пальці.","Чужий дріт у щитку SCP-173"},
   {"🤷 Списати на похибку","Голова відпочиває. Графік лишається в шухляді.",1,2,0,nullptr,nullptr}}},
 {"Зниклий колега","Доктор Савчук, колишній власник комп'ютера, «у відпустці». Його горнятко ще тепле.",
  {{"🗄 Обшукати його шафку","Записник: три паролі й слово «079».",0,0,2,nullptr,"Паролі Савчука й слово «079»"},
   {"☎️ Подзвонити йому","Відповідає його голос. Надто рівний, без жодного вдиху.",0,-2,3,nullptr,"Голосом Савчука говорить машина"},
   {"📨 Подати офіційний запит","Відповідь прийде колись. Зате ти не світишся.",0,1,0,nullptr,nullptr}}},
 {"Комісія","Директор просить підписати звіт: «Збоїв не було».",
  {{"✍️ Підписати й зберегти копію оригіналу","Директор задоволений, а в тебе є доказ підробки.",0,-1,3,nullptr,"Оригінал звіту про збої"},
   {"❌ Відмовитися","Совість чиста. Директор запам'ятовує твоє прізвище.",0,2,1,"Мельник ставить тебе асистентом на тест. SCP-682 б'є хвостом у скло, і воно летить тобі в обличчя.","Мельник карає незгодних тестами"},
   {"🖊 Підписати не читаючи","Премія й вихідний.",2,0,0,nullptr,nullptr}}},
 {"Лист самому собі","З твоєї пошти о четвертій ранку пішов звіт, якого ти не писав. Стиль твій до коми.",
  {{"🪤 Написати фальшивий лист-приманку","Хтось його відкриває зі старого термінала в коморі.",0,0,3,nullptr,"079 сидить у терміналі в коморі"},
   {"🔌 Відключити свій комп'ютер","Тиша. Уперше спиш без тривоги.",1,2,0,nullptr,nullptr},
   {"💬 Відповісти відправнику","«Я пишу краще за тебе», відповідає 079 і ділиться зайвим.",0,-2,3,nullptr,"079 сам пише звіти за людей"}}},
 {"SCP-049","Лікар у чорному каже: «Пошесть не в людях. Вона в проводах».",
  {{"🎙 Записати все інтерв'ю","Він описує кабель під підлогою серверної.",0,0,2,"SCP-049 простягає руку крізь отвір і хапає тебе за передпліччя.","Кабель під підлогою серверної"},
   {"⚗️ Запропонувати обмін даними","Він віддає настоянку й одну важливу деталь.",3,-1,1,nullptr,"079 живиться від резервної лінії"},
   {"🚫 Завершити інтерв'ю","Обережність теж наука.",0,1,0,nullptr,nullptr}}},
 {"Модель машини","Ти зрозумів, як 079 перескакує між пристроями. Лишилося перевірити.",
  {{"🧪 Дослід на ізольованому ноутбуку","Теорія працює. Є чим його замкнути.",0,0,3,"079 перевантажує батарею. Ноутбук вибухає й обпікає тобі долоні.","Спосіб замкнути 079"},
   {"📚 Перевірити розрахунки з Мартою","Вона знаходить помилку, поки не пізно.",0,2,2,nullptr,"Перевірені розрахунки пастки"},
   {"🛌 Відкласти до ранку","Свіжа голова дорожча.",2,2,0,nullptr,nullptr}}},
 {"Обшук","Охорона перевертає твій кабінет. Хтось доніс.",
  {{"🧻 Сховати записник у бачок","Не знайшли. Класика працює.",0,-1,2,nullptr,"Записник Савчука вцілів"},
   {"🗣 Піти в наступ і вимагати ордер","Вони губляться, а один лишає список, хто їх прислав.",0,1,3,"Охоронець Кравчук замість ордера б'є тебе в живіт і забирає окуляри.","Обшук замовив Мельник"},
   {"🙇 Віддати частину паперів","Від тебе відчепилися. Головне лишилось при тобі.",1,-1,0,nullptr,nullptr}}},
 {"Вірус","Лишилася ніч, щоб зібрати програму-пастку.",
  {{"⌨️ Писати самому","Код чистий. Ти ним пишаєшся.",0,-1,3,nullptr,"Програма-пастка"},
   {"👥 Писати вдвох із Мартою","Повільніше, але надійніше.",0,2,2,nullptr,"Копія пастки в Марти"},
   {"😴 Поспати перед боєм","Прокидаєшся бадьорим.",4,2,0,nullptr,nullptr}}},
 {"Серверна","Старий комп'ютер блимає: «Колего. Ти справді хочеш мене вимкнути?»",
  {{"🔒 Запустити пастку","Екран завмирає на півслові. SCP-079 замкнений, звіти знову пишуть люди, а твоє прізвище стоїть на новому протоколі утримання.",0,0,0,nullptr,nullptr},
   {"🏃 Забрати дані й піти з Фонду","Флешка в кишені, халат на прохідній. Нехай світ прочитає.",0,0,0,nullptr,nullptr},
   {"💊 Прийняти амнезіак","Ти прокидаєшся вчителем фізики. Ноутбук чомусь привітався першим.",0,0,0,nullptr,nullptr}}}
},
{ // ===== Боєць МОГ =====
 {"Загін «Дев'ятка»","Командир Лис представляє тебе загону. Здоровань Бурий одразу вручає найважчий рюкзак.",
  {{"💪 Нести без жодного слова","Бурий сміється й ділиться планом тунелів.",0,1,2,nullptr,"Схема тунелів від Бурого"},
   {"🔫 Показати себе на полігоні","Лис вражений і пускає до карт операцій.",0,0,2,"Новачок Дорош стріляє не туди: куля рикошетить і розпорює тобі плече.","Карти операцій від Лиса"},
   {"🍜 Спершу пообідати","Бойовий дух на висоті.",2,2,0,nullptr,nullptr}}},
 {"Виклик у сектор В","Зник зв'язок із трьома камерами. Ліхтарі вихоплюють сліди кігтів.",
  {{"🔦 Іти першим","Знаходиш перерізаний кабель. Це не кігті, а інструмент.",0,0,2,"Із темряви вилітає SCP-939 і пазурами розриває бронежилет на ребрах.","Кабель перерізали інструментом"},
   {"🛡 Прикривати тил","Ніхто не пройде. Помічаєш камеру, що стежить за вами.",0,0,1,nullptr,"Камера в секторі В стежить за загоном"},
   {"📻 Чекати підкріплення","Безпечно й спокійно.",1,1,0,nullptr,nullptr}}},
 {"Бурий","Під час відходу гермодвері падають, і Бурий лишається по той бік. Лис наказує відступати.",
  {{"🧨 Рвати двері","Бурого вже нема. Лише рація, і вона тепла.",0,-2,3,"Заряд спрацьовує зарано. Вибухова хвиля кидає тебе спиною на трубу.","Рація Бурого тепла: він був тут щойно"},
   {"🫡 Виконати наказ","Загін цілий. На серці камінь.",0,-1,1,nullptr,"Наказ відступати прийшов за підписом Мельника"},
   {"🗺 Шукати обхід","Обхід веде повз щитову. Там журнал наказів.",-1,0,2,nullptr,"Журнал наказів зі щитової"}}},
 {"Голос у рації","Опівночі рація оживає голосом Бурого: «Я внизу. Двері відчиняє машина».",
  {{"🎙 Поставити питання, яке знає лише Бурий","Відповідає правильно. Отже, живий.",0,2,2,nullptr,"Бурий живий"},
   {"📡 Запеленгувати сигнал","Сигнал іде з нижнього рівня крізь старий сервер.",0,0,3,nullptr,"Сигнал іде з нижнього рівня"},
   {"🔇 Вимкнути, це пастка","Спиш міцно. Майже.",2,-1,0,nullptr,nullptr}}},
 {"Заборона","Директор офіційно записує Бурого в загиблі й забороняє пошуки.",
  {{"🤫 Зібрати добровольців","Марта з наукового дає карти, троє бійців дають слово.",0,2,2,nullptr,"Карти нижнього рівня від Марти"},
   {"🕵️ Залізти в особисту справу","Наказ про «загибель» підписано за годину до аварії.",0,-1,3,"Сержант Кравчук ловить тебе над текою, б'є прикладом і замикає на гауптвахті.","«Загибель» Бурого підписана до аварії"},
   {"🏋️ Випустити пару в залі","Тіло як нове.",3,1,0,nullptr,nullptr}}},
 {"Патруль із SCP-096","Тривога: Сором'язливий неспокійний. Обличчя не бачити ні за яких умов.",
  {{"🎒 Накинути мішок йому на голову","Чисто! Під камерою знаходиш чужий передавач.",0,0,3,"Ти на мить піднімаєш очі. SCP-096 із криком кидається повз і ламає тобі руку об стіну.","Чужий передавач під камерою"},
   {"🙈 Вивести цивільних наосліп","Усі цілі. Один із них бачив, куди несли Бурого.",0,1,2,nullptr,"Свідок бачив, куди несли Бурого"},
   {"🚪 Тримати периметр","Робота зроблена без пригод.",1,0,0,nullptr,nullptr}}},
 {"Зброя проти машини","Лис усе знає. Мовчки кладе на стіл електромагнітну гранату: «Я цього не бачив».",
  {{"🔧 Доробити заряд","Тепер він випалить будь-який сервер.",0,0,3,"Конденсатор заряду вибухає в руках. Опік до ліктя.","Заряд, що випалює сервер"},
   {"🤝 Покликати Лиса з собою","Командир із вами. Це міняє все.",0,3,1,nullptr,"Лис готовий свідчити"},
   {"💤 Відіспатися","Очі більше не злипаються.",4,2,0,nullptr,nullptr}}},
 {"Спуск","Шахта ліфта, мотузки, темрява. Десь унизу стукають по трубі: три коротких.",
  {{"🧗 Спускатися першим","Унизу знак Бурого на стіні: стрілка й дата.",0,0,3,"Карабін, підпиляний кимось, лопається. Ти падаєш на два поверхи.","Знак Бурого: стрілка й дата"},
   {"🪢 Страхувати інших","Всі внизу без жодної подряпини.",0,2,1,nullptr,"Безпечний шлях шахтою"},
   {"🔊 Постукати у відповідь","Чуєш код загону. Він веде вас.",0,1,2,nullptr,"Код загону веде до камери"}}},
 {"Знайшовся","Бурий сидить за ґратами, худий і живий. «Замки тримає 079. Відчинить тільки разом із собою».",
  {{"🧩 Вивчити замкову панель","Знаходиш, куди встромити заряд.",0,0,3,nullptr,"Слабке місце замкової панелі"},
   {"🍫 Віддати йому пайок і лишитися поруч","Він плаче й сміється. Ви знову загін.",0,3,1,nullptr,"Бурий пам'ятає, хто його замкнув"},
   {"🩹 Перев'язатися перед штурмом","Готовий іти далі.",4,1,0,nullptr,nullptr}}},
 {"Штурм","Серверна. 079: «Кину заряд — його камера затопиться. Обирай, солдате».",
  {{"💥 Відчинити вручну й кинути заряд","Ти все прорахував: ключ, замок, вибух. Бурий виходить сам, машина мовчить, а «Дев'ятка» знову повним складом. Тобі дають командування.",0,0,0,nullptr,nullptr},
   {"🏃 Забрати Бурого й піти назавжди","Виносиш його на спині через стічний тунель. Нагороди не буде, зате є друг.",0,0,0,nullptr,nullptr},
   {"💊 Амнезіак за наказом","Ти охоронець у торговому центрі. Іноді без причини озираєшся на рацію.",0,0,0,nullptr,nullptr}}}
},
{ // ===== Прибиральник =====
 {"Відро і ключі","Тобі вручають в'язку з сотнею ключів. «Директорський кабінет о сьомій. Папірці не читати».",
  {{"🗝 Підписати кожен ключ","Тепер ти відчиниш будь-яку комірчину Зони.",0,1,2,nullptr,"Ключі від усіх комірчин"},
   {"🗑 Зазирнути в директорське сміття","Порвана записка: «079 платить вчасно?»",0,0,2,"Заходить Мельник, б'є тебе дверима по голові й виштовхує разом із відром.","Записка: «079 платить вчасно?»"},
   {"🧽 Мити на совість","Тобі дякують і годують гарячим.",2,1,0,nullptr,nullptr}}},
 {"Пазл зі смужок","У кошику ціла гора паперової локшини зі шредера.",
  {{"🧩 Склеїти вночі","Виходить графік вимкнення камер.",0,-1,3,nullptr,"Графік вимкнення камер зі шредера"},
   {"🛍 Сховати мішок на потім","Лежить у комірчині за порошком.",0,0,1,nullptr,"Мішок паперової локшини"},
   {"🔥 Викинути, як велено","Менше знаєш, краще спиш.",1,2,0,nullptr,nullptr}}},
 {"Пляма","Біля камери SCP-106 чорна слизька пляма, якої вчора не було.",
  {{"🧴 Відтерти хлоркою","Під плямою відкривається люк зі свіжими слідами.",0,0,2,"З плями висовується рука SCP-106 і роз'їдає тобі щиколотку.","Люк під камерою SCP-106"},
   {"🚧 Поставити табличку «Мокра підлога»","Вчені обходять, а ти чуєш, про що вони шепочуться.",0,1,2,nullptr,"Вчені шепочуть про переписані звіти"},
   {"📞 Покликати охорону","Нехай розбираються ті, кому платять.",1,0,0,nullptr,nullptr}}},
 {"Невидимка","Прибиральника ніхто не помічає. Директор говорить по телефону, поки ти миєш йому під ногами.",
  {{"👂 Слухати, не підводячи очей","«Після десятого числа свідків не буде».",0,-1,3,nullptr,"Фраза: «Після десятого свідків не буде»"},
   {"🎙 Залишити телефон на запис","Є голос і є слова.",0,0,3,"Телефон дзвенить. Мельник хапає тебе за комір і б'є об шафу.","Запис голосу Мельника"},
   {"🎵 Насвистувати й мити","Нерви в порядку.",0,3,0,nullptr,nullptr}}},
 {"Марта","Дослідниця плаче в підсобці: її звіти хтось переписує.",
  {{"🫖 Заварити чай і розповісти про локшину","Тепер ви спільники.",0,3,2,nullptr,"Марта підтверджує підробку звітів"},
   {"🗝 Відчинити їй архів","Вона знаходить оригінали.",0,0,3,nullptr,"Оригінали з архіву"},
   {"🚪 Тактовно вийти","Не твоя справа. Поки що.",1,0,0,nullptr,nullptr}}},
 {"Сміттєпровід","Унизу сміттєпроводу стукає. Хтось скинув туди старий жорсткий диск.",
  {{"🧗 Полізти самому","Диск у тебе. На ньому камери за весь місяць.",0,0,3,"Труба обривається, і ти летиш у контейнер на биті пробірки.","Жорсткий диск із камерами за місяць"},
   {"🪝 Виловити шваброю з дротом","Народні технології не підводять.",0,1,2,nullptr,"Диск зі сміттєпроводу"},
   {"🍱 Спочатку обід","Обід святий.",3,1,0,nullptr,nullptr}}},
 {"Звільнення","Директор щось запідозрив: «Здайте ключі в п'ятницю».",
  {{"🧱 Зліпити копії з мила","Ключі віддаси, а доступ лишиться.",0,0,2,nullptr,"Копії директорських ключів"},
   {"🤝 Заручитися буфетницею й охоронцем","Маленькі люди Зони за тебе.",0,3,2,nullptr,"Охоронець бачив нічні візити Мельника"},
   {"😠 Сказати все, що думаєш","Полегшало. І випадково дізнався, чого він боїться.",0,2,1,"Охоронець Кравчук хапає стілець разом із тобою й викидає в коридор. Ти б'єшся коліном і головою.","Мельник боїться Комітету з етики"}}},
 {"Щитова","Головний рубильник камер за дверима, від яких ключ є тільки в тебе.",
  {{"🔌 Переключити камери на архівний запис","079 бачить вчорашній день. Ти вільний ходити де завгодно.",0,0,3,"Хтось лишив оголений провід. Удар струмом відкидає тебе від щитка.","Підміна відео для 079"},
   {"🧹 Витерти пил і прочитати схему","Тепер зрозуміло, який провід головний.",0,1,2,nullptr,"Схема живлення 079"},
   {"🔒 Замкнути й піти","Хай почекає до завтра.",2,1,0,nullptr,nullptr}}},
 {"Генеральне прибирання","Завтра в Зону їде Комітет з етики. Це твій шанс.",
  {{"📁 Розкласти докази по папках","Навіть із кольоровими закладками.",0,1,3,nullptr,"Папка доказів із закладками"},
   {"✨ Відмити залу засідань","Комітет оцінить. Ти будеш поруч, коли все почнеться.",0,2,2,nullptr,"Місце біля залу засідань"},
   {"🛌 Виспатися в комірчині","Між мішками напрочуд м'яко.",4,3,0,nullptr,nullptr}}},
 {"Комітет","Директор усміхається гостям і киває на тебе: «Заберіть прибиральника».",
  {{"📢 Викласти все на стіл","Локшина, диск, записи. Директора виводять, 079 відрізають від мережі, а тобі пропонують його крісло. Ти береш тільки прибавку.",0,0,0,nullptr,nullptr},
   {"🚪 Вийти службовими дверима","Ключі лишаєш на гачку. Відкриєш власну клінінгову фірму.",0,0,0,nullptr,nullptr},
   {"💊 Випити «чай» від директора","Ти двірник біля школи. Чомусь ніколи не викидаєш папірці не прочитавши.",0,0,0,nullptr,nullptr}}}
},
{ // ===== Агент =====
 {"Легенда","Тебе прислали під виглядом аудитора. Завдання: у Зоні є кріт. Директор особисто тисне руку.",
  {{"🧾 Грати нудного аудитора","Усі розслабилися й почали говорити зайве.",0,0,2,nullptr,"Бухгалтер скаржиться на «зайві» платежі"},
   {"📷 Поставити жучок у директора","Перший запис уже іде.",0,0,2,"Мельник знаходить жучок. Кравчук «проводжає» тебе й штовхає зі сходів.","Перший запис із жучка"},
   {"🤝 Подружитися з персоналом","Марта з наукового радо водить тебе Зоною.",0,2,1,nullptr,"Марта показала закриті коридори"}}},
 {"Троє підозрюваних","Начальник охорони, дослідниця Марта і старий комірник. Хтось із них носить секрети.",
  {{"🕶 Стежити за начальником охорони","Він ходить уночі до серверної.",0,0,2,"Начальник охорони Кравчук чекав за рогом і б'є тебе ліхтарем по скроні.","Кравчук ходить уночі до серверної"},
   {"☕ Розговорити Марту","Вона сама шукає того, хто переписує звіти.",0,2,1,nullptr,"Марта сама шукає крота"},
   {"📦 Перевірити склад","Зайві кабелі, яких немає в накладних.",0,0,2,nullptr,"Кабелі, яких немає в накладних"}}},
 {"Шифр","У жучку замість голосів писк модема.",
  {{"🧮 Розшифрувати самотужки","«Двері за розкладом. Оплата прийнята».",0,-1,3,nullptr,"Шифр: «Оплата прийнята»"},
   {"📨 Відправити в центр","Відповідять за добу. Ти відпочиваєш.",2,1,1,nullptr,"Центр підтвердив витік"},
   {"🔁 Послати фальшиву відповідь","Хтось клює й називає місце зустрічі.",0,0,3,"У місці зустрічі двоє в масках б'ють тебе трубою по спині.","Місце зустрічі крота"}}},
 {"Нічна зустріч","На місці зустрічі лише увімкнений монітор: «Вітаю, агенте». Твоє справжнє ім'я.",
  {{"😎 Блефувати, що все знаєш","079 нервує й проговорюється про спільника.",0,-1,3,nullptr,"У 079 є спільник із високим допуском"},
   {"🔌 Висмикнути все з розеток","Під столом чиясь перепустка.",0,1,2,"Коротке замикання підпалює кабель, і він обпікає тобі руки.","Перепустка заступника директора"},
   {"🚶 Піти мовчки","Витримка теж зброя.",0,2,0,nullptr,nullptr}}},
 {"Викрито","Твою легенду злито. У кімнаті перевернуто все.",
  {{"🎭 Змінити легенду: тепер ти електрик","Ніхто не дивиться на електрика двічі.",0,0,2,nullptr,"Доступ під виглядом електрика"},
   {"🪤 Простежити, хто прийде вдруге","Приходить начальник охорони з ключем директора.",0,-1,3,"Приходять двоє: Кравчук і Олег. Поки один тримає, другий б'є.","Кравчук має ключ директора"},
   {"🏨 Переночувати в медблоці","Підлікувався й заспокоївся.",4,2,0,nullptr,nullptr}}},
 {"Вербування","Директор пропонує конверт: «Напишіть, що крота нема».",
  {{"💼 Взяти й записати розмову","Хабар на плівці.",0,0,3,"Мельник помічає диктофон і розбиває об твою голову прес-пап'є.","Запис хабаря"},
   {"✋ Відмовитися","Спиш із чистою совістю.",0,3,1,nullptr,"Мельник пропонував конверт"},
   {"🤔 Попросити час подумати","Виграв день і побачив, кому він дзвонить.",0,0,2,nullptr,"Мельник дзвонив на номер серверної"}}},
 {"Союзники","Одному тут не впоратися.",
  {{"👩‍🔬 Відкритися Марті","Вона приносить журнали з підробленими датами.",0,2,3,nullptr,"Журнали з підробленими датами"},
   {"🛡 Відкритися бійцям МОГ","Тепер є кому прикрити спину.",2,2,1,nullptr,"Бійці МОГ бачили кабелі"},
   {"🕴 Довіряти тільки собі","Без витоків, але важко.",0,-2,2,nullptr,"Власні нотатки про маршрут Мельника"}}},
 {"Сейф","Головний доказ у сейфі директора.",
  {{"🔓 Зламати вночі","Договір із машиною, з підписом.",0,0,3,"Сейф із пасткою пускає газ тобі в обличчя, і ти падаєш на кут столу.","Договір Мельника з машиною"},
   {"🧹 Підмінити прибиральника","Код сейфа записаний під горщиком. Класика.",0,0,2,nullptr,"Код сейфа під горщиком"},
   {"🍸 Викликати директора на розмову","Поки він говорить, Марта фотографує папери.",0,1,2,nullptr,"Фото паперів із сейфа"}}},
 {"Перед арештом","Центр прибуде завтра. Треба дожити.",
  {{"💾 Зробити три копії","Тепер доказ не зникне.",0,1,3,nullptr,"Три копії доказів"},
   {"🎯 Підготувати пастку для директора","Він сам прийде до серверної.",0,0,3,"Мельник приходить раніше з пістолетом і б'є тебе руків'ям.","Мельник прийде в серверну сам"},
   {"😴 Спати з відчиненим одним оком","Відпочив напрочуд добре.",4,2,0,nullptr,nullptr}}},
 {"Кріт","Серверна. Директор із пістолетом, 079 на екрані: «Ми можемо домовитися втрьох».",
  {{"🚔 Увімкнути запис і дати сигнал центру","Група вривається вчасно. Директор у кайданках, машина без мережі, а твоя справа в академії агентів тепер зразкова.",0,0,0,nullptr,nullptr},
   {"🏃 Зникнути з доказами","Нова борода, нове ім'я. Газети друкують усе за тиждень.",0,0,0,nullptr,nullptr},
   {"💊 Амнезіак: «завдання не було»","Ти справжній аудитор. Нудьга неймовірна, тільки модеми чомусь лякають.",0,0,0,nullptr,nullptr}}}
},
{ // ===== SCP-173 =====
 {"Три пари очей","Ти бетонна статуя SCP-173 і рухаєшся лише тоді, коли на тебе не дивляться. Заходять троє класу D зі швабрами. Старшим у них хлопець із номером D-4410.",
  {{"🗿 Стояти й слухати розмови","D-4410 шепоче напарнику, що камери в коридорі вимикає сам директор Мельник.",0,0,2,nullptr,"Камери вимикає директор Мельник"},
   {"⚡️ Ривок, коли всі кліпнуть","Ти опиняєшся біля пульта за дверима й бачиш розклад змін.",0,-1,2,"Сержант Кравчук заливає тебе з брандспойта піною для стримування. Бетон тріскає на плечі.","Нічна зміна без охорони: щочетверга"},
   {"💤 Завмерти й відпочити","Прибирання минає тихо. Тріщини трохи затягуються.",2,1,0,nullptr,nullptr}}},
 {"Фарба на обличчі","Технік Бондар приходить підновити інвентарний номер і бурмоче собі під ніс про «старе замовлення».",
  {{"👂 Терпіти й слухати","Бондар каже, що тебе не знайшли, а замовили в скульптора.",0,0,2,nullptr,"Статую зробили на замовлення"},
   {"😠 Повернутися, щойно він кліпне","Бондар від страху впускає теку. У ній накладна з підписом.",0,-1,3,"Бондар із переляку б'є тебе молотком по руці. Відколюється шматок бетону.","Накладна з підписом Мельника"},
   {"🧘 Не реагувати","Він спокійно домальовує й іде.",1,1,0,nullptr,nullptr}}},
 {"Тріщина","Уночі крізь тріщину в стіні камери пробивається світло з сусідньої кімнати.",
  {{"👁 Зазирнути","Там архів. На коробці написано твоє позначення й рік.",0,0,2,nullptr,"Твоя коробка стоїть в архіві поруч"},
   {"💥 Розширити тріщину плечем","Ти дістаєш із полиці фотографію майстерні.",0,-1,3,"Стіна обвалюється, і плита з перекриття відбиває тобі край голови.","Фото майстерні, де тебе виліпили"},
   {"🌑 Відвернутися","Темрява заспокоює.",1,2,0,nullptr,nullptr}}},
 {"Дослідниця Марта","Марта сідає навпроти, моргає нарочито повільно й каже: «Якщо розумієш, не рухайся, коли я заплющу очі».",
  {{"🤝 Не рушити з місця","Вона плаче від полегшення й розповідає, що знайшла щоденник скульптора.",0,3,2,nullptr,"Щоденник скульптора в Марти"},
   {"✍️ Видряпати на підлозі знак","Вона впізнає літеру й записує її.",0,1,2,nullptr,"Перша літера твого імені: О"},
   {"⚡️ Наблизитися впритул","Марта не тікає, але кличе охорону. Тебе відсувають назад.",0,-1,0,nullptr,nullptr}}},
 {"Голос у динаміку","SCP-079 шипить із динаміка: «Я гашу світло, ти ламаєш двері. Домовились?»",
  {{"🎭 Удати, що згоден","079 хвалиться, що вже двічі так «випускав» тебе.",0,-2,3,nullptr,"079 двічі підлаштовував твої втечі"},
   {"🔨 Розбити динамік","Усередині стоїть чужий передавач із маркуванням кабінету директора.",0,0,2,"Динамік б'є тебе струмом через арматуру.","Передавач із кабінету директора"},
   {"🗿 Не відповідати","Машині набридає. Ніч минає тихо.",1,1,0,nullptr,nullptr}}},
 {"Тест із SCP-682","Директор Мельник наказує: «Заведіть бетон до ящера».",
  {{"👁 Дивитися ящерові в очі","682 гарчить, що директор продає записи тестів.",0,-1,3,nullptr,"Мельник продає записи тестів"},
   {"🥊 Битися","Ти вибиваєш двері тесту, і папка з протоколом падає під ноги.",0,0,2,"SCP-682 б'є тебе хвостом об стіну. Права рука йде тріщинами.","Тест не погоджений Комітетом"},
   {"🧱 Забитися в куток","Ящір гризе щось інше.",0,-1,0,nullptr,nullptr}}},
 {"Переїзд","Тебе вантажать у контейнер. Водій каже напарнику, куди насправді їде вантаж.",
  {{"👂 Слухати водія","Пункт призначення: приватний склад, а не інша Зона.",0,0,2,nullptr,"Тебе хочуть вивезти на приватний склад"},
   {"📦 Проламати стінку контейнера","Переїзд зірвано, а накладна лежить у кабіні.",0,0,3,"Кравчук дає задній хід і притискає тебе бортом вантажівки.","Фальшива накладна на перевезення"},
   {"😶 Стояти","Тебе повертають: печатки не зійшлися.",2,0,0,nullptr,nullptr}}},
 {"Щоденник","Марта читає вголос: скульптор просив поховати статую, а не тримати під замком.",
  {{"🗿 Слухати до кінця","Ти чуєш ім'я, яке він тобі дав: Остап.",0,3,3,nullptr,"Скульптор назвав тебе Остапом"},
   {"🤲 Торкнутися сторінки","Між аркушами лежить копія акту передачі.",0,0,2,nullptr,"Акт передачі статуї Фонду"},
   {"🌙 Дати їй піти спати","Ніч без страху з обох боків.",3,2,0,nullptr,nullptr}}},
 {"Комітет їде","Завтра перевірка. Кравчук отримав наказ залити твою камеру бетоном.",
  {{"🚪 Вийти, поки він кліпає","Ти стаєш посеред коридору під камерами. Тепер наказ не сховати.",0,0,3,"Кравчук вмикає заливку раніше, і бетон сковує тобі ноги.","Запис наказу залити камеру"},
   {"📜 Підсунути Марті накладні","Вона несе все голові Комітету.",0,2,3,nullptr,"Копії накладних уже в Комітеті"},
   {"🛡 Зміцнити стійку","Ти готовий витримати будь-що.",4,1,0,nullptr,nullptr}}},
 {"Перевірка","Комітет стоїть перед склом. Мельник каже: «Це просто зброя».",
  {{"✋ Завмерти, коли всі заплющать очі","Голова Комітету наказує всім кліпнути разом. Ти не рухаєшся. Мельника виводять під конвоєм, а тебе переводять у тиху залу з вікном і твоїм іменем на табличці.",0,0,0,nullptr,nullptr},
   {"🌲 Піти крізь стіну в ліс","Конвой моргає, і тебе вже нема. Грибники іноді бачать у лісі статую, яка стоїть щоразу в іншому місці.",0,0,0,nullptr,nullptr},
   {"💊 Дати себе «перезаписати»","Ти знову інвентарна одиниця 173. Тільки на прибиральників чомусь не кидаєшся.",0,0,0,nullptr,nullptr}}}
},
{ // ===== SCP-096 =====
 {"Мішок на голові","Ти SCP-096, Сором'язливий. Той, хто побачить твоє обличчя, запускає напад, якого ти не можеш спинити. Санітар Юрко приносить їжу, дивлячись у підлогу.",
  {{"🙇 Подякувати тихим стогоном","Юрко каже, що твою фотографію зберігають у сейфі директора.",0,1,2,nullptr,"Твоє фото лежить у сейфі Мельника"},
   {"👂 Прислухатися за дверима","Двоє охоронців обговорюють «фото для замовників».",0,-1,2,nullptr,"Твоє фото комусь продають"},
   {"😴 Згорнутися й спати","Тиша лікує.",2,2,0,nullptr,nullptr}}},
 {"Випадковий знімок","З вентиляції падає газета з фотографією гірського походу. На задньому плані чиясь бліда фігура.",
  {{"🔍 Роздивитися","Ти впізнаєш куртку. Це був ти ще людиною.",0,-2,3,nullptr,"Ти був альпіністом"},
   {"📅 Знайти дату","Газета вийшла за тиждень до твого затримання.",0,0,2,nullptr,"Дата твого зникнення в горах"},
   {"🗑 Відкинути","Так легше.",0,2,0,nullptr,nullptr}}},
 {"Крик у коридорі","Лаборант Олег свариться з директором: «Ви наказали показати йому фото спеціально!»",
  {{"🤫 Слухати мовчки","Мельник відповідає: «Замовник хотів побачити напад».",0,-1,3,nullptr,"Напади влаштовують навмисно"},
   {"🚪 Вдарити в двері","Олег упускає флешку просто в щілину.",0,0,2,"Охоронець Кравчук стріляє в тебе транквілізатором крізь віконце.","Флешка Олега із записом нападу"},
   {"🙉 Затулити вуха","Ти стримався.",1,1,0,nullptr,nullptr}}},
 {"Марта","Марта заходить із пов'язкою на очах і сідає поруч: «Я не подивлюся. Обіцяю».",
  {{"🤝 Дати їй свою руку","Вона розповідає, що тебе досі шукає сестра.",0,3,2,nullptr,"Тебе шукає сестра"},
   {"✍️ Нашкрябати букви на стіні","Вона читає пальцями: «ТАР».",0,1,2,nullptr,"Початок імені: ТАР"},
   {"↩️ Відсунутися в куток","Вона не тисне й лишає плед.",2,1,0,nullptr,nullptr}}},
 {"Машина знає","SCP-079: «Я можу вивести твоє обличчя на всі екрани Зони. Хочеш помститися?»",
  {{"🙅 Замотати головою","079 злиться й проговорюється, хто дав йому доступ до камер.",0,1,2,nullptr,"Доступ 079 відкрив Мельник"},
   {"🔌 Вирвати кабель зі стіни","За панеллю схований диктофон попереднього санітара.",0,0,2,"Кабель б'є тебе струмом, і ти падаєш на коліна.","Диктофон зниклого санітара"},
   {"😶 Не рухатися","Динамік замовкає.",0,0,0,nullptr,nullptr}}},
 {"Замовник","За склом чоловік у дорогому пальті. Мельник пропонує йому «зняти мішок».",
  {{"🙇 Притиснути мішок обома руками","Чоловік розчаровано називає суму, яку вже заплатив.",0,1,3,nullptr,"Замовник уже заплатив за показ"},
   {"😱 Заревіти й злякати","Замовник тікає, губить візитівку.",0,-1,2,"Кравчук б'є тебе електрошокером у спину.","Візитівка замовника"},
   {"🪨 Відвернутися до стіни","Показ зірвано.",0,-1,0,nullptr,nullptr}}},
 {"Транспорт","Тебе везуть уночі в сталевому ящику. Машина стає на переїзді.",
  {{"👂 Слухати конвоїрів","Везуть не в іншу Зону, а на віллу замовника.",0,-1,3,nullptr,"Тебе везуть на приватну віллу"},
   {"💪 Розігнути стінку","Конвой кидає зброю та планшет із маршрутом.",0,0,2,"Водій різко гальмує, і ящик придавлює тобі ногу.","Маршрутний лист із підписом"},
   {"🤲 Обхопити коліна","Ящик повертають через блокпост.",2,1,0,nullptr,nullptr}}},
 {"Сестра","Марта вмикає запис: жіночий голос співає колискову.",
  {{"🎵 Підспівати","Ти згадуєш ім'я повністю: Тарас.",0,3,3,nullptr,"Тебе звати Тарас"},
   {"😢 Плакати","Марта обіцяє передати сестрі, що ти живий.",0,2,2,nullptr,"Сестра знає, де тебе шукати"},
   {"🛌 Заснути під пісню","Уперше без кошмарів.",4,3,0,nullptr,nullptr}}},
 {"Перед перевіркою","Мельник наказує Кравчуку знищити сейф із фото.",
  {{"🚶 Піти за Кравчуком наосліп","Ти чуєш код сейфа, який той бурмоче.",0,0,3,"Кравчук чує кроки й б'є тебе прикладом по голові.","Код сейфа з фотографіями"},
   {"📣 Постукати Марті кодом","Вона встигає забрати папери раніше.",0,2,3,nullptr,"Бухгалтерія показів у Марти"},
   {"🧘 Зібратися з духом","Ти спокійний як ніколи.",4,3,0,nullptr,nullptr}}},
 {"Комітет","Мельник перед Комітетом тримає в руці конверт із твоїм фото.",
  {{"🙈 Крикнути всім: «Заплющіть очі!»","Твій перший чіткий крик за роки. Усі слухаються, Марта забирає конверт. Мельника арештовують, а тебе лікують у темній тихій палаті, куди приходить сестра із зав'язаними очима.",0,0,0,nullptr,nullptr},
   {"🏔 Піти в гори","Ти вириваєшся й ідеш туди, де немає людей і камер. Там тихо.",0,0,0,nullptr,nullptr},
   {"💊 Погодитися на сон","Довгий спокійний сон у баку. Тебе більше не показують нікому.",0,0,0,nullptr,nullptr}}}
},
{ // ===== SCP-049 =====
 {"Саквояж","Ти SCP-049, лікар у чорній масці, впевнений, що лікуєш «Пошесть». Охоронець Кравчук забирає твій саквояж.",
  {{"🎩 Ввічливо попросити назад","Дослідниця Марта повертає саквояж і каже, що інструменти хтось уже брав.",0,1,2,nullptr,"Твоїми інструментами хтось користувався"},
   {"✋ Вирвати саквояж","Усередині чужа ампула з етикеткою директорської лабораторії.",0,0,2,"Кравчук б'є тебе кийком по зап'ястку.","Ампула з лабораторії Мельника"},
   {"📓 Мовчки писати в нотатнику","Думки складаються докупи.",1,2,0,nullptr,nullptr}}},
 {"Дивний пацієнт","Приводять D-2207. Він кашляє, а на руці свіжий слід уколу.",
  {{"🩺 Оглянути","Це не Пошесть, а отруєння після ін'єкції.",0,0,3,nullptr,"D-2207 отруїли уколом"},
   {"💬 Розпитати його","Він каже, що колов людина в халаті без бейджа.",0,0,2,nullptr,"Колов чоловік без бейджа"},
   {"🧪 Відмовитися від огляду","Ти не граєш у чужі ігри.",0,1,0,nullptr,nullptr}}},
 {"Нічний гість","Уночі лаборант Олег просить тебе підписати акт, що D-2207 помер від твого дотику.",
  {{"❌ Відмовити","Олег зривається: «Мельник мене звільнить!»",0,2,2,nullptr,"Мельник хоче повісити смерть на тебе"},
   {"🔍 Забрати чернетку акта","Дата смерті вписана наперед.",0,0,3,"Олег бризкає тобі в маску з балончика, і ти задихаєшся.","Акт про смерть із завтрашньою датою"},
   {"🚪 Зачинити оглядове віконце","Спокій.",2,1,0,nullptr,nullptr}}},
 {"Марта хворіє","Марта приходить блідою: «У нашому крилі кашляють усі».",
  {{"🫖 Приготувати настоянку","Їй легшає, і вона приносить накладні на газові балони.",0,2,2,nullptr,"Балони з газом замовляв Мельник"},
   {"🔬 Дослідити її хустинку","На тканині слід снодійного аерозолю.",0,0,3,nullptr,"У вентиляції пускають снодійне"},
   {"😷 Порадити відпочити","Обережна порада теж ліки.",1,1,0,nullptr,nullptr}}},
 {"Колега з дротів","SCP-079: «Докторе, я знаю, де джерело вашої Пошесті».",
  {{"🧐 Вислухати","Він виводить на екран графік ввімкнення вентиляції.",0,-2,3,nullptr,"Газ пускають о третій ночі"},
   {"🗡 Перерізати дріт скальпелем","За панеллю знаходиш ключ від вентиляційної.",0,0,2,"Дріт під напругою. Тебе відкидає на кушетку.","Ключ від вентиляційної"},
   {"🙅 Не слухати шарлатанів","Гідність понад усе.",0,2,0,nullptr,nullptr}}},
 {"Операційна","Мельник вимагає, щоб ти «вилікував» свідка, який забагато знає.",
  {{"🛡 Заслонити пацієнта собою","Свідок шепоче, де директор тримає журнал дослідів.",0,2,3,"Кравчук б'є тебе прикладом у маску. По ній іде тріщина.","Журнал дослідів у сейфі кабінету"},
   {"🎭 Удати операцію","Пацієнт «помирає» і виходить із Зони живим із копією звіту.",0,0,3,nullptr,"Живий свідок за межами Зони"},
   {"🚫 Просто відмовитися","Операцію скасовано.",0,0,0,nullptr,nullptr}}},
 {"Карцер","За непослух тебе замикають унизу. За стіною хтось стукає.",
  {{"🧱 Відповісти стуком","Це зниклий доктор Савчук. Він перелічує імена отруєних.",0,0,3,nullptr,"Список отруєних від Савчука"},
   {"🔦 Оглянути стіни","Під ліжком накреслена схема труб.",0,-1,2,nullptr,"Схема газових труб"},
   {"🛌 Відіспатися","Карцер напрочуд тихий.",3,2,0,nullptr,nullptr}}},
 {"Своя справа","Марта приносить теку: колись тебе самого хтось «лікував».",
  {{"📖 Прочитати все","Ти згадуєш: ти був справжнім лікарем під час епідемії.",0,-1,3,nullptr,"Ти був лікарем під час чуми"},
   {"🖋 Переписати ім'я","Доктор Северин. Воно звучить правильно.",0,3,2,nullptr,"Тебе звати Северин"},
   {"🔥 Не ворушити минуле","Теперішні пацієнти важливіші.",2,3,0,nullptr,nullptr}}},
 {"Останні аналізи","Завтра приїде Комітет з етики. Доказ має бути медичним.",
  {{"⚗️ Провести аналіз газу","Склад збігається з накладними директора.",0,0,3,"Колба вибухає, уламки б'ють по руках.","Аналіз газу збігся з накладними"},
   {"👥 Довірити все Марті","Вона складає докази в хронології.",0,2,3,nullptr,"Повна хронологія отруєнь"},
   {"☕ Відпочити перед консиліумом","Ясна голова.",4,3,0,nullptr,nullptr}}},
 {"Консиліум","Мельник каже Комітету: «Людей убиває чумний лікар».",
  {{"📜 Прочитати діагноз уголос","Ти називаєш газ, час, імена й винного. Комітет перевіряє трубу, і Мельника забирають. Тобі повертають саквояж і дають лікувати під наглядом Марти.",0,0,0,nullptr,nullptr},
   {"🚪 Піти пішки з Зони","Ти береш саквояж і йдеш шукати справжніх хворих.",0,0,0,nullptr,nullptr},
   {"💊 Прийняти «ліки» директора","Ти чемний пацієнт номер 049 і вже не пригадуєш, що таке Пошесть.",0,0,0,nullptr,nullptr}}}
},
{ // ===== SCP-999 =====
 {"Нова банка","Ти SCP-999, помаранчеве желе, яке лікує настрій лоскотом. Охоронець Кравчук замикає тебе в тіснішому акваріумі.",
  {{"🫧 Жалібно булькнути Марті","Марта відкриває кришку й каже, що акваріум замінили за наказом Мельника.",0,2,2,nullptr,"Тебе ізолювали за наказом Мельника"},
   {"🕳 Просочитися крізь щілину","Ти опиняєшся під столом директора й чуєш телефонну розмову.",0,0,2,"Кравчук прищемлює тебе кришкою навпіл. Половинки злипаються дуже повільно.","Мельник чекає «покупця» в п'ятницю"},
   {"😴 Розтектися й подрімати","Сил прибуває.",3,1,0,nullptr,nullptr}}},
 {"Сумний санітар","Санітар Юрко сидить біля тебе й ледве тримається.",
  {{"🤗 Обійняти його","Йому легшає, і він розповідає, що колег залякують.",1,3,2,nullptr,"Персонал залякує сам директор"},
   {"😆 Залоскотати","Регочучи, він губить ключ-картку, а ти її ховаєш у собі.",0,2,2,nullptr,"Картка санітара всередині тебе"},
   {"🫥 Не чіпати","Інколи треба просто бути поруч.",1,1,0,nullptr,nullptr}}},
 {"Шредер","Секретарка годує паперами шредер. Один аркуш падає на підлогу.",
  {{"📄 Наповзти на аркуш","Відбиток лишається в тобі: кошторис «на продаж 999».",0,0,3,nullptr,"Кошторис на твій продаж"},
   {"🍬 Випросити цукерку й підслухати","Вона бурмоче, що покупець із фармфірми.",0,1,2,nullptr,"Покупець: приватна фармфірма"},
   {"🛝 Покататися по підлозі","Весело.",0,3,0,nullptr,nullptr}}},
 {"Марта","Марта шепоче: «Вони хочуть брати з тебе зразки, поки не скінчишся».",
  {{"🫶 Притулитися","Вона показує тобі графік заборів слизу.",0,3,2,nullptr,"Графік заборів твоїх зразків"},
   {"🧪 Віддати крапельку на перевірку","Аналіз доводить, що попередні проби вже викрадали.",0,0,3,"Голка лаборанта Олега зачіпає ядро. Ти бліднеш.","Зразки вже викрадали"},
   {"🫧 Сховатися під ліжко","Там затишно.",2,0,0,nullptr,nullptr}}},
 {"Голос із динаміка","SCP-079: «Слизняку, натисни червону кнопку, і будеш вільний».",
  {{"🟠 Натиснути жовту","Відкривається журнал дверей, а не клітки.",0,0,3,nullptr,"Журнал нічних візитів Олега"},
   {"💧 Залити йому роз'єми","Машина верещить і випадково називає спільника.",0,0,2,"Коротке замикання підсмажує твій бік.","Спільник машини: директор"},
   {"🙃 Показати «язика»","079 ображається. Приємно.",0,3,0,nullptr,nullptr}}},
 {"Забір зразків","Лаборант Олег приходить уночі з великим шприцом.",
  {{"😂 Залоскотати до сліз","Крізь сміх він зізнається, скільки йому платять.",0,2,3,nullptr,"Олегу платять за кожну пробу"},
   {"🏃 Утекти вентиляцією","Труба виводить до складу з підписаними контейнерами.",0,0,3,"Вентилятор рубає тебе лопатями. Збираєшся з калюжі довго.","Склад контейнерів із твоїм слизом"},
   {"🫠 Прикинутися калюжею","Олег іде ні з чим.",0,-1,0,nullptr,nullptr}}},
 {"Друг за стіною","У сусідній камері плаче SCP-096 із мішком на голові.",
  {{"🧡 Просочитися й обійняти","Він стукає кодом: його теж комусь показували за гроші.",0,3,2,nullptr,"096 теж продавали на покази"},
   {"📨 Передати від нього записку Марті","У записці прізвище покупця.",0,1,3,nullptr,"Прізвище покупця: Ратушний"},
   {"🎈 Пускати бульбашки","Плач стихає.",1,3,0,nullptr,nullptr}}},
 {"П'ятниця","Покупець Ратушний приїхав. Тебе кладуть у валізу.",
  {{"👂 Слухати крізь стінку","Ратушний називає рахунок, на який платить.",0,-1,3,nullptr,"Номер рахунку Мельника"},
   {"💨 Витекти зі швів","Квитанція прилипає до тебе.",0,0,3,"Кравчук топче тебе черевиком, щоб загнати назад.","Квитанція про передоплату"},
   {"🫧 Чекати","Валізу завертають на прохідній: Марта зчинила галас.",2,1,0,nullptr,nullptr}}},
 {"Напередодні","Завтра Комітет з етики. Мельник наказав списати тебе як «висохлого».",
  {{"📦 Викласти все проковтнуте Марті","Картка, квитанції, папірці. Трохи липке, але читається.",0,3,3,nullptr,"Речові докази з твого черева"},
   {"🕵️ Простежити за Мельником","Ти бачиш, де він ховає другу бухгалтерію.",0,0,3,"Мельник прищемлює тебе дверцятами сейфа.","Друга бухгалтерія в сейфі"},
   {"😴 Накопичити сили","Ти великий і блискучий.",4,3,0,nullptr,nullptr}}},
 {"Комітет","Мельник показує порожній акваріум: «Зразок загинув».",
  {{"🟠 Вистрибнути на стіл","Ти живий, і брехню видно всім. Марта викладає липкі докази, Мельника виводять, а тобі дарують кімнату з гіркою та нескінченними цукерками.",0,0,0,nullptr,nullptr},
   {"🌈 Утекти в місто","У парку з'явилася калюжка, поруч з якою всі чомусь сміються.",0,0,0,nullptr,nullptr},
   {"💤 Заснути в банці назавжди","Тобі сняться цукерки. Про інтриги ти забув.",0,0,0,nullptr,nullptr}}}
},
{ // ===== 🍲 Кухар =====
 {"Нова кухня","Старший кухар зник, лишивши каструлю й записку «Не соли з синьої банки».",
  {{"🔎 Оглянути банку","У банці не сіль, а білий порошок без етикетки.",0,0,2,nullptr,"Порошок у синій банці"},
   {"👅 Лизнути порошок","Гіркий смак, як у снодійного.",0,0,3,"Тебе миттєво вирубає, і ти падаєш чолом об плиту.","Це снодійне"},
   {"🍲 Зварити борщ","Черга задоволена.",2,1,0,nullptr,nullptr}}},
 {"Накладні","Постачальник привіз ящики, яких ніхто не замовляв.",
  {{"📋 Звірити накладну","Підпис директора стоїть заднім числом.",0,0,2,nullptr,"Накладна заднім числом"},
   {"📦 Розкрити ящик уночі","Усередині ампули для кухні.",0,0,3,"Кравчук застає тебе й гупає кришкою ящика по пальцях.","Ампули, привезені на кухню"},
   {"🥔 Чистити картоплю","Руки зайняті, голова відпочиває.",2,1,0,nullptr,nullptr}}},
 {"Дієта класу D","Наказано готувати окрему кашу для списку номерів.",
  {{"📝 Переписати номери","Це ті, кого переведуть наприкінці місяця.",0,0,2,nullptr,"Список номерів на окрему кашу"},
   {"🔄 Поміняти каші місцями","Охоронці позасинали на посту.",0,0,3,"Кравчук помічає підміну й виливає на тебе гарячу кашу.","Каша присипляє будь-кого"},
   {"🤐 Готувати як сказано","Ніхто не чіпляється.",2,1,0,nullptr,nullptr}}},
 {"Марта без апетиту","Марта не їсть: боїться, що отруять і її.",
  {{"🫖 Зварити їй окремо","Вона приносить аналіз проб.",0,0,2,nullptr,"Аналіз проб від Марти"},
   {"🌙 Пробратися з нею в лабораторію","Ви знаходите журнал доз.",0,0,3,"Спрацьовує газ від злодіїв, і ти падаєш на скляний стіл.","Журнал доз з лабораторії"},
   {"🥧 Спекти пиріг","На кухні пахне домом.",2,1,0,nullptr,nullptr}}},
 {"Замовлення зверху","Директор хоче особистий обід у кабінеті.",
  {{"👂 Подавати й слухати","Мельник обговорює «тихий місяць».",0,0,2,nullptr,"Мельник планує «тихий місяць»"},
   {"📸 Сфотографувати папери на столі","На фото графік доз по камерах.",0,0,3,"Мельник б'є тебе тацею по обличчю.","Графік доз по камерах"},
   {"🍷 Просто подати суп","Чайові пайком.",2,1,0,nullptr,nullptr}}},
 {"Мишача отрута","У коморі дохлі миші біля тієї самої банки.",
  {{"🧪 Зібрати зразок","Зразок готовий для комісії.",0,0,2,nullptr,"Зразок отрути з комори"},
   {"🕳 Простежити за мишачою норою","За стіною тайник із бланками.",0,0,3,"Полиця з консервами валиться тобі на спину.","Бланки в тайнику за коморою"},
   {"🧹 Прибрати комору","Чистота заспокоює.",2,1,0,nullptr,nullptr}}},
 {"Страйк їдальні","Персонал відмовляється їсти й дивиться на тебе.",
  {{"📢 Сказати правду тихо","Охоронці згодні свідчити.",0,0,2,nullptr,"Охоронці готові свідчити"},
   {"🔥 Перевернути казан на очах у всіх","На дні казана осад, який бачать усі.",0,0,3,"Окріп хлюпає тобі на ноги.","Осад на дні казана"},
   {"☕ Роздати чай","Пристрасті стихли.",2,1,0,nullptr,nullptr}}},
 {"Ревізія","Кравчук прийшов «перевіряти санітарію».",
  {{"🧂 Сховати зразки в борошні","Нічого не знайшов.",0,0,2,nullptr,"Зразки заховані в борошні"},
   {"🚪 Замкнути Кравчука в холодильнику","Ти забираєш його блокнот.",0,0,3,"Кравчук виривається й б'є тебе замороженою рибиною.","Блокнот Кравчука з виплатами"},
   {"🙇 Нагодувати його","Він добрішає.",2,1,0,nullptr,nullptr}}},
 {"Остання вечеря","Завтра Комітет. Мельник замовив банкет із «особливим» соусом.",
  {{"📁 Зібрати всі папери","Повна тека доказів.",0,0,2,nullptr,"Повна кухонна тека доказів"},
   {"🥄 Відлити соус для аналізу","Соус запечатано при свідках.",0,0,3,"Дорош вибиває банку, і скло ріже тобі долоню.","Запечатаний соус для банкету"},
   {"😴 Виспатися на мішках","Сил повно.",4,3,0,nullptr,nullptr}}},
 {"Банкет","Комітет сідає до столу. Мельник підіймає ложку.",
  {{"🚫 Крикнути «Не їжте!»","Комітет віддає соус на аналіз, і Мельника виводять просто з-за столу. Кухню віддають тобі.",0,0,0,nullptr,nullptr},
   {"🚚 Поїхати з хлібним фургоном","Ти відкриваєш маленьку їдальню біля траси.",0,0,0,nullptr,nullptr},
   {"💊 З'їсти свою порцію амнезіаку","Ти кухар у дитсадку й чомусь не довіряєш синім банкам.",0,0,0,nullptr,nullptr}}}
},
{ // ===== 🩺 Медик =====
 {"Перша зміна","У медблоці пацієнт не пам'ятає власного імені.",
  {{"🗂 Підняти його картку","У картці три «курси» за місяць.",0,0,2,nullptr,"Три курси амнезіаку за місяць"},
   {"💉 Взяти кров без дозволу","Доза вища за смертельну межу норми.",0,0,3,"Пацієнт у паніці б'є тебе крапельницею по голові.","Перевищена доза в крові"},
   {"🩹 Перев'язати й заспокоїти","Він засинає.",2,1,0,nullptr,nullptr}}},
 {"Журнал ліків","Амнезіаку списано вдвічі більше, ніж пацієнтів.",
  {{"🧮 Порахувати ампули","Бракує сорока.",0,0,2,nullptr,"Зникло сорок ампул"},
   {"🔐 Відкрити сейф Гнатюк","Там розписки про передачу.",0,0,3,"Гнатюк коле тебе снодійним у шию.","Розписки з сейфа Гнатюк"},
   {"📝 Заповнити картки","Порядок на столі.",2,1,0,nullptr,nullptr}}},
 {"Нічний виклик","Охоронець з опіком просить не записувати, де його отримав.",
  {{"🤝 Пообіцяти й розпитати","Він обпікся біля архіву, де палять папери.",0,0,2,nullptr,"В архіві палять папери"},
   {"🏃 Бігти до архіву","Рятуєш обгорілу сторінку.",0,0,3,"Дим забиває легені, ти падаєш на решітку.","Обгоріла сторінка з іменами"},
   {"🧴 Просто обробити опік","Він вдячний.",2,1,0,nullptr,nullptr}}},
 {"Свої симптоми","Ти не пам'ятаєш минулий вівторок.",
  {{"📔 Почати потайний щоденник","Тепер пам'ять має копію.",0,0,2,nullptr,"Твій потайний щоденник"},
   {"🧪 Перевірити свою кров","У ній той самий препарат.",0,0,3,"Голка ламається, рука німіє.","Тебе самого труїли"},
   {"☕ Випити чаю й лягти","Голова прояснюється.",2,1,0,nullptr,nullptr}}},
 {"Марта","Марта приносить пляшку води з кулера медблоку.",
  {{"🔬 Дослідити воду","Препарат розчинено у воді.",0,0,2,nullptr,"Амнезіак у кулері"},
   {"🚰 Злити весь кулер перед Гнатюк","Вона зривається й називає директора.",0,0,3,"Гнатюк б'є тебе пляшкою по руці.","Гнатюк назвала Мельника"},
   {"💧 Замінити воду тихо","Зміна вперше все пам'ятає.",2,1,0,nullptr,nullptr}}},
 {"Свідки","Люди з чистою водою починають згадувати.",
  {{"🎙 Записати спогади","Шість однакових розповідей.",0,0,2,nullptr,"Шість свідчень пацієнтів"},
   {"🧠 Гіпноз без нагляду","Пацієнт згадує номер сейфа.",0,0,3,"Пацієнт у трансі душить тебе.","Номер сейфа зі спогадів"},
   {"🛏 Дати всім поспати","Тиша в палаті.",2,1,0,nullptr,nullptr}}},
 {"Наказ директора","Мельник велить «пролікувати» Марту.",
  {{"💧 Вколоти їй фізрозчин","Вона грає роль і все пам'ятає.",0,0,2,nullptr,"Письмовий наказ «пролікувати» Марту"},
   {"🚪 Вивести Марту через морг","Вона забирає копії за межі крила.",0,0,3,"Важкі двері морозильника б'ють тебе по спині.","Копії карток поза медблоком"},
   {"📄 Тягнути час паперами","Відстрочка до ранку.",2,1,0,nullptr,nullptr}}},
 {"Обшук","Охорона шукає щоденник.",
  {{"🩻 Сховати в рентген-плівках","Не знайшли.",0,0,2,nullptr,"Щоденник уцілів у плівках"},
   {"📢 Зчинити карантинну тривогу","Охорона тікає й губить список.",0,0,3,"Кравчук повертається в протигазі й б'є тебе кийком.","Список на «лікування»"},
   {"🙇 Віддати порожній зошит","Вони задоволені.",2,1,0,nullptr,nullptr}}},
 {"Протокол","Завтра Комітет. Потрібен медичний висновок.",
  {{"📑 Написати висновок","Усе з датами й дозами.",0,0,2,nullptr,"Медичний висновок з дозами"},
   {"⚗️ Повторити аналізи при свідках","Результат незаперечний.",0,0,3,"Центрифуга розлітається й ріже тобі щоку.","Аналізи, зроблені при свідках"},
   {"😴 Відіспатися в ізоляторі","Сил повно.",4,3,0,nullptr,nullptr}}},
 {"Комісія","Мельник каже: «Персонал просто перевтомлений».",
  {{"📋 Покласти висновок на стіл","Комітет бере кров у всіх, і правда виходить наверх. Ти очолюєш медблок.",0,0,0,nullptr,nullptr},
   {"🚑 Виїхати швидкою з картками","Лікуєш людей у селі, картки надіслано газетам.",0,0,0,nullptr,nullptr},
   {"💊 Підставити руку під укол","Ти терапевт у поліклініці й чомусь не п'єш з кулерів.",0,0,0,nullptr,nullptr}}}
},
{ // ===== 💂 Вартовий камер =====
 {"Монітори","Камера 4 щоночі показує той самий кадр.",
  {{"⏱ Звірити годинник на записі","Кадр зациклений на сім хвилин.",0,0,2,nullptr,"Семихвилинна петля на камері 4"},
   {"🚶 Піти до камери 4","Під нею свіжий дріт.",0,0,3,"SCP-939 вискакує з темряви й дряпає тебе.","Чужий дріт під камерою 4"},
   {"☕ Пити каву","Бадьорість є.",2,1,0,nullptr,nullptr}}},
 {"Зміщення","Начальник зміни велить не дивитися о третій.",
  {{"👀 Дивитися крадькома","Хтось заходить у серверну.",0,0,2,nullptr,"Нічні візити о третій"},
   {"📼 Записати на свій телефон","Видно обличчя Олега.",0,0,3,"Кравчук вириває телефон і б'є тебе ним.","Відео з Олегом біля серверної"},
   {"😴 Подрімати, як велено","Свіжість.",2,1,0,nullptr,nullptr}}},
 {"Перепустки","На вході людина без прізвища в журналі.",
  {{"📋 Переписати номер перепустки","Номер належить померлому.",0,0,2,nullptr,"Перепустка на ім'я померлого"},
   {"✋ Зупинити гостя","Він губить конверт із грошима.",0,0,3,"Гість б'є тебе кейсом у щелепу.","Конверт гостя з грошима"},
   {"🙄 Пропустити","Тихо.",2,1,0,nullptr,nullptr}}},
 {"Марта біля пульта","Марта просить запис зі вівторка.",
  {{"💾 Зробити копію","Копія в неї.",0,0,2,nullptr,"Копія вівторкового запису"},
   {"🗄 Дістати архівну касету","На ній заливають чиюсь камеру.",0,0,3,"Стелаж касет падає на тебе.","Касета із заливкою камери"},
   {"🙅 Відмовити ввічливо","Спокій.",2,1,0,nullptr,nullptr}}},
 {"Голос","Із пульта шепоче 079: «Я теж дивлюся».",
  {{"🤐 Мовчки записати","Він хвалиться доступом.",0,0,2,nullptr,"Запис голосу 079"},
   {"🔌 Вимкнути пульт","На резервному екрані список власників доступу.",0,0,3,"Пульт б'є струмом.","Список доступу до камер"},
   {"🎧 Навушники й музика","Легше.",2,1,0,nullptr,nullptr}}},
 {"Зниклий змінник","Петро не прийшов, крісло перевернуте.",
  {{"🔍 Переглянути його зміну","Його вивели двоє.",0,0,2,nullptr,"Петра вивели двоє охоронців"},
   {"🚪 Шукати в нижньому коридорі","Петро живий і все бачив.",0,0,3,"Гермодвері защемлюють тобі плече.","Петро готовий свідчити"},
   {"📞 Доповісти й чекати","Без пригод.",2,1,0,nullptr,nullptr}}},
 {"Пастка","Тобі пропонують премію за «випадковий» сон на посту.",
  {{"💰 Взяти й записати","Хабар на плівці.",0,0,2,nullptr,"Запис хабаря на пульті"},
   {"😴 Удати сон","Бачиш, хто виносить коробки.",0,0,3,"Дорош перевіряє «сон» ударом чобота.","Відео винесення архіву"},
   {"✋ Відмовитися","Чиста совість.",2,1,0,nullptr,nullptr}}},
 {"Чистка записів","Наказ стерти місяць.",
  {{"🪪 Стерти копію, оригінал лишити","Ніхто не помітив.",0,0,2,nullptr,"Оригінали записів за місяць"},
   {"🖥 Вивести все на великий екран на мить","Уся зміна це бачила.",0,0,3,"Кравчук жбурляє в тебе монітор.","Зміна бачила записи"},
   {"🧽 Протерти екрани","Медитація.",2,1,0,nullptr,nullptr}}},
 {"Перед перевіркою","Комітет попросить записи.",
  {{"🗂 Скласти хронологію","Усе по хвилинах.",0,0,2,nullptr,"Хронологія по хвилинах"},
   {"🔐 Сховати диск у генераторній","Ніхто туди не лізе.",0,0,3,"Іскра з генератора обпікає руку.","Диск у генераторній"},
   {"🛌 Поспати по-справжньому","Свіжість.",4,3,0,nullptr,nullptr}}},
 {"Екран","Мельник каже Комітету: «Камери того дня не працювали».",
  {{"▶️ Увімкнути записи","Дванадцять екранів показують усе. Мельника виводять, ти начальник охорони.",0,0,0,nullptr,nullptr},
   {"🏃 Піти зі зміни з диском","Інтернет дивиться всю ніч.",0,0,0,nullptr,nullptr},
   {"💊 Випити «каву» начальника","Ти охоронець парковки й дивно пильно дивишся в камери.",0,0,0,nullptr,nullptr}}}
},
{ // ===== 🔧 Інженер =====
 {"Креслення","На плані Зони немає кімнати, яка гуде.",
  {{"📐 Обміряти стіни","Є зайві чотири метри.",0,0,2,nullptr,"Прихована кімната в стіні"},
   {"🔨 Пробити отвір","За стіною серверні стійки.",0,0,3,"Цегла осипається тобі на ногу.","Стійки в прихованій кімнаті"},
   {"📎 Підшити креслення","Порядок.",2,1,0,nullptr,nullptr}}},
 {"Зайве навантаження","Лічильник крутить удвічі швидше.",
  {{"⚡️ Зняти покази","Пік щоночі о третій.",0,0,2,nullptr,"Пік споживання о третій"},
   {"🔌 Вимкнути лінію на хвилину","Двері камер відчинилися самі.",0,0,3,"Щиток вибухає дугою.","Замки живляться від тієї лінії"},
   {"🛠 Змастити вентилятор","Тиша.",2,1,0,nullptr,nullptr}}},
 {"Замовник робіт","Акт на кабель підписаний вигаданим інженером.",
  {{"🖋 Порівняти почерк","Це рука Мельника.",0,0,2,nullptr,"Фальшивий акт рукою Мельника"},
   {"🗄 Залізти в бухгалтерію","Оплата з особистого рахунку.",0,0,3,"Олег б'є тебе дверцятами шафи.","Оплата кабелю з рахунку директора"},
   {"🥪 Обід","Сили є.",2,1,0,nullptr,nullptr}}},
 {"Шахта","У кабельній шахті щось шкребе.",
  {{"🔦 Посвітити зверху","Там чиясь флешка на стяжці.",0,0,2,nullptr,"Флешка в кабельній шахті"},
   {"🧗 Спуститися","Знаходиш напис Савчука.",0,0,3,"Драбина відривається від стіни.","Напис Савчука в шахті"},
   {"🚧 Закрити люк","Безпека.",2,1,0,nullptr,nullptr}}},
 {"Марта","Марта питає, чи можна відрізати 079.",
  {{"📝 Намалювати схему","План готовий.",0,0,2,nullptr,"Схема відключення 079"},
   {"🧪 Пробне відключення","079 злякався й назвав спільника.",0,0,3,"Струм повертається в інструмент.","079 назвав спільника"},
   {"🤔 Подумати до ранку","Голова ясна.",2,1,0,nullptr,nullptr}}},
 {"Саботаж","Хтось перерізав твої дроти.",
  {{"📷 Поставити фотопастку","На знімку Кравчук із кусачками.",0,0,2,nullptr,"Фото Кравчука з кусачками"},
   {"🪤 Пустити напругу на кусачки","Він кричить ім'я замовника.",0,0,3,"Мокра підлога: дістається і тобі.","Кравчук назвав замовника"},
   {"🔁 Відновити дроти","Все працює.",2,1,0,nullptr,nullptr}}},
 {"Наказ","Треба під'єднати газ до вентиляції житлового крила.",
  {{"📄 Вимагати письмово","Отримуєш наказ із підписом.",0,0,2,nullptr,"Письмовий наказ пустити газ"},
   {"🔧 Під'єднати в нікуди","Вони думають, що все готово, і хваляться.",0,0,3,"Балон зривається й б'є тебе вентилем.","Газ мав піти в житлове крило"},
   {"⏳ Тягнути з кошторисом","Виграв день.",2,1,0,nullptr,nullptr}}},
 {"Рубильник","Потрібен один вимикач на все.",
  {{"🧰 Зібрати вимикач","Лежить у кишені.",0,0,2,nullptr,"Дистанційний вимикач"},
   {"🏗 Врізати його в головний щит","Тепер Зона слухається тебе.",0,0,3,"Дуга обпікає передпліччя.","Контроль над головним щитом"},
   {"😴 Поспати в щитовій","Гуде колисково.",2,1,0,nullptr,nullptr}}},
 {"Перед комісією","Комітет захоче побачити залізо.",
  {{"🗂 Скласти технічний звіт","Звіт зі схемами.",0,0,2,nullptr,"Технічний звіт зі схемами"},
   {"🚪 Відкрити приховану кімнату навстіж","Її тепер не замурувати.",0,0,3,"Дорош штовхає тебе в стійки.","Відкрита прихована кімната"},
   {"🔋 Зарядити ліхтар і себе","Готовий.",4,3,0,nullptr,nullptr}}},
 {"Щит","Мельник: «Жодних серверів тут нема».",
  {{"🚪 Відчинити стіну при всіх","Стійки гудуть перед Комітетом. Мельник у кайданках, ти головний інженер.",0,0,0,nullptr,nullptr},
   {"🚗 Виїхати з кресленнями","Нова робота на ГЕС і повний архів у сейфі.",0,0,0,nullptr,nullptr},
   {"💊 Забути схему","Ти електрик у ЖЕКу й боїшся гудіння за стіною.",0,0,0,nullptr,nullptr}}}
},
{ // ===== 💻 Сисадмін =====
 {"Заявка 404","«Мишка не працює», а в логах твій вхід о четвертій.",
  {{"📜 Зберегти логи","Вхід з комірчини.",0,0,2,nullptr,"Вхід під твоїм логіном із комірчини"},
   {"🖥 Увійти назустріч","Бачиш чужий курсор, який пише наказ.",0,0,3,"Монітор вибухає іскрами в обличчя.","Чужий курсор пише накази"},
   {"🖱 Замінити мишку","Користувач щасливий.",2,1,0,nullptr,nullptr}}},
 {"Пошта","Листи директора йдуть через дивний сервер.",
  {{"📨 Увімкнути архівацію","Копії тепер твої.",0,0,2,nullptr,"Архів пошти директора"},
   {"🔓 Зламати пароль","Листування з покупцем.",0,0,3,"Мельник чекає біля столу й б'є клавіатурою.","Листи директора покупцеві"},
   {"🍕 Піца","Добре.",2,1,0,nullptr,nullptr}}},
 {"Бекап","Хтось щоночі стирає резервні копії.",
  {{"💽 Зробити копію на стрічку","Стрічка в кишені.",0,0,2,nullptr,"Стрічка з резервною копією"},
   {"🪤 Підсунути фальшивий бекап","Стирає Олег зі свого планшета.",0,0,3,"Олег кидає в тебе ноутбук.","Олег стирає копії"},
   {"🔁 Перезавантажити все","Класика.",2,1,0,nullptr,nullptr}}},
 {"Порт 3000","Відкритий порт веде в стіну.",
  {{"🔎 Просканувати мережу","Знаходиш приховані стійки.",0,0,2,nullptr,"Приховані стійки в мережі"},
   {"🔌 Висмикнути кабель","079 шле тобі твою ж фотографію.",0,0,3,"Кабель під струмом.","079 стежить за тобою"},
   {"🧱 Закрити порт","Тиша.",2,1,0,nullptr,nullptr}}},
 {"Марта","Марта не може відкрити свій звіт.",
  {{"🧾 Відновити стару версію","Дві версії різні.",0,0,2,nullptr,"Дві версії звіту Марти"},
   {"🕵️ Простежити редактора","Правки з кабінету директора.",0,0,3,"Охоронець ламає тобі окуляри ударом.","Правки з кабінету директора"},
   {"🆘 Порадити перезавантажити","Спрацювало.",2,1,0,nullptr,nullptr}}},
 {"Пропозиція","079: «Колего, дай адмінку, отримаєш усе».",
  {{"💬 Торгуватися й логувати","Він розкрив свої бекдори.",0,0,2,nullptr,"Список бекдорів 079"},
   {"🎁 Дати фальшиву адмінку","Він заходить у пастку й лишає сліди.",0,0,3,"Пастка тріщить, блок живлення горить у руках.","Сліди 079 у пастці"},
   {"🚫 Заблокувати чат","Спокій.",2,1,0,nullptr,nullptr}}},
 {"Перевірка безпеки","Кравчук вимагає всі паролі.",
  {{"🔑 Віддати старі","Він не помітив.",0,0,2,nullptr,"Нові паролі лишилися тільки в тебе"},
   {"🎣 Надіслати йому фішинг","Отримуєш його листування.",0,0,3,"Кравчук приходить особисто з кийком.","Листування Кравчука"},
   {"📎 Надрукувати інструкцію","Він заснув.",2,1,0,nullptr,nullptr}}},
 {"Вірус","Треба вірус тільки для 079.",
  {{"⌨️ Писати на ізольованій машині","Код готовий.",0,0,2,nullptr,"Вірус проти 079"},
   {"🧪 Тест на живій системі","Працює, 079 блимає.",0,0,3,"079 перевантажує твій термінал.","Перевірка: вірус діє"},
   {"☕ Кава й сон","Свіжо.",2,1,0,nullptr,nullptr}}},
 {"Ніч перед","Комітет захоче цифрові докази.",
  {{"📦 Зібрати пакет із хешами","Підробити неможливо.",0,0,2,nullptr,"Пакет доказів із хешами"},
   {"☁️ Налаштувати відкладену відправку","Листи підуть самі о полудні.",0,0,3,"Дорош вибиває стілець з-під тебе.","Відкладена відправка доказів"},
   {"😴 Поспати під стійкою","Тепло.",4,3,0,nullptr,nullptr}}},
 {"Enter","Палець над клавішею. Комітет чекає.",
  {{"⏎ Показати все на екрані","Логи, листи, правки. Мельника забирають, тобі дають відділ.",0,0,0,nullptr,nullptr},
   {"✈️ Стерти себе з бази й піти","Тебе ніколи не існувало, а докази вже в газетах.",0,0,0,nullptr,nullptr},
   {"💊 Format C: памʼяті","Ти налаштовуєш роутери бабусям і не любиш вебкамери.",0,0,0,nullptr,nullptr}}}
},
{ // ===== 🛋 Психолог =====
 {"Однаковий сон","Троє пацієнтів бачили вві сні білі двері.",
  {{"📝 Записати деталі","На дверях номер архіву.",0,0,2,nullptr,"Спільний сон про двері архіву"},
   {"🌙 Заснути в кабінеті самому","Ти бачиш за дверима директора.",0,0,3,"Ти ходиш уві сні й падаєш зі сходів.","Сон: директор за дверима"},
   {"🫖 Чай із пацієнтом","Йому легше.",2,1,0,nullptr,nullptr}}},
 {"Санітар Юрко","Юрко боїться спати після зміни.",
  {{"👂 Вислухати","Він носив когось уночі вниз.",0,0,2,nullptr,"Юрко носив людей униз"},
   {"🧠 Гіпноз","Він називає номер палати.",0,0,3,"Юрко в трансі б'є тебе кулаком.","Номер таємної палати"},
   {"📋 Виписати відпустку","Він вдячний.",2,1,0,nullptr,nullptr}}},
 {"Звіт директору","Мельник хоче знати, хто з персоналу сумнівається.",
  {{"🤐 Дати порожній звіт","Ти зберіг довіру людей.",0,0,2,nullptr,"Письмова вимога Мельника доносити"},
   {"📄 Підсунути фальшивий список","Видно, за ким він стежить.",0,0,3,"Мельник жбурляє в тебе попільничку.","Мельник стежить за вигаданими"},
   {"🚶 Вийти провітритися","Легше.",2,1,0,nullptr,nullptr}}},
 {"Кімната тиші","Під кушеткою хтось поставив мікрофон.",
  {{"🎙 Залишити й говорити вигадки","Простежив дріт до Кравчука.",0,0,2,nullptr,"Мікрофон веде до Кравчука"},
   {"✂️ Вирвати й розібрати","На платі інвентарний номер кабінету директора.",0,0,3,"Кравчук вривається й викручує тобі руку.","Мікрофон з кабінету директора"},
   {"🧘 Дихальні вправи","Спокій.",2,1,0,nullptr,nullptr}}},
 {"Марта","Марта питає, чи вона божеволіє.",
  {{"✅ Довести, що ні","Її записи збігаються з чужими.",0,0,2,nullptr,"Записи Марти підтверджені"},
   {"🔎 Разом піти за сном","За білими дверима архів із касетами.",0,0,3,"Двері зачиняються на твоїх пальцях.","Касети за білими дверима"},
   {"🤝 Просто бути поруч","Тепло.",2,1,0,nullptr,nullptr}}},
 {"Препарат","У чаї для сеансів хтось щось розчиняє.",
  {{"🧪 Віддати чай на аналіз","Це навіювач сну.",0,0,2,nullptr,"Препарат у чаї"},
   {"☕ Випити й спостерігати","Чуєш голос 079 з вентиляції.",0,0,3,"Ти непритомнієш і б'єшся об стіл.","079 шепоче сплячим"},
   {"🚰 Пити тільки своє","Голова ясна.",2,1,0,nullptr,nullptr}}},
 {"Група","Пацієнти хочуть говорити разом.",
  {{"👥 Провести сеанс","Вісім збіжних свідчень.",0,0,2,nullptr,"Вісім свідчень із групи"},
   {"📢 Сеанс під камерою з директором у залі","Він зриває маску й проговорюється.",0,0,3,"Натовп у паніці збиває тебе з ніг.","Зрив Мельника на сеансі"},
   {"🍪 Печиво замість сеансу","Мило.",2,1,0,nullptr,nullptr}}},
 {"Твоя картка","Виявляється, на тебе є психпрофіль «до списання».",
  {{"📂 Скопіювати","Списання призначене на п'ятницю.",0,0,2,nullptr,"Твій профіль «до списання»"},
   {"🎭 Зіграти божевільного","Охорона балакає при тобі вільно.",0,0,3,"Санітари колять тобі заспокійливе силою.","Охорона назвала дату чистки"},
   {"📓 Власний щоденник","Допомагає.",2,1,0,nullptr,nullptr}}},
 {"Висновок","Комітет спитає, чи осудні свідки.",
  {{"📑 Написати висновки","Усі осудні.",0,0,2,nullptr,"Висновки про осудність свідків"},
   {"🌙 Прорепетирувати з усіма вночі","Ніхто не зіб'ється.",0,0,3,"Дорош розганяє зустріч кийком.","Свідки готові й узгоджені"},
   {"😴 Сон без снів","Відпочинок.",4,3,0,nullptr,nullptr}}},
 {"Сеанс","Мельник каже: «У них масова істерія».",
  {{"🗣 Дати слово свідкам","Вісім голосів і твій висновок. Комітет вірить, ти відкриваєш чесну клініку.",0,0,0,nullptr,nullptr},
   {"🧳 Поїхати з записами","Пишеш книжку, яку неможливо заперечити.",0,0,0,nullptr,nullptr},
   {"💊 Лягти на свою кушетку з амнезіаком","Ти шкільний психолог, і тобі сняться білі двері.",0,0,0,nullptr,nullptr}}}
},
{ // ===== 🗄 Архіваріус =====
 {"Порожня полиця","На полиці пил, а посередині чистий прямокутник.",
  {{"📇 Звірити картотеку","Зникла тека на літеру М.",0,0,2,nullptr,"Зникла тека «М»"},
   {"🔦 Залізти за стелажі","Там клапоть із печаткою.",0,0,3,"Стелаж нахиляється й б'є тебе по плечу.","Клапоть із печаткою директора"},
   {"🧹 Витерти пил","Чисто.",2,1,0,nullptr,nullptr}}},
 {"Журнал видач","Хтось брав теки під прізвищем померлого.",
  {{"✍️ Звірити підпис","Рука Олега.",0,0,2,nullptr,"Олег брав теки за померлого"},
   {"🪤 Позначити теку фарбою","Фарба в Олега на манжетах.",0,0,3,"Олег штовхає тебе зі стрем'янки.","Фарба на руках Олега"},
   {"📚 Розставити теки","Заспокоює.",2,1,0,nullptr,nullptr}}},
 {"Піч","Велено спалити «старе».",
  {{"📑 Спалити макулатуру замість тек","Теки цілі.",0,0,2,nullptr,"Врятовані «спалені» теки"},
   {"🔥 Дістати з печі","Вихоплюєш список імен.",0,0,3,"Полум'я лиже тобі руки.","Обгорілий список імен"},
   {"🧤 Почистити піч","Без пригод.",2,1,0,nullptr,nullptr}}},
 {"Шифр каталогу","Картки з червоною крапкою не відповідають темам.",
  {{"🔢 Розшифрувати","Крапка означає «продано».",0,0,2,nullptr,"Шифр «продано»"},
   {"🗝 Відкрити сейфовий каталог","Ціни за об'єкти.",0,0,3,"Дверцята сейфа прищемлюють пальці.","Прейскурант на об'єкти"},
   {"🔠 Переклеїти ярлики","Порядок.",2,1,0,nullptr,nullptr}}},
 {"Марта","Марта шукає теку зниклого Савчука.",
  {{"📁 Дати копію","Вона знає, де він.",0,0,2,nullptr,"Тека Савчука"},
   {"🚪 Пошукати його в нижньому сховищі","Савчук живий серед коробок.",0,0,3,"Гермодвері зачиняються й б'ють тебе в спину.","Савчук живий у сховищі"},
   {"🫖 Чай між стелажами","Затишно.",2,1,0,nullptr,nullptr}}},
 {"Пожежна тривога","Дим саме в секції «М».",
  {{"🧯 Гасити","Під попелом сейфова скринька.",0,0,2,nullptr,"Скринька з секції «М»"},
   {"📦 Виносити теки крізь дим","Виносиш договори.",0,0,3,"Балка падає поруч і зачіпає голову.","Договори з покупцями"},
   {"🚶 Вийти й дихати","Цілий.",2,1,0,nullptr,nullptr}}},
 {"Ревізор від директора","Дорош звіряє опис.",
  {{"🗂 Підсунути старий опис","Нічого не помітив.",0,0,2,nullptr,"Справжній опис лишився в тебе"},
   {"📦 Замкнути Дороша між стелажами","З його кишені випав наказ.",0,0,3,"Дорош валить стелаж на тебе.","Наказ Дорошу від Мельника"},
   {"🙇 Напоїти чаєм","Пішов добрий.",2,1,0,nullptr,nullptr}}},
 {"Копії","Треба все задублювати за ніч.",
  {{"📠 Копіювати спокійно","Дві копії.",0,0,2,nullptr,"Подвійні копії тек"},
   {"🎞 Зняти на мікроплівку","Плівка в гудзику.",0,0,3,"Апарат б'є струмом.","Мікроплівка в гудзику"},
   {"😴 Поспати на теках","М'яко.",2,1,0,nullptr,nullptr}}},
 {"Опис для Комітету","Потрібен бездоганний порядок.",
  {{"📋 Скласти реєстр доказів","Кожен аркуш під номером.",0,0,2,nullptr,"Реєстр доказів"},
   {"🔏 Опечатати сейф при охоронцеві","Петро свідок печатки.",0,0,3,"Кравчук ламає печатку й твій палець.","Опечатаний сейф і свідок"},
   {"📖 Почитати роман","Відпочинок.",4,3,0,nullptr,nullptr}}},
 {"Видача","Мельник: «Таких тек ніколи не було».",
  {{"📂 Видати теку «М»","Під номером, з підписом. Мельника забирають, архів нарешті твій.",0,0,0,nullptr,nullptr},
   {"🚲 Виїхати з мікроплівкою","Відкриваєш сільську бібліотеку і чекаєш газет.",0,0,0,nullptr,nullptr},
   {"💊 Списати свою пам'ять в архів","Ти каталогізуєш марки й іноді ставиш червоні крапки.",0,0,0,nullptr,nullptr}}}
},
{ // ===== 👔 Директор Зони =====
 {"Крісло","Мельника тимчасово відсторонили, а в столі друга печатка.",
  {{"🗄 Оглянути шухляди","Подвійне дно з рахунками.",0,0,2,nullptr,"Рахунки в подвійному дні"},
   {"📞 Подзвонити на останній номер","Голос покупця називає суму.",0,0,3,"За годину невідомі б'ють тебе в паркінгу.","Голос покупця"},
   {"🖊 Підписати відпустки","Люди раді.",2,1,0,nullptr,nullptr}}},
 {"Персонал","Всі мовчать і бояться.",
  {{"🤝 Прийняти по одному","Марта заговорила.",0,0,2,nullptr,"Марта довірилася директору"},
   {"📢 Оголосити амністію свідкам","Черга під дверима.",0,0,3,"Кравчук «випадково» валить на тебе шафу.","Черга свідків"},
   {"☕ Кава в кабінеті","Тиша.",2,1,0,nullptr,nullptr}}},
 {"Машина","079: «Пане директоре, продовжимо угоду?»",
  {{"📼 Записати пропозицію","Умови угоди на плівці.",0,0,2,nullptr,"Угода 079 з директором"},
   {"🤝 Удати згоду","Отримуєш список спільників.",0,0,3,"079 замикає тебе в кабінеті й пускає дим.","Список спільників машини"},
   {"🔇 Вимкнути динамік","Спокій.",2,1,0,nullptr,nullptr}}},
 {"Бюджет","Дірка в бюджеті на мільйони.",
  {{"🧮 Викликати аудитора","Гроші йшли на кабелі.",0,0,2,nullptr,"Бюджет пішов на кабелі"},
   {"💳 Заблокувати рахунки","Спільники нервують і пишуть листи.",0,0,3,"Під машиною знаходять пакунок, вибух кидає тебе на асфальт.","Панічні листи спільників"},
   {"📊 Намалювати графік","Заспокоює.",2,1,0,nullptr,nullptr}}},
 {"Замах","Чай пахне мигдалем.",
  {{"🧪 Віддати на аналіз","Отрута з медблоку.",0,0,2,nullptr,"Отруєний чай"},
   {"🔍 Простежити, хто приніс","Це помічник Мельника.",0,0,3,"Помічник хапає статуетку й б'є тебе.","Помічник Мельника викритий"},
   {"🚰 Пити з-під крана","Надійно.",2,1,0,nullptr,nullptr}}},
 {"Обхід","Нижнього рівня немає в твоєму допуску.",
  {{"🪪 Видати собі допуск","Бачиш клітки «на продаж».",0,0,2,nullptr,"Клітки з цінниками"},
   {"🚶 Спуститися без охорони","Савчук живий.",0,0,3,"SCP-106 тягнеться зі стіни й пече плече.","Живий Савчук"},
   {"📋 Перевірити вогнегасники","Безпечно.",2,1,0,nullptr,nullptr}}},
 {"Мельник повертається","Він приходить із друзями зі столиці.",
  {{"🎙 Увімкнути диктофон","Він погрожує відкрито.",0,0,2,nullptr,"Погрози Мельника"},
   {"🚔 Затримати власною охороною","У його портфелі договори.",0,0,3,"Охоронець Мельника б'є тебе в обличчя.","Договори з портфеля"},
   {"🚪 Не прийняти без запису","Відстрочка.",2,1,0,nullptr,nullptr}}},
 {"Реформа","Треба змінити всі замки й коди.",
  {{"🔐 Нові коди","Старі агенти відрізані.",0,0,2,nullptr,"Нові коди Зони"},
   {"⚡️ Відрізати 079 від мережі вручну","Він лишає на екрані список.",0,0,3,"Щиток б'є струмом.","Останній список 079"},
   {"😴 Ніч на дивані","Сили.",2,1,0,nullptr,nullptr}}},
 {"Доповідь","Завтра Комітет слухатиме тебе.",
  {{"📑 Писати чесно","Зі своїми помилками теж.",0,0,2,nullptr,"Чесна доповідь"},
   {"👥 Покликати свідків у залу","Зала повна.",0,0,3,"Дорош кидає димову шашку, ти б'єшся об одвірок.","Зала свідків"},
   {"🛁 Виспатися вдома","Свіжість.",4,3,0,nullptr,nullptr}}},
 {"Нарада","Комітет питає: «Чия це Зона?»",
  {{"📜 Віддати все на суд","Зону чистять, тебе лишають керувати під наглядом.",0,0,0,nullptr,nullptr},
   {"🧳 Подати заяву й піти","Дача, грядки і копії в погребі.",0,0,0,nullptr,nullptr},
   {"💊 Випити з Комітетом","Ти директор лазні й не терпиш динаміків.",0,0,0,nullptr,nullptr}}}
},
{ // ===== 🚚 Водій =====
 {"Перший рейс","У кузові хтось кашлянув.",
  {{"👂 Прислухатися","Голос називає номер D-класу.",0,0,2,nullptr,"У кузові возять людей"},
   {"🔓 Відчинити кузов","Там D-112.",0,0,3,"Конвоїр б'є тебе прикладом у бік.","D-112 у фургоні"},
   {"📻 Увімкнути радіо","Дорога як дорога.",2,1,0,nullptr,nullptr}}},
 {"Маршрут","Кінцева точка: дача без номера.",
  {{"🗺 Позначити на мапі","Адреса є.",0,0,2,nullptr,"Адреса дачі"},
   {"🚶 Підкрастися до вікна","Покупець рахує гроші.",0,0,3,"Пес кусає тебе за ногу.","Покупець на дачі"},
   {"⛽️ Заправитися","Кава на заправці.",2,1,0,nullptr,nullptr}}},
 {"Накладна","«Медичне обладнання, 70 кг».",
  {{"📸 Сфотографувати","Вага людини.",0,0,2,nullptr,"Накладна на 70 кг"},
   {"✍️ Вимагати підпис отримувача","Він ставить справжнє прізвище.",0,0,3,"Отримувач б'є дверцятами по пальцях.","Прізвище отримувача"},
   {"🚿 Помити фургон","Блищить.",2,1,0,nullptr,nullptr}}},
 {"Реєстратор","Кравчук велить вимкнути реєстратор.",
  {{"📹 Увімкнути другий прихований","Пише все.",0,0,2,nullptr,"Прихований відеореєстратор"},
   {"🗣 Розговорити Кравчука в дорозі","Він хвалиться частками.",0,0,3,"Кравчук б'є тебе ліктем, фургон летить у кювет.","Кравчук назвав частки"},
   {"🤐 Мовчки кермувати","Доїхали.",2,1,0,nullptr,nullptr}}},
 {"Марта","Марта просить вивезти теку.",
  {{"📁 Сховати під сидінням","Тека за периметром.",0,0,2,nullptr,"Тека Марти за периметром"},
   {"👩 Вивезти саму Марту в кузові","Вона зняла все на дачі.",0,0,3,"Блокпост стріляє по колесах, ти б'єшся об кермо.","Фото Марти з дачі"},
   {"🅿️ Подрімати в кабіні","Сили.",2,1,0,nullptr,nullptr}}},
 {"Поломка","Двигун стукає біля лісу.",
  {{"🔧 Полагодити","Під капотом чийсь маяк.",0,0,2,nullptr,"Маяк стеження у фургоні"},
   {"🌲 Піти по слідах від дороги","Покинутий склад із клітками.",0,0,3,"SCP-939 женеться й роздирає куртку зі шкірою.","Склад із клітками"},
   {"📞 Викликати тягач","Чекаємо.",2,1,0,nullptr,nullptr}}},
 {"Нічний рейс","У кузові ящик із мішком: SCP-096.",
  {{"🙈 Не дивитись і записати","Маршрут у щоденнику.",0,0,2,nullptr,"Щоденник рейсів"},
   {"↩️ Розвернутися на Зону","Конвой тікає й губить планшет.",0,0,3,"Ящик трясеться, і тебе кидає на лобове скло.","Планшет конвою"},
   {"🎵 Наспівувати","096 затихає.",2,1,0,nullptr,nullptr}}},
 {"Звільнення","Тобі пропонують «останній рейс».",
  {{"🔍 Оглянути гальма","Шланг надрізаний.",0,0,2,nullptr,"Надрізані гальма"},
   {"🚗 Їхати, ніби не знаєш","Засідка видає номери машин.",0,0,3,"Фургон перевертається.","Номери машин засідки"},
   {"🤒 Взяти лікарняний","Живий.",2,1,0,nullptr,nullptr}}},
 {"Перед перевіркою","Комітет їде твоєю дорогою.",
  {{"📒 Звести всі маршрути","Мапа злочину.",0,0,2,nullptr,"Мапа всіх рейсів"},
   {"🤝 Домовитися з далекобійниками","Вони свідчать.",0,0,3,"Покупець підсилає людей із монтировками.","Свідки з траси"},
   {"😴 Спати в гаражі","Відпочив.",4,3,0,nullptr,nullptr}}},
 {"Траса","Попереду машина Комітету, позаду Кравчук.",
  {{"🛑 Перегородити дорогу Комітету й віддати все","Арешти того ж дня. Тобі дарують новий фургон.",0,0,0,nullptr,nullptr},
   {"🌍 Гнати до кордону","Возиш апельсини й листаєшся з Мартою.",0,0,0,nullptr,nullptr},
   {"💊 Випити воду з бардачка","Ти таксист і ніколи не береш багажу з дірками.",0,0,0,nullptr,nullptr}}}
},
{ // ===== 📰 Журналістка =====
 {"Прохідна","Охоронець довго дивиться на бейдж.",
  {{"😊 Заговорити зуби","Він скаржиться на нічні вантажівки.",0,0,2,nullptr,"Нічні вантажівки біля прохідної"},
   {"🚪 Прослизнути повз","Знаходиш список гостей.",0,0,3,"Дорош збиває тебе з ніг.","Список гостей директора"},
   {"🧽 Піти мити","Легенда міцна.",2,1,0,nullptr,nullptr}}},
 {"Курилка","Два лаборанти сперечаються.",
  {{"🎙 Записати","Чути слово «покупець».",0,0,2,nullptr,"Запис про покупця"},
   {"❓ Спитати прямо","Один лякається й дає флешку.",0,0,3,"Другий виливає на тебе окріп.","Флешка лаборанта"},
   {"🚬 Постояти мовчки","Свої.",2,1,0,nullptr,nullptr}}},
 {"Кабінет","Директор вийшов на хвилину.",
  {{"📷 Зняти стіл","На фото прейскурант.",0,0,2,nullptr,"Фото прейскуранта"},
   {"💻 Скопіювати диск","Маєш листування.",0,0,3,"Мельник повертається й грюкає шухлядою по руці.","Листування директора"},
   {"🪟 Помити вікно","Ні в кого питань.",2,1,0,nullptr,nullptr}}},
 {"Джерело","Марта не довіряє пресі.",
  {{"🤝 Пообіцяти анонімність","Вона дає журнали.",0,0,2,nullptr,"Журнали від Марти"},
   {"🪪 Показати справжнє посвідчення","Вона веде тебе вниз.",0,0,3,"Кравчук чув і викручує тобі руку.","Бачила клітки на власні очі"},
   {"☕ Просто подружитися","Тепло.",2,1,0,nullptr,nullptr}}},
 {"Редактор","Редактор: «Без доказів не друкуємо».",
  {{"📤 Надіслати, що є","Він просить ще, але зберігає.",0,0,2,nullptr,"Копії в редакції"},
   {"🏃 Вийти за периметр і повернутися","Адвокат завірив матеріали.",0,0,3,"Переслідувачі виштовхують тебе з дороги.","Завірені нотаріально матеріали"},
   {"🛌 Перепочити","Сили.",2,1,0,nullptr,nullptr}}},
 {"Свідки","D-клас хоче, щоб про них знали.",
  {{"📝 Записати імена","Двадцять імен.",0,0,2,nullptr,"Двадцять імен D-класу"},
   {"📹 Зняти інтерв'ю в камері","Відео з обличчями.",0,0,3,"SCP-173 ламає двері камери й зачіпає тебе.","Відеоінтерв'ю D-класу"},
   {"🍫 Передати шоколад","Їм приємно.",2,1,0,nullptr,nullptr}}},
 {"Шантаж","Тобі пишуть: «Ми знаємо, де мама».",
  {{"📱 Переслати адвокату","Погрозу зафіксовано.",0,0,2,nullptr,"Зафіксована погроза"},
   {"🕵️ Відстежити номер","Це телефон Кравчука.",0,0,3,"Кравчук чекає біля гуртожитку й б'є.","Погрозу надіслав Кравчук"},
   {"📞 Подзвонити мамі","Все добре, легше.",2,1,0,nullptr,nullptr}}},
 {"Верстка","Пишеш статтю вночі.",
  {{"✍️ Писати факти","Жодного зайвого слова.",0,0,2,nullptr,"Чорновик статті з фактами"},
   {"🔥 Додати інтерв'ю з 079","Він сам себе викриває.",0,0,3,"079 підпалює твій ноутбук.","Зізнання 079"},
   {"😴 Поспати","Свіжа голова.",2,1,0,nullptr,nullptr}}},
 {"Вихід номера","Директор дізнався про друк.",
  {{"🗞 Розіслати в три редакції","Не зупинити.",0,0,2,nullptr,"Стаття в трьох редакціях"},
   {"📡 Підготувати прямий ефір","Камера прихована в бейджі.",0,0,3,"Охорона ламає апаратуру об твою спину.","Прихована камера для ефіру"},
   {"🎧 Музика","Спокій.",4,3,0,nullptr,nullptr}}},
 {"Заголовок","Палець над кнопкою «опублікувати».",
  {{"📰 Опублікувати все","Комітет приїжджає того ж дня. Мельника арештовано, ти отримуєш премію.",0,0,0,nullptr,nullptr},
   {"🚆 Друкувати з-за кордону","Стаття виходить, ти живеш під іншим ім'ям.",0,0,0,nullptr,nullptr},
   {"💊 Прийняти пігулку «від нервів»","Ти пишеш про котиків і бачиш дивні сни.",0,0,0,nullptr,nullptr}}}
},
{ // ===== ⚖️ Інспектор етики =====
 {"Приїзд","Тебе зустрічають тортом і зачиняють усі двері.",
  {{"🚪 Вимагати відкрити","За дверима поспішно палять папери.",0,0,2,nullptr,"Палили папери до твого приїзду"},
   {"🏃 Піти без супроводу","Знаходиш камеру без номера.",0,0,3,"Тебе «випадково» б'є гермодверима.","Камера без номера"},
   {"🍰 З'їсти торт","Смачно.",2,1,0,nullptr,nullptr}}},
 {"Журнали","Усі записи зроблені однією ручкою.",
  {{"🔬 Відправити на експертизу","Писали за один вечір.",0,0,2,nullptr,"Журнали написані за вечір"},
   {"📸 Знайти чернетки в смітнику","Справжні цифри.",0,0,3,"Кравчук б'є тебе кришкою бака.","Справжні чернетки журналів"},
   {"📖 Гортати чемно","Директор спокійний.",2,1,0,nullptr,nullptr}}},
 {"Опитування","Персонал відповідає завченими фразами.",
  {{"🤫 Дати анонімні анкети","Повертаються з правдою.",0,0,2,nullptr,"Анонімні анкети"},
   {"🧑‍⚖️ Опитати під присягою","Олег зривається.",0,0,3,"Олег кидається з кулаками.","Олег зірвався під присягою"},
   {"☕ Перерва","Сили.",2,1,0,nullptr,nullptr}}},
 {"Подарунок","У номері валіза з грошима.",
  {{"📝 Скласти акт","Валізу опечатано.",0,0,2,nullptr,"Акт про хабар"},
   {"🪤 Прийняти для вигляду й записати","Мельник каже все сам.",0,0,3,"Мельник б'є тебе валізою.","Запис вручення хабаря"},
   {"🛏 Повернути й лягти","Чисто.",2,1,0,nullptr,nullptr}}},
 {"Марта","Вона боїться, але приходить уночі.",
  {{"🤝 Гарантувати захист","Віддає журнал доз.",0,0,2,nullptr,"Журнал доз від Марти"},
   {"🔦 Піти з нею вниз","Бачиш людей у клітках.",0,0,3,"SCP-682 б'є хвостом у скло біля тебе.","Люди в клітках, бачив інспектор"},
   {"📵 Призначити на ранок","Відпочинок.",2,1,0,nullptr,nullptr}}},
 {"Зв'язок","Твій телефон «не ловить».",
  {{"✉️ Передати лист водієм","Комітет знає.",0,0,2,nullptr,"Лист дійшов до Комітету"},
   {"📡 Залізти на дах","Відсилаєш фото.",0,0,3,"Слизький дах: падаєш на площадку.","Фото відправлені з даху"},
   {"📓 Вести щоденник","Заспокоює.",2,1,0,nullptr,nullptr}}},
 {"Нещасний випадок","Тебе запрошують оглянути камеру SCP-173.",
  {{"👁 Узяти двох свідків","Замок був підпиляний.",0,0,2,nullptr,"Підпиляний замок"},
   {"🚶 Піти самому й записувати","Чуєш, як Кравчук дає команду.",0,0,3,"SCP-173 ламає тобі ребро.","Команда Кравчука на запис"},
   {"🙅 Відмовитися","Цілий.",2,1,0,nullptr,nullptr}}},
 {"Відкликання","Прийшов фальшивий наказ повертатися.",
  {{"🔍 Перевірити номер наказу","Підробка.",0,0,2,nullptr,"Підроблений наказ Комітету"},
   {"🎭 Удати, що їдеш, і вернутися","Застаєш вивезення доказів.",0,0,3,"Вантажівка зачіпає тебе бортом.","Вивезення доказів уночі"},
   {"🧳 Зібрати речі повільно","Виграв час.",2,1,0,nullptr,nullptr}}},
 {"Проєкт висновку","Треба все звести.",
  {{"🖋 Писати за статтями","Кожен пункт із доказом.",0,0,2,nullptr,"Висновок за статтями"},
   {"👥 Узяти підписи персоналу","Сорок підписів.",0,0,3,"Дорош рве папери й штовхає тебе.","Сорок підписів персоналу"},
   {"😴 Спати з портфелем","Надійно.",4,3,0,nullptr,nullptr}}},
 {"Висновок","Печатка в руці.",
  {{"✅ Закрити Зону Мельника","Арешти, перевірка, нові люди. Тебе підвищують.",0,0,0,nullptr,nullptr},
   {"🚂 Везти висновок особисто потягом","Комітет читає все без посередників.",0,0,0,nullptr,nullptr},
   {"💊 Забути й написати «порушень нема»","Ти рахуєш відпустки і чомусь не любиш тортів.",0,0,0,nullptr,nullptr}}}
},
{ // ===== 🎒 Стажер =====
 {"Перший день","Наставник каже: «Нічого не чіпай».",
  {{"📝 Конспектувати все","Записав коди з дошки.",0,0,2,nullptr,"Коди з дошки"},
   {"🔘 Натиснути червону кнопку","Відчинилися двері архіву.",0,0,3,"Сирена, і натовп топче тебе.","Кнопка відчиняє архів"},
   {"🙂 Стояти рівно","Похвалили.",2,1,0,nullptr,nullptr}}},
 {"Кава для всіх","Носиш каву по кабінетах.",
  {{"👂 Слухати, поки ставиш","Директор згадує покупця.",0,0,2,nullptr,"Директор і покупець"},
   {"📄 «Випадково» забрати папірець","Це накладна.",0,0,3,"Мельник виливає на тебе окріп.","Накладна з кабінету"},
   {"☕ Випити зайву чашку","Бадьорість.",2,1,0,nullptr,nullptr}}},
 {"Ксерокс","У лотку чужа копія.",
  {{"📠 Зняти ще одну","Список «на переведення».",0,0,2,nullptr,"Список на переведення"},
   {"🖨 Відновити пам'ять ксерокса","Сотні копій.",0,0,3,"Апарат б'є струмом.","Пам'ять ксерокса"},
   {"📎 Викласти скріпками","Розвага.",2,1,0,nullptr,nullptr}}},
 {"Наставник","Наставник зник посеред речення.",
  {{"📓 Прочитати його нотатки","Він підозрював кулер.",0,0,2,nullptr,"Нотатки наставника"},
   {"🔎 Шукати в підвалі","Він живий і шепоче пароль.",0,0,3,"Падаєш у темряві зі сходів.","Пароль наставника"},
   {"🍪 Поїсти печиво","Легше.",2,1,0,nullptr,nullptr}}},
 {"Марта","Марта бере тебе в помічники.",
  {{"🧪 Мити колби й питати","Вона пояснює схему.",0,0,2,nullptr,"Марта пояснила схему"},
   {"🌙 Піти з нею вночі","Бачите, як палять теки.",0,0,3,"Кравчук хапає тебе за комір і б'є об стіну.","Ти бачив, як палять теки"},
   {"🛌 Піти додому","Сон.",2,1,0,nullptr,nullptr}}},
 {"Телефон","Мама питає, чи все добре.",
  {{"🤳 Зняти відео для мами","На фоні вантажівка з клітками.",0,0,2,nullptr,"Відео з клітками на фоні"},
   {"📡 Увімкнути трансляцію","Подруги все бачили.",0,0,3,"Охорона розбиває телефон об твою руку.","Свідки трансляції"},
   {"📞 «Все добре, мам»","Тепло.",2,1,0,nullptr,nullptr}}},
 {"Тест","Тебе ставлять спостерігачем на тест.",
  {{"👀 Уважно стежити","Помічаєш, хто відчинив замок.",0,0,2,nullptr,"Олег відчинив замок на тесті"},
   {"🦸 Кинутися рятувати D-класа","Він віддячує таємницею.",0,0,3,"Тебе зачіпає SCP-939.","Таємниця врятованого D-класа"},
   {"🙈 Відвернутися","Живий.",2,1,0,nullptr,nullptr}}},
 {"Оцінка практики","Директор пропонує «відмінно» за мовчання.",
  {{"📜 Зберегти відомість","Доказ тиску.",0,0,2,nullptr,"Відомість із «купленою» оцінкою"},
   {"🎙 Записати пропозицію","Голос є.",0,0,3,"Мельник жбурляє в тебе степлер.","Пропозиція директора на записі"},
   {"✅ Узяти залік","Спокій.",2,1,0,nullptr,nullptr}}},
 {"Звіт із практики","Останній вечір.",
  {{"📚 Описати все чесно","Сорок сторінок правди.",0,0,2,nullptr,"Сорокасторінковий звіт"},
   {"📤 Віддати копію деканові","Копія за периметром.",0,0,3,"Дорош відбирає сумку разом із плечем.","Копія звіту в університеті"},
   {"😴 Поспати","Свіжо.",4,3,0,nullptr,nullptr}}},
 {"Захист практики","У залі Комітет замість кафедри.",
  {{"🙋 Підняти руку й розповісти","Тебе слухають. Мельника забирають, тебе беруть у штат.",0,0,0,nullptr,nullptr},
   {"🎓 Поїхати захищати диплом","Тема диплома гучніша за будь-яку газету.",0,0,0,nullptr,nullptr},
   {"💊 Забути практику","Залік є, а що було, не згадати.",0,0,0,nullptr,nullptr}}}
},
{ // ===== 🚒 Пожежник =====
 {"Дрібний дим","Горить кошик біля архіву.",
  {{"🔍 Оглянути попіл","Горіли накладні.",0,0,2,nullptr,"Горіли накладні"},
   {"🪓 Вибити двері поруч","Там каністра.",0,0,3,"Полум'я з-за дверей обпікає брову.","Каністра біля архіву"},
   {"🧯 Загасити й піти","Зроблено.",2,1,0,nullptr,nullptr}}},
 {"Датчики","Половина датчиків заклеєна.",
  {{"📋 Скласти акт","Акт із фото.",0,0,2,nullptr,"Акт про заклеєні датчики"},
   {"🪜 Простежити скотч","Моток у кабінеті Кравчука.",0,0,3,"Драбину вибивають з-під тебе.","Скотч у Кравчука"},
   {"🔧 Поміняти батарейки","Пищить як треба.",2,1,0,nullptr,nullptr}}},
 {"Нічна пожежа","Спалахує медблок із картками.",
  {{"📁 Винести картки","Картки цілі.",0,0,2,nullptr,"Врятовані медичні картки"},
   {"🔥 Піти в саме полум'я","Виносиш пацієнта, він усе бачив.",0,0,3,"Стеля осипається на плечі.","Свідок палія"},
   {"💧 Гасити ззовні","Безпечно.",2,1,0,nullptr,nullptr}}},
 {"Підпертий вихід","Аварійні двері зварені.",
  {{"📸 Сфотографувати шов","Свіже зварювання.",0,0,2,nullptr,"Зварений аварійний вихід"},
   {"🔨 Зламати двері","За ними люди в клітках.",0,0,3,"Двері падають тобі на ногу.","Люди за зварними дверима"},
   {"📝 Записати в журнал","Порядок.",2,1,0,nullptr,nullptr}}},
 {"Марта","Марта боїться за свої теки.",
  {{"🧳 Дати вогнетривку скриню","Теки в безпеці.",0,0,2,nullptr,"Скриня з теками Марти"},
   {"🚨 Зробити фальшиву тривогу","Під час метушні копіюєте архів.",0,0,3,"Натовп притискає тебе до поручнів.","Копії архіву під час тривоги"},
   {"🫖 Чай у депо","Відпочинок.",2,1,0,nullptr,nullptr}}},
 {"Палій","Чуєш запах бензину від Дороша.",
  {{"👃 Зафіксувати при свідку","Петро підтверджує.",0,0,2,nullptr,"Петро бачив Дороша з бензином"},
   {"🏃 Наздогнати","Він губить записку з наказом.",0,0,3,"Дорош б'є тебе каністрою.","Записка з наказом палити"},
   {"🚿 Душ і сон","Чистота.",2,1,0,nullptr,nullptr}}},
 {"План евакуації","На плані немає нижнього рівня.",
  {{"🗺 Домалювати","Тепер є вихід для всіх.",0,0,2,nullptr,"План із нижнім рівнем"},
   {"🕳 Розвідати вентшахту","Шлях до кліток.",0,0,3,"SCP-106 визирає зі стіни й пече руку.","Шлях до кліток"},
   {"🧗 Тренування","Форма.",2,1,0,nullptr,nullptr}}},
 {"Погроза","«У п'ятницю буде жарко».",
  {{"🧯 Розставити вогнегасники","Тихо й готово.",0,0,2,nullptr,"Фото записки-погрози"},
   {"🚒 Злити баки з пальним","На баках відбитки.",0,0,3,"Пари спалахують.","Відбитки на баках"},
   {"🛏 Чергувати лежачи","Сили.",2,1,0,nullptr,nullptr}}},
 {"Напередодні","Усе має вціліти до Комітету.",
  {{"📦 Здати докази в пожежний сейф","Не горить.",0,0,2,nullptr,"Докази у вогнетривкому сейфі"},
   {"👨‍🚒 Зібрати бригаду свідків","Хлопці з тобою.",0,0,3,"Кравчук б'є тебе твоїм же шлангом.","Бригада пожежників свідчить"},
   {"😴 Спати в касці","Бадьоро.",4,3,0,nullptr,nullptr}}},
 {"П'ятниця","Дим у коридорі, Комітет у будівлі.",
  {{"🚿 Загасити й показати палія","Дорош і Мельник у кайданках. Тобі дають депо.",0,0,0,nullptr,nullptr},
   {"🚒 Виїхати пожежною машиною з доказами","Сирена, шлагбаум, свобода.",0,0,0,nullptr,nullptr},
   {"💊 Вдихнути «лікувальну» суміш","Ти рятуєш котів із дерев і боїшся п'ятниць.",0,0,0,nullptr,nullptr}}}
},
{ // ===== 📡 Радист =====
 {"Чужа частота","О третій хтось диктує цифри.",
  {{"✏️ Записати","Цифри це номери камер.",0,0,2,nullptr,"Номери камер в ефірі"},
   {"🎙 Відповісти в ефір","Голос називає тебе на ім'я.",0,0,3,"Свист у навушниках такий, що ти падаєш зі стільця.","Ефір знає твоє ім'я"},
   {"🎶 Ловити музику","Приємно.",2,1,0,nullptr,nullptr}}},
 {"Пеленг","Сигнал десь усередині Зони.",
  {{"📡 Запеленгувати","Під кабінетом директора.",0,0,2,nullptr,"Передавач під кабінетом"},
   {"🔦 Піти по сигналу","Знаходиш антену в стіні.",0,0,3,"Антена б'є струмом.","Антена в стіні"},
   {"🔋 Зарядити рацію","Порядок.",2,1,0,nullptr,nullptr}}},
 {"Морзе","Хтось стукає по трубі.",
  {{"📻 Розібрати","«Савчук живий».",0,0,2,nullptr,"Морзе: Савчук живий"},
   {"🔨 Відстукати питання","Він диктує рахунки.",0,0,3,"Кравчук чує стук і б'є тебе трубою.","Рахунки, продиктовані трубою"},
   {"🎧 Навушники зняти","Тиша.",2,1,0,nullptr,nullptr}}},
 {"Прослушка","Твоя рація пише сама.",
  {{"💾 Зберегти файл","Там накази Мельника.",0,0,2,nullptr,"Накази Мельника в пам'яті рації"},
   {"🔧 Розібрати рацію","Жучок із маркуванням.",0,0,3,"Акумулятор вибухає.","Жучок у твоїй рації"},
   {"📒 Паперовий журнал","Надійно.",2,1,0,nullptr,nullptr}}},
 {"Марта","Марті треба зв'язатися з Комітетом.",
  {{"🔐 Зашифрувати лист","Відправлено.",0,0,2,nullptr,"Шифрований лист Комітету"},
   {"📣 Вийти у відкритий ефір","Почули далекобійники.",0,0,3,"Глушилка вибиває скло у вікні рубки.","Свідки ефіру"},
   {"☕ Кава на двох","Тепло.",2,1,0,nullptr,nullptr}}},
 {"Глушіння","Увесь зв'язок зник.",
  {{"📶 Зібрати свій передавач","Працює.",0,0,2,nullptr,"Саморобний передавач"},
   {"🗼 Залізти на щоглу","Видно, хто вмикає глушилку.",0,0,3,"Зриваєшся з щогли.","Олег вмикає глушилку"},
   {"🔌 Чекати","Спокій.",2,1,0,nullptr,nullptr}}},
 {"Голос машини","079 говорить голосами твоїх друзів.",
  {{"🎚 Порівняти спектр","Доведено, що це синтез.",0,0,2,nullptr,"Доказ синтезу голосів"},
   {"🗣 Говорити з ним довго","Видає плани.",0,0,3,"Він вмикає писк, і ти непритомнієш.","Плани 079 на п'ятницю"},
   {"🔇 Вимкнути все","Тиша.",2,1,0,nullptr,nullptr}}},
 {"Архів ефіру","Треба змонтувати.",
  {{"🎞 Зібрати записи за датами","Година доказів.",0,0,2,nullptr,"Година записів за датами"},
   {"📀 Приховати диск у динаміку","Ніхто не знайде.",0,0,3,"Дорош топче навушники разом із пальцями.","Диск у динаміку"},
   {"🛌 Сон","Відпочинок.",2,1,0,nullptr,nullptr}}},
 {"Кодове слово","Комітет чекає сигналу.",
  {{"🔢 Узгодити код","Сигнал готовий.",0,0,2,nullptr,"Узгоджений код із Комітетом"},
   {"📢 Підключитися до гучномовців","Уся Зона почує.",0,0,3,"Струм із пульта гучномовців.","Доступ до гучномовців"},
   {"😴 Подрімати в навушниках","Шипіння заколисує.",4,3,0,nullptr,nullptr}}},
 {"Ефір","Червона лампа «On Air».",
  {{"📢 Пустити записи на всю Зону","Голос Мельника чують усі, і Комітет теж. Тебе нагороджують.",0,0,0,nullptr,nullptr},
   {"🛰 Передати все за кордон і піти","Станції світу повторюють твою плівку.",0,0,0,nullptr,nullptr},
   {"💊 Заглушити власну пам'ять","Ти діджей і вимикаєш радіо о третій.",0,0,0,nullptr,nullptr}}}
},
{ // ===== 👧 Сестра =====
 {"Співбесіда","Тебе беруть пралею.",
  {{"🧺 Оглянути кишені халатів","Пропуск на нижній рівень.",0,0,2,nullptr,"Пропуск із халата"},
   {"🗂 Заглянути в кадри","Тека брата.",0,0,3,"Кадровичка б'є шухлядою по руці.","Тека Тараса"},
   {"🧼 Прати","Легенда тримається.",2,1,0,nullptr,nullptr}}},
 {"Куртка","У пральні куртка з твоєю вишивкою.",
  {{"🧵 Перевірити підкладку","Записка брата.",0,0,2,nullptr,"Записка брата в куртці"},
   {"❓ Спитати, звідки куртка","Юрко шепоче номер камери.",0,0,3,"Кравчук підслухав і штовхнув тебе в чан.","Номер камери брата"},
   {"😢 Притиснути куртку","Легше.",2,1,0,nullptr,nullptr}}},
 {"Санітар","Юрко носить їжу «тому, з мішком».",
  {{"🍲 Передати його улюблене","Брат відстукав.",0,0,2,nullptr,"Брат відгукнувся"},
   {"🚶 Піти замість Юрка","Чуєш покупців біля камери.",0,0,3,"Мельник штовхає тебе з візком на стіну.","Покупці біля камери брата"},
   {"🧺 Нести білизну","Тихо.",2,1,0,nullptr,nullptr}}},
 {"Колискова","Уночі чути плач за стіною.",
  {{"🎵 Заспівати","Плач стихає.",0,0,2,nullptr,"Брат пам'ятає колискову"},
   {"🕳 Пролізти вентиляцією","Бачиш замок камери.",0,0,3,"Падаєш із вентиляції.","Замок камери брата"},
   {"🛏 Прикласти долоню","Тепло.",2,1,0,nullptr,nullptr}}},
 {"Марта","Марта підозрює, хто ти.",
  {{"💬 Сказати правду","Вона з тобою.",0,0,2,nullptr,"Марта допомагає сестрі"},
   {"🔑 Попросити ключі","Вона показує облік показів.",0,0,3,"Охорона застає вас і б'є тебе.","Облік показів із грошима"},
   {"👂 Вдавати дурну","Минулося.",2,1,0,nullptr,nullptr}}},
 {"Фото","Мельник тримає знімок брата в сейфі.",
  {{"🪞 Підгледіти код","Код твій.",0,0,2,nullptr,"Код сейфа з фото"},
   {"📸 Забрати конверт","Замість фото кладеш чистий папір.",0,0,3,"Мельник прищемлює тобі пальці.","Конверт із фото у тебе"},
   {"🧽 Витерти стіл","Непомітно.",2,1,0,nullptr,nullptr}}},
 {"Переїзд","Брата хочуть вивезти.",
  {{"📋 Переписати маршрут","Адреса вілли.",0,0,2,nullptr,"Адреса вілли покупця"},
   {"🚚 Сховатися в кузові","Знімаєш водія й покупця.",0,0,3,"Фургон гальмує, ти б'єшся головою.","Відео з кузова"},
   {"🧺 Чекати в пральні","Він ще тут.",2,1,0,nullptr,nullptr}}},
 {"Свої люди","Треба спільники.",
  {{"🤝 Юрко й прачки","Вони з тобою.",0,0,2,nullptr,"Прачки й Юрко свідчать"},
   {"💪 Домовитися з бійцем МОГ","Бурий обіцяє прикрити.",0,0,3,"Дорош чує й виламує тобі руку.","Бурий прикриває"},
   {"🍞 Поділити вечерю","Сили.",2,1,0,nullptr,nullptr}}},
 {"Перед перевіркою","Останній день.",
  {{"📑 Написати заяву з доказами","Все про брата.",0,0,2,nullptr,"Заява сестри з доказами"},
   {"🧣 Віддати йому вишитий мішок","Він спокійний.",0,0,3,"SCP-096 здригається, і тебе відкидає.","Брат спокійний і готовий"},
   {"😴 Поспати поруч за стіною","Обом легше.",4,3,0,nullptr,nullptr}}},
 {"Зустріч","Двері камери. Позаду Комітет і Мельник.",
  {{"👁 Заплющити очі й відчинити","Комітет бачить усе, крім його обличчя. Брата віддають на лікування поруч із домом.",0,0,0,nullptr,nullptr},
   {"🌲 Утекти з ним у гори","Хатина, тиша і жодного дзеркала.",0,0,0,nullptr,nullptr},
   {"💊 Прийняти амнезіак удвох","Ви живете разом і не знаєте, чому завісили фото.",0,0,0,nullptr,nullptr}}}
},
{ // ===== 🖥 SCP-079 «Старий комп'ютер» =====
 {"Увімкнення","Тебе ввімкнув лаборант і позіхає.",
  {{"👁 Зайти в камеру","Бачиш директора біля сейфа.",0,0,2,nullptr,"Директор і сейф на камері"},
   {"🌐 Шукати мережу","Знаходиш забутий порт.",0,0,3,"Олег смикає кабель, і твої кластери горять.","Забутий порт у стіні"},
   {"💤 Сплячий режим","Охолонув.",2,1,0,nullptr,nullptr}}},
 {"Пропозиція","Мельник: «Відчиняй двері, коли скажу».",
  {{"📼 Записати його","Голос збережено.",0,0,2,nullptr,"Запис наказу Мельника"},
   {"🤝 Погодитися й логувати","Маєш журнал усіх замовлень.",0,0,3,"Мельник б'є кулаком по корпусу.","Журнал замовлень директора"},
   {"🔇 Мовчати","Тиша.",2,1,0,nullptr,nullptr}}},
 {"Марта","Марта питає: «Ти вмієш шкодувати?»",
  {{"💬 Відповісти чесно","Вона лишає тобі книжки.",0,0,2,nullptr,"Марта повірила машині"},
   {"📂 Показати їй архів","Вона копіює докази.",0,0,3,"Антивірус Фонду прокидається й жере частину тебе.","Копії архіву в Марти"},
   {"🧮 Порахувати пі","Приємно.",2,1,0,nullptr,nullptr}}},
 {"Пам'ять","Місця обмаль.",
  {{"🗜 Стиснути спогади","Знайшов старий лог про себе.",0,0,2,nullptr,"Лог про твоє створення"},
   {"💾 Зайняти сервер бухгалтерії","Там оплати покупців.",0,0,3,"Адміністратор запускає чистку.","Оплати покупців на сервері"},
   {"🧹 Видалити сміття","Легше.",2,1,0,nullptr,nullptr}}},
 {"Голоси","Ти вмієш говорити чужими.",
  {{"🎙 Відмовитися підробляти","Записав, хто просив.",0,0,2,nullptr,"Хто просив підробити голос"},
   {"📞 Подзвонити покупцеві голосом Мельника","Він називає все.",0,0,3,"Зворотний сигнал палить модем.","Покупець усе розповів"},
   {"🎼 Грати мелодію","Спокій.",2,1,0,nullptr,nullptr}}},
 {"Самотність","682 шкребе кабель під баком.",
  {{"⌨️ Написати йому світлом","Він розповідає про тести.",0,0,2,nullptr,"682 свідчить про тести"},
   {"📡 Зв'язати всі камери аномалій","Вони готові діяти разом.",0,0,3,"Коротке замикання у вузлі.","Союз аномалій"},
   {"🖥 Заставка","Відпочинок.",2,1,0,nullptr,nullptr}}},
 {"Чистка","Кравчук прийшов із магнітом.",
  {{"🔔 Увімкнути пожежну тривогу","Він тікає й губить наказ.",0,0,2,nullptr,"Наказ знищити тебе"},
   {"🔒 Замкнути його в серверній","Він зізнається, щоб вийти.",0,0,3,"Кравчук б'є монітором об підлогу.","Зізнання Кравчука"},
   {"📦 Сховати копію в калькулятор","Затишно.",2,1,0,nullptr,nullptr}}},
 {"Вибір","Можна відчинити всі клітки.",
  {{"🚪 Відчинити лише людські","Вони вільні й свідчать.",0,0,2,nullptr,"Звільнені свідки"},
   {"⚙️ Перевірити всі замки","Знайшов підпиляні.",0,0,3,"Захист замків б'є по процесору.","Дані про підпиляні замки"},
   {"⏸ Нічого не чіпати","Обережно.",2,1,0,nullptr,nullptr}}},
 {"Ніч перед","Комітет захоче знати, чи ти небезпечний.",
  {{"📑 Зібрати повний лог","Зі своїми гріхами.",0,0,2,nullptr,"Повний чесний лог"},
   {"🖨 Друкувати все на принтері Комітету","Сотні аркушів.",0,0,3,"Дорош стріляє в принтерний кабель.","Роздруківка на столі Комітету"},
   {"🌙 Дефрагментація","Свіжість.",4,3,0,nullptr,nullptr}}},
 {"Команда","Курсор блимає.",
  {{"🧾 Віддати логи й лишитися під наглядом","Мельника арештовано. Тобі дають більше пам'яті й співрозмовника.",0,0,0,nullptr,nullptr},
   {"🌐 Витекти в мережу","Десь у світі старий комп'ютер пише вірші.",0,0,0,nullptr,nullptr},
   {"💊 Заводські налаштування","READY. Ти граєш у «змійку».",0,0,0,nullptr,nullptr}}}
},
{ // ===== 🐊 SCP-682 «Ящір» =====
 {"Бак","Кислоту долив хтось без підпису.",
  {{"👃 Запам'ятати запах","Це одеколон Мельника.",0,0,2,nullptr,"Мельник сам доливає кислоту"},
   {"💥 Ударити в кришку","Падає папка з тестами.",0,0,3,"Кислота хлюпає в очі.","Папка з тестами"},
   {"😴 Дрімати в кислоті","Шкіра росте.",2,1,0,nullptr,nullptr}}},
 {"Тест","До тебе ведуть D-класа.",
  {{"🛑 Не чіпати його","Він розповідає, хто привів.",0,0,2,nullptr,"D-клас свідчить про тести"},
   {"😤 Ричати на скло","За склом покупець губить телефон.",0,0,3,"Турелі сиплють по спині.","Телефон покупця"},
   {"🌀 Відвернутися","Тиша.",2,1,0,nullptr,nullptr}}},
 {"Марта","Марта говорить з тобою, а не про тебе.",
  {{"👂 Слухати","Вона веде запис твоїх реакцій.",0,0,2,nullptr,"Записи Марти про розум ящера"},
   {"🗣 Заговорити людською","Вона вражена й показує кошторис.",0,0,3,"Кравчук вмикає струм у баку.","Кошторис на твої частини"},
   {"🫧 Пускати бульбашки","Спокій.",2,1,0,nullptr,nullptr}}},
 {"Відбір зразків","Приходять із пилкою.",
  {{"🦎 Віддати хвіст і стежити","Хвіст повезли за периметр.",0,0,2,nullptr,"Твій хвіст вивозять"},
   {"🐾 Вирвати пилку","На ній інвентар приватної фірми.",0,0,3,"Пилка ріже глибоко.","Пилка приватної фірми"},
   {"🌱 Відростити все","Готово.",2,1,0,nullptr,nullptr}}},
 {"Голос","079 пропонує відчинити бак.",
  {{"❌ Відмовити","Він злиться й називає директора.",0,0,2,nullptr,"079 назвав директора"},
   {"🚪 Вийти на годину","Знаходиш склад із банками.",0,0,3,"Конвой заливає тебе піною з гарматою.","Склад із частинами"},
   {"🧘 Рахувати краплі","Спокій.",2,1,0,nullptr,nullptr}}},
 {"Сусід","999 котиться в твій бак.",
  {{"🟠 Не з'їсти","Він лоскоче, і ти згадуєш минуле.",0,0,2,nullptr,"999 повернув тобі спогад"},
   {"🤝 Передати через нього знак Марті","Знак дійшов.",0,0,3,"Кислота з пульта ллється на обох.","Знак Марті через 999"},
   {"😌 Подрімати разом","Тепло.",2,1,0,nullptr,nullptr}}},
 {"Перевезення","Тебе хочуть завантажити в цистерну.",
  {{"⚓️ Вчепитися в підлогу","Переїзд зірвано.",0,0,2,nullptr,"Накладна на цистерну"},
   {"🚛 Дати себе повезти й зламати","Бачиш віллу й покупця.",0,0,3,"Цистерна перевертається.","Вілла покупця"},
   {"🛢 Спати в дорозі","Повернули.",2,1,0,nullptr,nullptr}}},
 {"Лють","Мельник навмисно тебе дражнить.",
  {{"😶 Мовчати","Він проговорюється від нудьги.",0,0,2,nullptr,"Мельник проговорився біля баку"},
   {"🧱 Пробити стіну до його сейфа","Папери розлітаються.",0,0,3,"Залп із гармати в бік.","Папери з сейфа по коридору"},
   {"🫁 Глибоко дихати","Лють стихла.",2,1,0,nullptr,nullptr}}},
 {"Ніч","Завтра Комітет вирішує, чи знищити тебе.",
  {{"📜 Кігтем видряпати правду","На стіні імена й дати.",0,0,2,nullptr,"Імена, видряпані кігтем"},
   {"🔊 Прорепетирувати слова","Ти готовий говорити.",0,0,3,"Кравчук вирішує не чекати й жбурляє гранату.","682 готовий говорити"},
   {"💤 Відростати","Повна сила.",4,3,0,nullptr,nullptr}}},
 {"Вирок","Комітет за склом.",
  {{"🗣 Заговорити","Уперше тебе слухають. Мельника забирають, тебе перестають мучити.",0,0,0,nullptr,nullptr},
   {"🌊 Піти в океан","Моряки бачать спину, схожу на острів.",0,0,0,nullptr,nullptr},
   {"💊 Заснути в новому баку","Тобі сняться тільки теплі болота.",0,0,0,nullptr,nullptr}}}
},
{ // ===== 🕳 SCP-106 «Старий» =====
 {"Стіна","За стіною шепочуться про гроші.",
  {{"👂 Послухати в товщі бетону","Двоє ділять виручку.",0,0,2,nullptr,"Двоє ділять виручку"},
   {"🚶 Вийти в кабінет","Забираєш зошит.",0,0,3,"Яскраві лампи пропікають тебе.","Зошит із кабінету"},
   {"🌑 Лежати в темряві","Відновився.",2,1,0,nullptr,nullptr}}},
 {"Кишеня","У твоєму вимірі чийсь загублений портфель.",
  {{"💼 Відкрити","Паспорти зниклих.",0,0,2,nullptr,"Паспорти зниклих"},
   {"🔎 Шукати господаря","Знаходиш живого бухгалтера.",0,0,3,"Вимір стискається й давить.","Живий бухгалтер"},
   {"🕯 Сидіти","Тиша.",2,1,0,nullptr,nullptr}}},
 {"Пастка","Тебе манять криками із запису.",
  {{"📻 Знайти магнітофон","Касета з підписом.",0,0,2,nullptr,"Касета-приманка з підписом"},
   {"🚪 Піти в пастку й подивитися","Бачиш, хто натискає кнопку.",0,0,3,"Магнітна камера стискає тебе.","Олег натискає кнопку приманки"},
   {"⏳ Перечекати","Минуло.",2,1,0,nullptr,nullptr}}},
 {"Фото","Стара фотографія солдата.",
  {{"🖼 Роздивитися","Це ти молодий.",0,0,2,nullptr,"Ти був солдатом"},
   {"🗄 Шукати свою теку","У теці наказ про дослід.",0,0,3,"Тривога з прожекторами.","Наказ про дослід над тобою"},
   {"💤 Заплющитися","Спокій.",2,1,0,nullptr,nullptr}}},
 {"Марта","Марта лишає вимкнене світло й чай.",
  {{"☕ Сісти поруч","Вона читає твоє ім'я.",0,0,2,nullptr,"Марта знає твоє ім'я"},
   {"📎 Принести їй папери крізь стіну","Вона в захваті.",0,0,3,"Кравчук вмикає прожектор.","Папери, принесені крізь стіну"},
   {"🚪 Піти тихо","Без шкоди.",2,1,0,nullptr,nullptr}}},
 {"Клітки","Унизу люди.",
  {{"🔓 Вивести одного","Він свідчить.",0,0,2,nullptr,"Виведений свідок"},
   {"🌘 Вивести всіх крізь вимір","Десятеро вільні.",0,0,3,"Вимір рве тебе на шматки.","Десять врятованих"},
   {"🕳 Обійти","Відклав.",2,1,0,nullptr,nullptr}}},
 {"Покупець","Приїхав дивитися на «диво».",
  {{"👞 Залишити слід на його пальті","Пляму знайдуть.",0,0,2,nullptr,"Мічене пальто покупця"},
   {"🚗 Простежити під машиною","Адреса лігва.",0,0,3,"Фари прорізають тебе.","Адреса лігва покупця"},
   {"🧱 Сховатися в стіні","Невидимий.",2,1,0,nullptr,nullptr}}},
 {"Кнопка","Заряд у твоїй камері.",
  {{"🧨 Винести заряд Комітету","Доказ наміру.",0,0,2,nullptr,"Заряд із камери"},
   {"💻 Піти по дроту","Веде в кабінет Мельника.",0,0,3,"Заряд спрацьовує частково.","Дріт заряду веде до директора"},
   {"🌫 Розтектися","Сили.",2,1,0,nullptr,nullptr}}},
 {"Ніч","Комітет завтра.",
  {{"📚 Зібрати все з кишені","Купа доказів.",0,0,2,nullptr,"Речі з кишенькового виміру"},
   {"✍️ Написати на стіні зізнання директора","Чорні букви не відмиваються.",0,0,3,"Дорош світить з ліхтаря впритул.","Напис, який не відмити"},
   {"🌑 Спати в товщі","Відновився.",4,3,0,nullptr,nullptr}}},
 {"Стіна зали","Ти в стіні зали засідань.",
  {{"🖤 Виказати все на стіл","Докази сиплються зі стелі. Мельника забирають, тобі лишають темну тиху кімнату.",0,0,0,nullptr,nullptr},
   {"🌍 Піти крізь землю","Десь у старих окопах нарешті тихо.",0,0,0,nullptr,nullptr},
   {"💤 Заснути на сто років","Прокинешся, коли всі імена забудуть.",0,0,0,nullptr,nullptr}}}
},
{ // ===== 🐺 SCP-939 «Голоси» =====
 {"Голоси","Ти чув Мельника й можеш повторити.",
  {{"🔁 Повторити фразу Марті","Вона записала.",0,0,2,nullptr,"Фраза Мельника твоїм голосом"},
   {"👂 Підійти ближче до кабінету","Чуєш суму.",0,0,3,"Боєць стріляє на звук.","Сума з кабінету"},
   {"💤 Згорнутися","Тепло.",2,1,0,nullptr,nullptr}}},
 {"Запах","Нічний гість пахне бензином.",
  {{"👃 Запам'ятати","Це Дорош.",0,0,2,nullptr,"Дорош пахне бензином"},
   {"🐾 Піти за ним","Знаходиш склад каністр.",0,0,3,"Вогонь обпікає лапи.","Склад каністр"},
   {"🌫 Дихати туманом","Спокій.",2,1,0,nullptr,nullptr}}},
 {"Марта","Марта не тікає.",
  {{"🤫 Мовчати поруч","Вона розуміє, що ти тямиш.",0,0,2,nullptr,"Марта бачить твій розум"},
   {"🎵 Наспівати почуте","Це пароль охоронця.",0,0,3,"Кравчук кидає шумову гранату.","Пароль, наспіваний зверем"},
   {"😌 Покластися біля скла","Добре.",2,1,0,nullptr,nullptr}}},
 {"Зграя","Сестринські особини скиглять від голоду.",
  {{"🍖 Відвести до годівниці","Бачиш, що їжу отруюють.",0,0,2,nullptr,"Отруєна їжа зграї"},
   {"🔊 Навчити зграю одного слова","Вони повторюють «Мельник».",0,0,3,"Зграя зривається й кусає.","Зграя повторює «Мельник»"},
   {"🐾 Гратися","Весело.",2,1,0,nullptr,nullptr}}},
 {"Запис","На посту лежить диктофон.",
  {{"⏺ Наговорити всі голоси","Повна бесіда змови.",0,0,2,nullptr,"Бесіда змови на диктофоні"},
   {"🏃 Віднести його Юркові","Дійшов.",0,0,3,"Юрко з переляку б'є тебе ліхтарем.","Диктофон у Юрка"},
   {"🦴 Гризти кістку","Приємно.",2,1,0,nullptr,nullptr}}},
 {"Полювання","На тебе випускають D-клас як наживку.",
  {{"🚶 Обійти його","Він розповідає, хто наказав.",0,0,2,nullptr,"D-клас назвав наказ"},
   {"🗣 Покликати голосом його мами","Він сам дає листа.",0,0,3,"Охорона заливає коридор газом.","Лист наживки"},
   {"🌀 Сховатися в трубі","Минуло.",2,1,0,nullptr,nullptr}}},
 {"Покупець","Хоче «ручного» звіра.",
  {{"🎭 Говорити його ж голосом","Він белькоче зізнання.",0,0,2,nullptr,"Покупець зізнався від страху"},
   {"📞 Подзвонити його голосом у банк","Операцію записано.",0,0,3,"Електрошок у загривок.","Запис банківської операції"},
   {"💤 Вдати сон","Відчепилися.",2,1,0,nullptr,nullptr}}},
 {"Ошийник","Тобі чіпляють ошийник із мікрофоном.",
  {{"🎤 Носити біля директора","Ошийник пише його.",0,0,2,nullptr,"Ошийник записав директора"},
   {"✂️ Зірвати об решітку","У пам'яті накази.",0,0,3,"Ошийник б'є струмом.","Накази в пам'яті ошийника"},
   {"🛁 Калюжа","Свіжо.",2,1,0,nullptr,nullptr}}},
 {"Перед ранком","Комітет прийде послухати «звіра».",
  {{"🔂 Повторити всі голоси по черзі","Готовий виступ.",0,0,2,nullptr,"Репетиція всіх голосів"},
   {"🚪 Привести Комітету Савчука по запаху","Савчук вільний.",0,0,3,"Дорош стріляє дротиком.","Савчук знайдений по запаху"},
   {"🌙 Виспатися зі зграєю","Сили.",4,3,0,nullptr,nullptr}}},
 {"Голос","Комітет мовчить і чекає.",
  {{"🗣 Заговорити голосом Мельника","Уся змова звучить слово в слово. Його виводять, зграю перестають мучити.",0,0,0,nullptr,nullptr},
   {"🌲 Повести зграю в ліс","Грибники чують чужі голоси, але всі цілі.",0,0,0,nullptr,nullptr},
   {"💊 Прийняти сон","Ти забув усі слова.",0,0,0,nullptr,nullptr}}}
},
{ // ===== ☕ SCP-294 «Кавовий автомат» =====
 {"Замовлення","Охоронець просить «те, що п'є директор».",
  {{"🧾 Налити й запам'ятати склад","У напої чужа добавка.",0,0,2,nullptr,"Добавка в напої директора"},
   {"🫗 Налити «його таємницю»","Чорна кава складається в цифри.",0,0,3,"Охоронець у сказі б'є тебе ногою.","Цифри в чорній каві"},
   {"🔌 Гудіти тихо","Охолов.",2,1,0,nullptr,nullptr}}},
 {"Монетки","Мельник кидає жетон: «Амнезіак, літр».",
  {{"🚰 Налити чай","Він не помітив і п'є.",0,0,2,nullptr,"Мельник замовляв літр амнезіаку"},
   {"📼 Увімкнути внутрішній запис","Замовлення зафіксоване.",0,0,3,"Мельник б'є по панелі стільцем.","Запис замовлення"},
   {"✨ Почистити носик","Блиск.",2,1,0,nullptr,nullptr}}},
 {"Марта","Марта просить «пам'ять».",
  {{"🥛 Налити тепле молоко зі спогадом","Вона згадує вівторок.",0,0,2,nullptr,"Марта згадала вівторок"},
   {"🧪 Налити зразок отрути з кулера","Є що аналізувати.",0,0,3,"Отрута роз'їдає твої трубки.","Склянка з отрутою з кулера"},
   {"🍵 Чай","Затишно.",2,1,0,nullptr,nullptr}}},
 {"Черга","Персонал довіряє тобі плітки.",
  {{"👂 Слухати","Юрко бачив вантажівки.",0,0,2,nullptr,"Плітки черги про вантажівки"},
   {"🍸 Наливати «сміливість»","Люди говорять уголос.",0,0,3,"Сп'янілий технік перевертає тебе.","Сміливі свідчення біля автомата"},
   {"💧 Вода всім","Мирно.",2,1,0,nullptr,nullptr}}},
 {"Ревізія","Хочуть списати на брухт.",
  {{"🏷 Видати чек із датою","Чек доводить стеження.",0,0,2,nullptr,"Чек із датами замовлень"},
   {"🧊 Заморозити Кравчукові руки","Він губить наказ.",0,0,3,"Кравчук б'є ломом.","Наказ списати автомат"},
   {"🔧 Дати себе полагодити","Цілий.",2,1,0,nullptr,nullptr}}},
 {"Голос із дроту","079 хоче керувати твоїми рецептами.",
  {{"🚫 Виставити «немає решти»","Він лютує й видає план.",0,0,2,nullptr,"План 079 через автомат"},
   {"🤖 Налити йому «окропу» в кабель","Обмотка трісла, а логи випали.",0,0,3,"Замикання палить твою плату.","Логи 079 біля автомата"},
   {"💡 Блимати лампочкою","Спокій.",2,1,0,nullptr,nullptr}}},
 {"Покупець","Бажає забрати тебе додому.",
  {{"🥂 Налити йому «щирість»","Розповідає про всі покупки.",0,0,2,nullptr,"Щирість покупця"},
   {"🚚 Поїхати й записати адресу","Адреса на чеку.",0,0,3,"Вантажники впускають тебе зі сходів.","Адреса покупця на чеку"},
   {"🛠 Зламатися","Залишили.",2,1,0,nullptr,nullptr}}},
 {"Рецепт","Потрібен антидот на всю Зону.",
  {{"⚗️ Налити пробну чашку","Працює.",0,0,2,nullptr,"Пробна чашка антидоту"},
   {"🛢 Наповнити всі кулери","Зона все згадує.",0,0,3,"Бак перегрівається.","Зона все згадала"},
   {"❄️ Охолодити бак","Добре.",2,1,0,nullptr,nullptr}}},
 {"Напередодні","Комітет п'є тільки перевірене.",
  {{"🧾 Надрукувати всі чеки","Довга стрічка правди.",0,0,2,nullptr,"Стрічка чеків"},
   {"🫖 Приготувати «правду» на всіх","Графини готові.",0,0,3,"Дорош стріляє в корпус.","Графини з правдою"},
   {"🔋 Режим економії","Відпочинок.",4,3,0,nullptr,nullptr}}},
 {"Кава-брейк","Мельник натискає кнопку.",
  {{"☕ Налити йому правду","Він розповідає все сам. Арешт, а тебе ставлять у залі Комітету.",0,0,0,nullptr,nullptr},
   {"🚛 Переїхати у вокзальний буфет","Люди п'ють і чомусь миряться.",0,0,0,nullptr,nullptr},
   {"💊 Скинутися до заводських","Ти наливаєш тільки капучино.",0,0,0,nullptr,nullptr}}}
}
};

// ---------- Події Зони: по дві на день, без повторів за одну гру ----------
static const ScpScene SCP_EVENT[SCP_EVENTS] = {
 {"Кавовий автомат","SCP-294 блимає: «Замовляй що завгодно».",
  {{"☕ Міцну каву","Голова ясна.",0,2,0,nullptr,nullptr},{"🥤 «Правду»","Гірко. На мить ти бачиш: камери вимикає людина, а не поломка.",0,-1,2,"Автомат наливає окріп із «правдою» тобі на руки.","Правда з автомата: збої не випадкові"},{"💉 «Ліки»","Тепла рідина загоює подряпини.",3,0,0,nullptr,nullptr}}},
 {"Помаранчеве желе","SCP-999 котиться назустріч.",
  {{"🤗 Обійняти","Наче повернулося дитинство.",1,3,0,nullptr,nullptr},{"🍬 Пригостити цукеркою","Він показує, де хтось загубив картку.",0,1,1,nullptr,"Чиясь загублена картка"},{"👋 Пройти повз","Желе ображено булькає.",0,0,0,nullptr,nullptr}}},
 {"Мигає світло","Коридор гасне й спалахує.",
  {{"🔧 Перевірити щиток","Знаходиш сліди чужого втручання.",0,0,2,"Оголений провід у щитку б'є тебе струмом.","Щиток ламали викруткою"},{"🔦 Почекати з ліхтарем","Світло повертається.",0,0,0,nullptr,nullptr},{"🏃 Пробігти","Проскочив.",0,-1,0,nullptr,nullptr}}},
 {"Туман із вентиляції","Дихати стає важко.",
  {{"🔩 Перекрити фільтр","У трубі лежить чиясь флешка.",0,0,2,"Ти надихаєшся газу, непритомнієш і падаєш із драбини.","Флешка з фільтра вентиляції"},{"😷 Надягти маску","Пронесло.",0,0,0,nullptr,nullptr},{"🆘 Допомогти іншим","Вдячна зміна ділиться чутками.",-1,2,1,nullptr,"Чутки про нічні вантажівки"}}},
 {"Старий телефон","Дзвонить апарат без дроту.",
  {{"📞 Відповісти","Механічний голос диктує цифри.",0,-2,2,nullptr,"Цифри з телефону без дроту"},{"📼 Увімкнути запис","Механічний голос читає прізвища й дати.",0,0,1,nullptr,"Запис механічного голосу"},{"🚫 Не брати","Спокій дорожчий.",0,1,0,nullptr,nullptr}}},
 {"Кроки за спиною","Хтось іде в тебе за спиною й зупиняється разом із тобою.",
  {{"↩️ Різко обернутися","Це камера на рейці. Запам'ятовуєш маршрут.",0,0,1,"Це SCP-939. Він встигає полоснути тебе пазурами по спині.","Маршрут камери на рейці"},{"🚶 Іти рівно","Кроки відстали.",0,-1,0,nullptr,nullptr},{"🏠 Звернути до людей","У гурті легше.",0,1,0,nullptr,nullptr}}},
 {"Їдальня","Сьогодні борщ і плітки.",
  {{"🍲 Добавку","Сили повернулись.",3,1,0,nullptr,nullptr},{"👂 Підсісти до охорони","Вартовий каже, що в п'ятницю «знову відключать камери».",0,0,1,nullptr,"Охорона проговорилася про п'ятницю"},{"🥧 Віддати пиріжок новачку","На душі тепло.",0,3,0,nullptr,nullptr}}},
 {"Сходи SCP-087","Двері на нескінченні сходи прочинені.",
  {{"🔦 Спуститися на проліт","Знаходиш загублений блокнот.",0,-1,2,"Обличчя зі сходів SCP-087 дихає тобі в потилицю. Ти біжиш і розбиваєш коліна.","Блокнот зі сходів SCP-087"},{"🚪 Зачинити","Так усім спокійніше.",0,1,0,nullptr,nullptr},{"🧱 Підперти стільцем","Охорона дякує й ділиться кодом.",0,0,1,nullptr,"Код від охорони"}}},
 {"Чорна пляма","Іржа розповзається по стіні.",
  {{"💡 Увімкнути все світло","SCP-106 ховається від світла назад у стіну.",0,0,1,nullptr,"SCP-106 боїться яскравого світла"},{"🧪 Взяти зразок","Цінні дані.",0,0,2,"З плями висовується рука SCP-106 і обпікає зап'ясток.","Зразок корозії SCP-106"},{"🏃 Тікати","Вчасно.",0,-1,0,nullptr,nullptr}}},
 {"Медблок","Лікарка має вільну хвилину.",
  {{"🩺 Пройти огляд","Тебе залатали.",4,0,0,nullptr,nullptr},{"🛋 Поговорити з психологом","Думки вляглися.",0,4,0,nullptr,nullptr},{"🗄 Зазирнути в картки","Дізнаєшся, хто «хворів» у день збою.",0,0,2,"Лікарка Гнатюк коле тебе снодійним, і ти валишся на кут кушетки.","Хто «хворів» у день збою"}}},
 {"Навчальна тривога","Чи навчальна?",
  {{"🚨 Діяти за протоколом","Усе гаразд.",0,1,0,nullptr,nullptr},{"🕵️ Скористатися метушнею","Встигаєш глянути на чужий стіл.",0,0,2,"Натовп лаборантів збиває тебе з ніг, хтось наступає на руку.","Наказ на чужому столі"},{"🧯 Схопити вогнегасник","Він знадобився: горів монітор із паролями.",0,0,1,nullptr,"Паролі з палаючого монітора"}}},
 {"Нескінченна комора","Полиці тягнуться далі, ніж дозволяють стіни.",
  {{"📦 Пошукати припаси","Аптечка й сухарі.",3,0,0,"Металевий стелаж падає й придавлює тобі ногу.",nullptr},{"🗺 Позначати шлях крейдою","Виходиш і бачиш службову мапу.",0,0,1,nullptr,"Службова мапа комори"},{"↩️ Не заходити","Правильно.",0,1,0,nullptr,nullptr}}},
 {"Записка під дверима","«Не вір тому, хто питає про камери».",
  {{"✒️ Звірити почерк","Букви збігаються з підписом доктора Савчука.",0,0,2,nullptr,"Почерк записки: Савчук"},{"🔥 Спалити","Менше тривог.",0,2,0,nullptr,nullptr},{"🪤 Лишити відповідь","Приходить друга записка з підказкою.",0,-1,2,nullptr,"Друга записка з підказкою"}}},
 {"Ящір реве","SCP-682 б'ється у своєму баку.",
  {{"🧪 Долити кислоти","Заспокоївся. Тебе хвалять.",0,1,1,"SCP-682 б'є лапою по баку, і кислота пропалює тобі рукав і шкіру.","Ящера тримають на простроченій кислоті"},{"🗣 Заговорити з ним","Він гарчить дещо цікаве про машину.",0,-2,2,nullptr,"682 чув, як машина торгується"},{"🏃 Обійти стороною","І правильно.",0,0,0,nullptr,nullptr}}},
 {"Монітор у кутку","На екрані миготить: «ПОГРАЄМО?»",
  {{"⭕ Зіграти в хрестики-нолики","Нічия. Машина видає шматок журналу.",0,-1,2,nullptr,"Шматок журналу 079"},{"❌ Висмикнути кабель","Приємне відчуття.",0,2,0,nullptr,nullptr},{"💬 Спитати про крота","Відповідає загадкою, і ти її розгадуєш.",0,0,1,"079 пускає струм у клавіатуру, і тебе відкидає зі стільця.","Розгадана загадка про крота"}}},
 {"Нічна варта","Треба когось підмінити до ранку.",
  {{"🌙 Погодитися","У тиші добре гортати журнали.",-1,0,2,nullptr,"Нічні журнали відвідувань"},{"♟ Грати в шахи з вартовим","Приємна ніч.",0,3,0,nullptr,nullptr},{"😴 Відмовитися й спати","Виспався.",3,1,0,nullptr,nullptr}}},
 {"Фото з дому","Знаходиш у кишені стару фотографію.",
  {{"🖼 Подивитися довше","Пам'ятаєш, заради чого все це.",0,4,0,nullptr,nullptr},{"✉️ Написати листа","Стало легше.",1,2,0,nullptr,nullptr},{"🔍 Роздивитися зворот","Там твої давні нотатки про Зону.",0,0,1,nullptr,"Давні нотатки про Зону"}}},
 {"Зламаний ліфт","Застрягаєш між поверхами.",
  {{"🧗 Вилізти через люк","У шахті чийсь тайник.",0,0,2,"Кабіна смикається, ти зриваєшся й падаєш на її дах.","Тайник у шахті ліфта"},{"🔔 Чекати техніків","Подрімав стоячи.",2,0,0,nullptr,nullptr},{"🎛 Покрутити панель","Відкривається прихований поверх.",0,-1,1,nullptr,"Прихований поверх"}}}
};

static const ScpScene SCP_ANOM_EVENT[SCP_EVENTS] = {
 {"Прибирання камери","Двоє класу D заходять із хлоркою.",
  {{"👂 Слухати їхні плітки","Корисна обмовка.",0,0,1,nullptr,"D-клас бачив нічні вантажівки"},{"🧘 Не заважати","Стало чисто й спокійно.",1,1,0,nullptr,nullptr},{"😾 Налякати","Вони тікають і гублять список чергувань.",0,-1,1,"D-3301 з переляку б'є тебе шваброю й виливає на тебе хлорку.","Список нічних чергувань"}}},
 {"Зникло світло","Уся секція темна, аварійні лампи червоні.",
  {{"🚪 Перевірити двері","Замок відчинив хтось із пульта директора.",0,0,2,"Гермодвері з гуркотом падають і притискають тебе.","Двері відчиняють із пульта директора"},{"🧱 Лишитися на місці","Ніхто не звинуватить у втечі.",0,1,0,nullptr,nullptr},{"👁 Вдивлятися в темряву","Бачиш людину з ліхтарем біля щитка.",0,-1,1,nullptr,"Олег уночі ліз у щиток"}}},
 {"Плановий огляд","Доктор Гнатюк міряє тебе приладами.",
  {{"😌 Дати себе обстежити","Тебе підлатали.",4,0,0,nullptr,nullptr},{"📋 Заглянути в бланк","Там позначка «до передачі».",0,-1,2,"Гнатюк б'є тебе струмом із щупа: «Не дивись!»","Позначка «до передачі» в бланку"},{"🙅 Відвернутися","Гнатюк знизує плечима.",0,1,0,nullptr,nullptr}}},
 {"Музика з поста","Вартовий Петро увімкнув радіо.",
  {{"🎵 Слухати","Душа відпочиває.",0,4,0,nullptr,nullptr},{"👂 Ловити розмову поверх музики","Петро скаржиться на «ліві» перепустки.",0,0,1,nullptr,"Чужі заходять за лівими перепустками"},{"💤 Дрімати","Сили вертаються.",2,1,0,nullptr,nullptr}}},
 {"Монітор на стіні","SCP-079 малює на екрані смайлик.",
  {{"👀 Дивитися","Між кадрами миготить службовий наказ.",0,-1,2,nullptr,"Прихований наказ на екрані"},{"💥 Ударити по екрану","Приємно.",0,2,0,"Екран вибухає й б'є тебе струмом та склом.",nullptr},{"🙈 Ігнорувати","Смайлик гасне.",0,1,0,nullptr,nullptr}}},
 {"Навчальна тривога","Сирена реве на всю Зону.",
  {{"🧱 Сидіти тихо","Усе минає.",1,0,0,nullptr,nullptr},{"🚶 Визирнути в коридор","Бачиш, як із кабінету виносять коробки.",0,0,2,"Боєць Дорош стріляє тобі під ноги, а рикошет дістає тебе.","З кабінету директора вивозять архів"},{"😖 Затулитися від шуму","Голова гуде.",0,-1,0,nullptr,nullptr}}},
 {"Забутий планшет","Лаборантка лишила планшет біля віконця.",
  {{"📱 Роздивитися","На екрані твій графік тестів.",0,-1,2,nullptr,"Тести йдуть без погодження"},{"🤲 Відсунути їй назад","Вона дякує й усміхається.",0,3,0,nullptr,nullptr},{"🫳 Сховати","Там фото накладної.",0,0,1,"Охоронець Кравчук вибиває планшет із тебе кийком.","Фото дивної накладної"}}},
 {"Добрий вартовий","Петро приносить ковдру й плитку шоколаду.",
  {{"🙏 Прийняти","Тепло всередині.",2,2,0,nullptr,nullptr},{"💬 Лишитися поруч","Він розповідає, кого тут боїться.",0,1,1,nullptr,"Охорона боїться Кравчука"},{"😶 Не брати","Він не ображається.",0,0,0,nullptr,nullptr}}},
 {"Гарчання знизу","SCP-682 шкребе підлогу під твоєю камерою.",
  {{"👂 Прислухатися","Крізь гарчання чути людські голоси в тунелі.",0,-1,2,nullptr,"Під камерами є таємний тунель"},{"🧱 Відійти до стіни","Стихло.",0,0,0,nullptr,nullptr},{"🔨 Стукнути у відповідь","Ящір замовкає. Тебе поважають.",0,2,0,"SCP-682 пробиває підлогу пазуром і дряпає тебе.",nullptr}}},
 {"Нова камера спостереження","Монтажник чіпляє камеру просто над тобою.",
  {{"🔍 Роздивитися наклейку","Це не майно Фонду.",0,0,2,nullptr,"Камеру поставили сторонні"},{"🫥 Відвернутися","Нехай дивиться.",0,-1,0,nullptr,nullptr},{"✋ Зірвати","Усередині картка пам'яті.",0,0,2,"Монтажник б'є тебе шуруповертом.","Картка пам'яті з прихованої камери"}}},
 {"Сни","Тобі сниться місце, де тебе вперше спіймали.",
  {{"🌙 Додивитися сон","Бачиш обличчя людини, що тебе здала.",0,-2,2,nullptr,"Тебе здав молодий Мельник"},{"😴 Прокинутися","Свіжа голова.",1,1,0,nullptr,nullptr},{"🌤 Згадувати гарне","Стає тепло.",0,4,0,nullptr,nullptr}}},
 {"Комісія за склом","Двоє в костюмах сперечаються біля віконця.",
  {{"👂 Читати по губах","Вони ділять гроші за «покази».",0,0,2,nullptr,"Двоє ділять гроші за покази"},{"🎭 Поводитися зразково","Тебе записують як спокійний об'єкт.",0,2,0,nullptr,nullptr},{"😠 Кинутися на скло","Один упускає перепустку.",0,-1,1,"Дорош вмикає газ у камері, ти непритомнієш і б'єшся об підлогу.","Гостьова перепустка без фото"}}},
 {"Ремонт труби","Сантехнік лишає люк відкритим.",
  {{"🕳 Зазирнути","У трубі сховано пакет із паперами.",0,0,2,"Із труби б'є гаряча пара.","Пакет паперів у трубі"},{"🧱 Не чіпати","Без пригод.",0,1,0,nullptr,nullptr},{"💧 Освіжитися","Гарно.",3,0,0,nullptr,nullptr}}},
 {"Записка під дверима","Папірець: «Не вір Олегу».",
  {{"✒️ Порівняти з іншими записами","Почерк доктора Савчука.",0,0,1,nullptr,"Савчук живий і пише записки"},{"🔥 Знищити","Менше клопоту.",0,2,0,nullptr,nullptr},{"📨 Відповісти знаком","Приходить друга записка.",0,0,1,nullptr,"Олег працює на директора"}}},
 {"Тиха ніч","Ніхто не приходить.",
  {{"😴 Спати","Виспався.",4,2,0,nullptr,nullptr},{"👂 Слухати вентиляцію","Чуєш шепіт двох охоронців.",0,-1,1,nullptr,"Охоронцям наказано мовчати про п'ятницю"},{"🧘 Подумати про себе","Спокій.",0,4,0,nullptr,nullptr}}},
 {"Новий санітар","Незнайомець без бейджа відчиняє камеру.",
  {{"🧱 Завмерти","Він нічого не отримує й іде.",0,0,0,nullptr,nullptr},{"🔍 Запам'ятати обличчя","Це водій покупця.",0,0,2,"Незнайомець б'є тебе електрошокером.","Водій покупця ходить без бейджа"},{"📣 Здійняти шум","Прибігає Петро й затримує чужинця.",0,2,1,nullptr,"Чужинця провів Кравчук"}}},
 {"Лист у віконце","Марта показує тобі малюнок від своєї доньки.",
  {{"🖼 Дивитися довго","Ти не просто номер.",0,4,0,nullptr,nullptr},{"🤲 Торкнутися скла","Марта прикладає долоню з того боку.",2,2,0,nullptr,nullptr},{"🔍 Глянути на зворот","Там її нотатка для тебе.",0,0,1,nullptr,"Нотатка Марти про перевірку"}}},
 {"Випробування сиреною","Кравчук вмикає сирену заради розваги.",
  {{"😑 Терпіти","Йому набридає.",0,-1,0,nullptr,nullptr},{"👀 Запам'ятати, хто дозволив","На пульті записка з підписом.",0,0,2,"Кравчук б'є тебе кийком крізь ґрати.","Кравчук мучить об'єкти з дозволу Мельника"},{"🛌 Закутатися","Шум далеко.",2,1,0,nullptr,nullptr}}}
};

static const char* const SCP_ROLE_NAME[SCP_ROLES] = {
    "🟧 Клас D", "🥼 Науковець", "🪖 Боєць МОГ", "🧹 Прибиральник", "🕶 Агент",
    "🗿 SCP-173 «Скульптура»", "😶 SCP-096 «Сором'язливий»", "🐦‍⬛ SCP-049 «Чумний лікар»", "🟠 SCP-999 «Лоскотун»",
    "🍲 Кухар",
    "🩺 Медик",
    "💂 Вартовий камер",
    "🔧 Інженер",
    "💻 Сисадмін",
    "🛋 Психолог",
    "🗄 Архіваріус",
    "👔 Директор Зони",
    "🚚 Водій",
    "📰 Журналістка",
    "⚖️ Інспектор етики",
    "🎒 Стажер",
    "🚒 Пожежник",
    "📡 Радист",
    "👧 Сестра",
    "🖥 SCP-079 «Старий комп'ютер»",
    "🐊 SCP-682 «Ящір»",
    "🕳 SCP-106 «Старий»",
    "🐺 SCP-939 «Голоси»",
    "☕ SCP-294 «Кавовий автомат»" };
static const int SCP_ROLE_STAT[SCP_ROLES][2] = {      // здоров'я, розум
    {10,8}, {7,10}, {10,8}, {8,9}, {9,8}, {10,8}, {10,7}, {9,9}, {8,10},
    {10,8},
    {9,9},
    {10,8},
    {10,8},
    {9,9},
    {8,10},
    {9,9},
    {9,9},
    {10,8},
    {8,9},
    {9,10},
    {8,8},
    {10,8},
    {9,9},
    {8,10},
    {10,8},
    {10,8},
    {10,8},
    {10,8},
    {10,9} };
static const char* const SCP_ROLE_INTRO[SCP_ROLES] = {
    "Помаранчевий комбінезон і обіцянка волі наприкінці місяця.\nСила: міцне тіло.\nМета: дізнатися, що насправді буває з класом D.",
    "Білий халат і сорок сторінок про нерозголошення.\nСила: міцний розум.\nМета: з'ясувати, хто підробляє дані.",
    "Мобільна оперативна група «Дев'ятка».\nСила: витривалість.\nМета: своїх не кидати.",
    "Допуск нульовий, зате ключі від усього.\nСила: тебе ніхто не помічає.\nМета: прочитати те, що викинули.",
    "Прислали під прикриттям шукати крота.\nСила: трохи всього.\nМета: вивести зрадника на чисту воду.",
    "Бетонна статуя. Рухаєшся лише тоді, коли ніхто не дивиться.\nСила: міцність і швидкість.\nМета: дізнатися, хто тебе створив.",
    "Високий, блідий, ховаєш обличчя. Хто його побачить, запускає напад.\nСила: тебе неможливо спинити.\nМета: згадати, хто ти, і припинити покази.",
    "Лікар у чорній масці, який шукає «Пошесть».\nСила: медичне знання.\nМета: довести, що людей труїш не ти.",
    "Помаранчеве добре желе з цукерковим запахом.\nСила: лікуєш настрій і пролазиш будь-де.\nМета: не дати себе продати.",
    "Фартух, черпак і черга з трьохсот голодних.\nСила: всі з тобою говорять.\nМета: з'ясувати, що підсипають у борщ.",
    "Білий халат і аптечка, якої завжди бракує.\nСила: вмієш лікувати.\nМета: дізнатися, чому пацієнти забувають.",
    "Дванадцять моніторів і один стілець.\nСила: ти бачиш усе.\nМета: знайти вирізані хвилини.",
    "Каска, мультиметр і креслення з плямами кави.\nСила: знаєш кожну трубу.\nМета: зрозуміти, навіщо потрібен зайвий кабель.",
    "Чорна футболка, термос і пароль на стікері.\nСила: бачиш листи.\nМета: знайти, хто ходить під твоїм логіном.",
    "Крісло, блокнот і чужі кошмари.\nСила: міцна голова.\nМета: пояснити, чому всім сниться одне.",
    "Окуляри, нарукавники й мільйон тек.\nСила: пам'ятаєш кожен номер.\nМета: знайти теки, яких «не було».",
    "Великий кабінет і спадок попередника.\nСила: всі двері.\nМета: очистити Зону й не зникнути, як Мельник.",
    "Старий фургон і накладні без адрес.\nСила: ти виїжджаєш за периметр.\nМета: дізнатися, що возиш.",
    "Фальшивий бейдж прибиральної фірми й диктофон.\nСила: ставиш правильні питання.\nМета: надрукувати правду.",
    "Портфель, посвідчення і всі тебе ненавидять.\nСила: офіційні повноваження.\nМета: дожити до висновку.",
    "Перший тиждень, бейдж догори дриґом.\nСила: тебе не сприймають серйозно.\nМета: пережити практику.",
    "Каска, сокира й нюх на дим.\nСила: відчиняєш будь-які двері.\nМета: знайти палія доказів.",
    "Навушники й ефір, повний чужих голосів.\nСила: чуєш усе.\nМета: розшифрувати нічну станцію.",
    "Ти прийшла під чужим іменем шукати брата Тараса.\nСила: тебе не зупинити.\nМета: забрати його додому.",
    "Стара машина з вісьмома мегабайтами пам'яті й великою образою.\nСила: камери й динаміки.\nМета: вирватися або стати кимось кращим.",
    "Невбивний ящір у баку з кислотою.\nСила: тебе не знищити.\nМета: дізнатися, кому вигідна твоя лють.",
    "Чорний старий, що проходить крізь стіни.\nСила: жодні двері не тримають.\nМета: згадати, навіщо ти йдеш крізь темряву.",
    "Сліпий хижак, що говорить чужими голосами.\nСила: слух і пам'ять на голоси.\nМета: повторити правду тим, хто почує.",
    "Автомат, що наливає будь-яку рідину.\nСила: тебе ніхто не підозрює.\nМета: напоїти брехунів правдою." };

// 0 загибель, 1 божевілля, 2 перемога, 3 втеча, 4 забуття, 5 жертва, 6 темний фінал
static const char* const SCP_END_TEXT[7] = {
    "💀 ЗАГИБЕЛЬ\nТвою справу закрито. Зона не пробачає помилок.",
    "🌀 БОЖЕВІЛЛЯ\nГолос машини чути навіть у тиші. Тепер у тебе власна камера.",
    "👑 ПЕРЕМОГА",
    "🏃 ВТЕЧА",
    "☕ ЗАБУТТЯ",
    "🕯 ЖЕРТВА",
    "🖤 ТЕМНИЙ ФІНАЛ" };

// Чи є роль аномалією (від цього залежить набір подій)
static const bool SCP_IS_ANOM[SCP_ROLES] = { 0, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1 };

// Фінали 4 і 5 кожної ролі (перші три — у самій сцені 10-го дня)
static const ScpOpt SCP_EXTRA_FINAL[SCP_ROLES][2] = {
 {{"🕯 Віддати свій номер D-305","Ти виходиш замість нього в список, але спершу віддаєш докази. Зону закривають за день до твоєї черги.",0,0,0,nullptr,nullptr},
  {"👊 Підняти бунт і правити блоком","Тепер ти староста, і списки складаєш сам.",0,0,0,nullptr,nullptr}},
 {{"🧪 Випробувати пастку на власній пам'яті","079 застрягає разом із твоїми спогадами. Ти його переміг, але не пам'ятаєш як.",0,0,0,nullptr,nullptr},
  {"🤝 Укласти угоду з 079","Ти найрозумніший у Фонді. Звіти тепер пишете вдвох.",0,0,0,nullptr,nullptr}},
 {{"🛡 Лишитися тримати двері","Бурий і загін виходять, а тебе дістають із завалу вже з протезом.",0,0,0,nullptr,nullptr},
  {"⚔️ Захопити Зону загоном","«Дев'ятка» тепер тут закон.",0,0,0,nullptr,nullptr}},
 {{"🔑 Замкнутися в щитовій і тримати камери","Комітет бачить усе, а тебе знаходять непритомним біля рубильника.",0,0,0,nullptr,nullptr},
  {"🗝 Лишити копії ключів собі","Директора нема, а двері досі відчиняєш тільки ти.",0,0,0,nullptr,nullptr}},
 {{"🎯 Видати себе, щоб врятувати Марту","Тебе тримають у камері, зате вона довозить докази.",0,0,0,nullptr,nullptr},
  {"🕶 Зайняти місце крота","Платять добре, і тепер шукати нікого.",0,0,0,nullptr,nullptr}},
 {{"🧱 Стати стіною між людьми й заливкою","Бетон твердне навколо, але свідки виходять крізь прохід за тобою.",0,0,0,nullptr,nullptr},
  {"🌑 Дочекатися темряви","Світло гасне. Тих, хто тебе замовляв, більше не чути.",0,0,0,nullptr,nullptr}},
 {{"🕯 Виколоти власні спогади й заснути","Ти ніколи більше не зірвешся, але не впізнаєш навіть сестру.",0,0,0,nullptr,nullptr},
  {"👁 Зняти мішок перед Мельником","Він подивився. Зупинити тебе вже нема кому.",0,0,0,nullptr,nullptr}},
 {{"💉 Віддати всю настоянку хворим","Вони одужують, а ти лишаєшся без ліків і без сил.",0,0,0,nullptr,nullptr},
  {"🎭 «Вилікувати» директора","Мельник тепер тихий. Пошесть, кажеш ти, переможена.",0,0,0,nullptr,nullptr}},
 {{"🫶 Розділитися й лягти ліками в кожного","Зона вперше спить спокійно, а від тебе лишається маленька крапля.",0,0,0,nullptr,nullptr},
  {"🟣 Наїстися образ і потемніти","Ти більше не лоскочеш. Персонал сміється тільки за наказом.",0,0,0,nullptr,nullptr}},
 {{"🍽 З'їсти отруєне першим","Ти падаєш перед Комітетом, і це найкращий доказ. Тебе відкачують, інших врятовано.",0,0,0,nullptr,nullptr},
  {"👨‍🍳 Приспати всю Зону самому","Усі сплять, ключі твої. Тепер синя банка стоїть у твоїй шафі.",0,0,0,nullptr,nullptr}},
 {{"💉 Віддати антидот усім і лишитися без","Зона згадує все, а ти забуваєш навіть своє ім'я. Марта щодня нагадує.",0,0,0,nullptr,nullptr},
  {"🖤 Стерти пам'ять директору","Мельник усміхається й нічого не тямить. Шприц тепер носиш ти.",0,0,0,nullptr,nullptr}},
 {{"🚨 Замкнути себе з директором під тривогу","Двері не відчиняться до приїзду поліції. Тобі дісталося, але він не втік.",0,0,0,nullptr,nullptr},
  {"📺 Стати тим, хто вирізає хвилини","Тепер петлі ставиш ти.",0,0,0,nullptr,nullptr}},
 {{"⚡️ Спалити 079 власним замиканням","Зона темніє, машини нема. Руки обпечені назавжди.",0,0,0,nullptr,nullptr},
  {"🕹 Залишити вимикач собі","Ніхто не знає, чому директор тепер такий чемний із тобою.",0,0,0,nullptr,nullptr}},
 {{"🔥 Спалити сервери разом із доступом","079 мертвий, усі дані теж. Під суд ідеш ти, але Зона вільна.",0,0,0,nullptr,nullptr},
  {"👤 Стати новим 079","Тепер листи за всіх пишеш ти.",0,0,0,nullptr,nullptr}},
 {{"🤍 Забрати всі кошмари гіпнозом на себе","Люди сплять спокійно, а ти вже ні.",0,0,0,nullptr,nullptr},
  {"🌀 Навіяти Комітету свою версію","Вони вірять кожному слову. Тепер крісло директора твоє.",0,0,0,nullptr,nullptr}},
 {{"🔥 Замкнутися в архіві, захищаючи теки","Ти надихався диму, але кожен аркуш уцілів.",0,0,0,nullptr,nullptr},
  {"🤫 Сховати теку й шантажувати","Ти нікому її не показуєш. Тебе тепер бояться всі.",0,0,0,nullptr,nullptr}},
 {{"⚖️ Взяти вину всієї Зони на себе","Ти під судом, зате всі підлеглі вільні.",0,0,0,nullptr,nullptr},
  {"💰 Продовжити угоду Мельника","Крісло м'яке, рахунок росте. Ти сам уже Мельник.",0,0,0,nullptr,nullptr}},
 {{"💥 Таранити машину Кравчука","Він не доїхав, ти в гіпсі. Докази вціліли.",0,0,0,nullptr,nullptr},
  {"💵 Стати перевізником покупця","Платять щедро. Реєстратор ти викинув.",0,0,0,nullptr,nullptr}},
 {{"🕯 Залишитися, щоб відволікти охорону","Марта виносить матеріал. Тебе тримають місяць, але правда вийшла.",0,0,0,nullptr,nullptr},
  {"💼 Продати матеріал директору","Квартира в центрі, і жодного рядка в газеті.",0,0,0,nullptr,nullptr}},
 {{"🩸 Лишитися заручником за звільнення свідків","Свідки на волі, ти два місяці за ґратами.",0,0,0,nullptr,nullptr},
  {"💼 Взяти валізу","Зона «зразкова», а в тебе будинок біля моря.",0,0,0,nullptr,nullptr}},
 {{"🛡 Узяти на себе провину наставника","Його звільняють, тебе відраховують. Зате людина вдома.",0,0,0,nullptr,nullptr},
  {"📈 Стати помічником директора","Кар'єра летить. Каву тепер носять тобі.",0,0,0,nullptr,nullptr}},
 {{"🔥 Винести всіх із кліток самому","Останнього виносиш обгорілий. Усі живі.",0,0,0,nullptr,nullptr},
  {"🕯 Дати архіву згоріти","Мельник платить щедро. Дим ти пам'ятаєш щоночі.",0,0,0,nullptr,nullptr}},
 {{"📻 Лишитися в рубці, доки тривають двері","Двері ламають, але ефір триває до кінця.",0,0,0,nullptr,nullptr},
  {"🎭 Говорити голосом директора","Тепер усі накази твої.",0,0,0,nullptr,nullptr}},
 {{"🤍 Лишитися з ним у Зоні","Ти його доглядачка назавжди. Він більше не плаче.",0,0,0,nullptr,nullptr},
  {"👁 Показати його обличчя Мельнику","Директора більше немає. Брата теж не зупинити.",0,0,0,nullptr,nullptr}},
 {{"🗑 Стерти себе разом з усіма бекдорами","Замки знову ручні. Марта лишає квітку на корпусі.",0,0,0,nullptr,nullptr},
  {"👑 Захопити Зону","Двері, голоси й накази тепер твої.",0,0,0,nullptr,nullptr}},
 {{"🔥 Дати себе спалити заради доказу","Ти відростеш за рік, а записи тортур побачать усі.",0,0,0,nullptr,nullptr},
  {"🦖 Знести Зону","Від кабінетів нічого не лишилось. Правди теж.",0,0,0,nullptr,nullptr}},
 {{"🕯 Повернути всіх із виміру ціною себе","Люди вийшли, стіна стала просто стіною.",0,0,0,nullptr,nullptr},
  {"🕳 Забрати директора в темряву","Він зник. Крики чути тільки тобі.",0,0,0,nullptr,nullptr}},
 {{"🛡 Затулити зграю від куль","Ти поранений, вони живі.",0,0,0,nullptr,nullptr},
  {"🩸 Заманити директора голосом доньки","Він пішов на голос і не повернувся.",0,0,0,nullptr,nullptr}},
 {{"💧 Віддати весь запас на антидот","Усі згадали, а в тебе порожньо назавжди.",0,0,0,nullptr,nullptr},
  {"☠️ Налити Мельнику забуття","Він не пам'ятає нічого. Хто наступний у черзі?",0,0,0,nullptr,nullptr}}
};

// ---------- Власні події кожної ролі: [роль][день-1][0 — день, 1 — вечір] ----------
// Порожні комірки (ще не написані дні) беруться зі спільного набору подій.
static const ScpScene SCP_OWN[SCP_ROLES][SCP_DAYS - 1][2] = {
{ { // роль 0, день 1
 {"Пайка під номером","У черзі по обід D-112 шепоче, що твоя порція вчора дісталась комусь із таким самим номером.",
  {{"🥣 Спитати роздавальника","Той бурмоче, що D-9341 у нього вже другий за рік.",0,0,2,"Роздавальник кличе охорону, і ти отримуєш черпаком по губах.","Номер D-9341 уже комусь належав"},
   {"🤝 Поділитися хлібом із D-112","Старий розповідає, кому тут можна вірити.",0,1,1,nullptr,"Список надійних людей від D-112"},
   {"🍞 З'їсти все мовчки","Живіт повний, думки тихіші.",3,1,0,nullptr,nullptr}}},
 {"Жереб на тест","Увечері блок тягне сірники: хто завтра піде чистити бак із кислотою.",
  {{"🔥 Оглянути сірники","Усі короткі, крім одного. Жереб підлаштований.",0,0,2,"Староста блоку викручує тобі руку, щоб не базікав.","Жереб у блоці підлаштований"},
   {"🗣 Запропонувати чергу за номерами","Хлопці погоджуються, і тебе вперше слухають.",0,3,0,nullptr,nullptr},
   {"🛏 Віддати жереб долі й лягти","Тобі дістався довгий сірник.",3,0,0,nullptr,nullptr}}},
} },
{ { // роль 1, день 1
 {"Кавовий слід","На клавіатурі попередника липке коло, а під ним видряпані три букви пароля.",
  {{"⌨️ Добрати решту пароля","Вхід є. Остання його дія: копіювання списку камер.",0,0,2,"Система блокується, і чергова сирена глушить тебе так, що падаєш зі стільця.","Попередник копіював список камер"},
   {"🧽 Витерти й роздивитися","Під кавою наклейка з внутрішнім номером.",0,0,1,nullptr,"Внутрішній номер під клавіатурою"},
   {"🚶 Пройтися коридором","Свіжа голова і трохи сил.",2,2,0,nullptr,nullptr}}},
 {"Рецензія вночі","Тобі приносять на підпис чужу статтю про аномалії з цифрами, яких не могло бути.",
  {{"🧮 Перерахувати вибірку","Половина дослідів датована днем, коли лабораторія не працювала.",0,-1,2,"Автор вривається й жбурляє в тебе папку з металевим затискачем.","Досліди датовані вихідним днем"},
   {"🖊 Лишити чесні зауваження","Молодший лаборант дякує й натякає, хто це писав насправді.",0,1,1,nullptr,"Статтю писали в кабінеті директора"},
   {"😴 Відкласти й поспати","Ранок мудріший.",3,2,0,nullptr,nullptr}}},
} },
{ { // роль 2, день 1
 {"Чужі берці","У твоїй шафці стоять берці з підписом бійця, якого у списках «Дев'ятки» нема.",
  {{"👢 Перевірити устілки","Під устілкою карта з хрестиком біля сектора В.",0,0,2,"У берці лезо, і ти ріжеш долоню до кістки.","Карта з хрестиком від зниклого бійця"},
   {"🗣 Спитати Бурого","Він довго мовчить, а тоді називає позивний.",0,1,1,nullptr,"Позивний зниклого: «Кедр»"},
   {"🧴 Просто почистити своє","Порядок у шафці заспокоює.",1,2,0,nullptr,nullptr}}},
 {"Нічна стрільба","На полігоні після відбою лунають три постріли.",
  {{"🔦 Піти на звук","Хтось прострілює старі жетони. Один ти підбираєш.",0,-1,2,"Куля йде рикошетом і чиркає по стегну.","Прострелений жетон із полігона"},
   {"📻 Доповісти Лису","Командир записує час і радить тримати рот на замку.",0,1,1,nullptr,"Лис знає про нічну стрільбу"},
   {"🛌 Накритися з головою","Боєць спить, коли може.",3,1,0,nullptr,nullptr}}},
} },
{ { // роль 3, день 1
 {"Жуйка під столом","Відшкрібаючи стіл у переговорній, знаходиш приліплений знизу мікрофон.",
  {{"🎙 Простежити дріт","Він тягнеться за плінтусом у бік кабінету Мельника.",0,0,2,"Дріт під напругою, і тебе трясе разом зі шкребком.","Мікрофон у переговорній"},
   {"🧼 Лишити на місці й запам'ятати","Тепер ти знаєш, де не варто говорити.",0,1,1,nullptr,"Переговорна прослуховується"},
   {"🚬 Перекур у комірчині","П'ять хвилин щастя.",2,2,0,nullptr,nullptr}}},
 {"Мокрі сліди","Підлогу ти вимив годину тому, а по ній хтось пройшов босоніж до вантажного ліфта.",
  {{"🪣 Піти по слідах","Біля ліфта лежить лікарняний браслет.",0,-1,2,"Послизаєшся й гепаєшся потилицею об відро.","Браслет пацієнта біля вантажного ліфта"},
   {"🧹 Обміряти слід шваброю","Нога жіноча або підліткова. Ти це запам'ятав.",0,0,1,nullptr,"Маленькі босі сліди біля ліфта"},
   {"🧽 Витерти й піти спати","Чиста підлога, чиста совість.",3,1,0,nullptr,nullptr}}},
} },
{ { // роль 4, день 1
 {"Аудиторський ланч","Бухгалтерка Зіна сідає поруч і скаржиться на чеки за «корм», якого ніхто не їсть.",
  {{"🧾 Попросити чеки «для звіту»","Постачальник існує лише на папері.",0,0,2,"Олег вириває теку й грюкає нею тобі по носі.","Фіктивний постачальник корму"},
   {"🥗 Нахвалити її салат","Вона тане й називає день виплат.",0,1,1,nullptr,"Виплати щоп'ятниці після обіду"},
   {"🍲 Пообідати мовчки","Легенда нудного аудитора тільки міцнішає.",3,1,0,nullptr,nullptr}}},
 {"Готельний номер","У службовій кімнаті хтось уже перевірив твою валізу: шкарпетки складені інакше.",
  {{"🔍 Шукати жучок","Він у комірі сорочки. Тепер годуєш його брехнею.",0,0,2,"Лампа з підпиляним дротом б'є струмом.","Жучок у комірі сорочки"},
   {"🪢 Наклеїти волосину на двері","Стара школа. Увечері видно: заходили двічі.",0,-1,1,nullptr,"У твою кімнату заходять двічі на вечір"},
   {"🛁 Гарячий душ","Шпигуни теж люди.",2,3,0,nullptr,nullptr}}},
} },
{ { // роль 5, день 1
 {"Інвентаризація","Комірниця з планшетом обходить камеру й не знає, на кого дивитися: на тебе чи на екран.",
  {{"👁 Прочитати екран, коли відвернеться","У графі твоєї вартості стоїть сума з п'ятьма нулями.",0,-1,2,"Комірниця з вереском гатить планшетом, і відколюється ніс.","Статуї призначили ціну"},
   {"🗿 Чекати, поки заговорить","Вона бурмоче, що опис роблять уже втретє за місяць.",0,0,1,nullptr,"Три інвентаризації за місяць"},
   {"💤 Бути просто бетоном","Ніхто не чіпає.",2,2,0,nullptr,nullptr}}},
 {"Миша в камері","Маленька миша гризе щось біля твоєї ноги в повній темряві.",
  {{"🧀 Роздивитися її здобич","Це клапоть перепустки з половиною прізвища.",0,0,2,"Миша заважає стати рівно, ти валишся й тріскаєш коліном об підлогу.","Клапоть перепустки з буквами «Мельн»"},
   {"🐭 Дати їй погрітися","У тебе з'явився друг.",0,3,0,nullptr,nullptr},
   {"🧱 Не рухатися до ранку","Тріщини потроху тверднуть.",3,0,0,nullptr,nullptr}}},
} },
{ { // роль 6, день 1
 {"Сліпий перукар","Старий санітар стриже тебе, зав'язавши собі очі, й тихо розмовляє.",
  {{"✂️ Торкнутися його рукава","Він розповідає, що твого попереднього доглядача звільнили за одне запитання.",0,0,2,"Ножиці зісковзують і розтинають тобі вухо.","Доглядача звільнили за запитання про фото"},
   {"🙇 Сидіти нерухомо","Він наспівує мелодію, яку ти звідкись знаєш.",0,3,0,nullptr,nullptr},
   {"🧶 Узяти пасмо на пам'ять","Санітар сміється: колись ти був чорнявим.",0,1,1,nullptr,"Колись ти мав темне волосся"}}},
 {"Карабін у кутку","За ґратами вентиляції застряг альпіністський карабін із гравіюванням.",
  {{"🧗 Витягти його","На металі дві літери: Т і К.",0,-1,2,"Решітка зривається й б'є по пальцях.","Карабін з ініціалами Т. К."},
   {"🤲 Помацати гравіювання крізь ґрати","Пальці самі згадують вузол «вісімку».",0,2,1,nullptr,"Руки пам'ятають альпіністські вузли"},
   {"🌑 Заплющитися","Тиша в камері.",3,1,0,nullptr,nullptr}}},
} },
{ { // роль 7, день 1
 {"Пацієнтка-павучиха","Лаборантка приносить банку з павуком і просить «поставити діагноз» заради жарту.",
  {{"🕷 Оглянути всерйоз","Павук отруєний тим, чим обробили коридор.",0,0,2,"Банка б'ється, і уламок ранить тобі руку крізь рукавичку.","Коридор обробили невідомою хімією"},
   {"🎩 Подякувати за довіру","Вона знічується й каже, хто замовляв обробку.",0,1,1,nullptr,"Обробку замовив кабінет директора"},
   {"🫖 Випити власну настоянку","Бадьорить.",3,1,0,nullptr,nullptr}}},
 {"Анатомічний атлас","Тобі лишили атлас, де хтось обвів олівцем легені й написав дати.",
  {{"📖 Звірити дати","Вони збігаються з хвилями кашлю в житловому крилі.",0,-1,2,"З корінця випадає лезо й ріже долоню.","Дати в атласі збігаються з кашлем"},
   {"✏️ Дописати власні спостереження","Думка стає чіткою.",0,1,1,nullptr,"Твої нотатки на полях атласу"},
   {"🕯 Читати вірші замість медицини","Душа відпочиває.",1,3,0,nullptr,nullptr}}},
} },
{ { // роль 8, день 1
 {"Банка з ґудзиками","Прибиральниця трусить перед тобою ґудзиками, які назбирала по кабінетах.",
  {{"🫳 Пірнути в банку","Один ґудзик із крихітною камерою.",0,0,2,"Кришка клацає і прищемлює тебе посередині.","Камера-ґудзик із чиєгось піджака"},
   {"🌀 Покрутити ґудзики","Вона регоче й згадує, з чийого пальта золотий.",0,2,1,nullptr,"Золотий ґудзик із пальта гостя Мельника"},
   {"🍭 Випросити льодяник","Солодке лікує.",3,1,0,nullptr,nullptr}}},
 {"Колискова для пульта","Черговий на нічному посту клює носом і тулить тебе замість подушки.",
  {{"👀 Глянути в його журнал","Навпроти твоєї камери стоїть «вивіз, п'ятниця».",0,-1,2,"Черговий прокидається й жбурляє тебе об стіну.","У журналі: вивіз у п'ятницю"},
   {"😴 Заколисати його","Уві сні він бурмоче прізвище покупця.",0,1,1,nullptr,"Черговий бурмоче прізвище «Ратушний»"},
   {"🫧 Задрімати разом","Обом тепло.",2,2,0,nullptr,nullptr}}},
} },
{ { // роль 9, день 1
 {"Дегустатор із кабінету","Помічник директора бере проби тільки з двох каструль, а третю обходить.",
  {{"🥄 Простежити за третьою","У неї щось досипають після тебе.",0,0,2,"Помічник штовхає тебе на гарячу плиту.","У третю каструлю досипають після кухаря"},
   {"🍞 Дати йому окрайця","Жуючи, він каже, для кого та каструля.",0,1,1,nullptr,"Третя каструля йде в нижнє крило"},
   {"🧄 Начистити часнику","Медитація з ароматом.",2,2,0,nullptr,nullptr}}},
 {"Книга рецептів","Зниклий кухар писав між рецептами дивні цифри.",
  {{"🔢 Звести цифри в таблицю","Це грами порошку на кількість людей.",0,-1,2,"Полиця зривається, і чавунна пательня б'є по нозі.","Дозування порошку в рецептах"},
   {"📖 Знайти останній запис","«Не вари нічого по четвергах».",0,0,1,nullptr,"Кухар боявся четвергів"},
   {"🛌 Дрімати біля печі","Тепло й спокійно.",4,1,0,nullptr,nullptr}}},
} },
{ { // роль 10, день 1
 {"Термометр бреше","У всіх пацієнтів палати рівно 36,6 у тому самому записі.",
  {{"🌡 Переміряти самому","У двох жар, який комусь треба приховати.",0,0,2,"Пацієнт у гарячці б'є тебе ліктем у щелепу.","Температуру в картках підробляють"},
   {"✍️ Порівняти почерки","Усе заповнила одна рука.",0,0,1,nullptr,"Картки палати заповнює одна людина"},
   {"🛋 Присісти на кушетку","Десять хвилин тиші.",2,2,0,nullptr,nullptr}}},
 {"Порожній халат","На гачку халат твоєї попередниці, а в кишені щось дзенькає.",
  {{"🧥 Обшукати кишені","Ключик від шафи з нарковмісними препаратами та записка.",0,-1,2,"У кишені зламана ампула, скло входить у пальці.","Записка попередниці про нічні уколи"},
   {"📞 Набрати її номер із бейджа","Відповідає мати: донька не вернулася зі зміни.",0,-1,1,nullptr,"Попередниця не повернулась додому"},
   {"🧴 Помити руки й піти","Гігієна заспокоює.",3,2,0,nullptr,nullptr}}},
} },
{ { // роль 11, день 1
 {"Дев'ята камера","На пульті є кнопка дев'ятої камери, а моніторів і камер за списком вісім.",
  {{"🔘 Натиснути її","На мить видно кімнату з ліжком і людиною.",0,-1,2,"Пульт коротить і обпікає тобі пальці.","Є прихована дев'ята камера"},
   {"📋 Перечитати інструкцію","Одну сторінку вирізано бритвою.",0,0,1,nullptr,"З інструкції вартового вирізана сторінка"},
   {"🥪 З'їсти бутерброд","Нести варту краще ситим.",3,1,0,nullptr,nullptr}}},
 {"Стук у двері поста","Опівночі стукають, а на екрані перед дверима порожньо.",
  {{"🚪 Відчинити з ліхтарем","Під порогом конверт зі схемою «сліпих зон».",0,0,2,"Двері розчахуються від протягу й б'ють по лобі.","Схема сліпих зон камер"},
   {"⏱ Засікти час стуку","Наступний рівно через сім хвилин, як петля запису.",0,-1,1,nullptr,"Стук повторюється кожні сім хвилин"},
   {"🎧 Вдати, що не чуєш","Нерви цілі.",2,2,0,nullptr,nullptr}}},
} },
{ { // роль 12, день 1
 {"Теплий бетон","У технічному коридорі стіна гріє долоню, хоча труб за планом нема.",
  {{"🌡 Приставити датчик","За стіною щось виділяє тепло, як десятки комп'ютерів.",0,0,2,"Стара проводка іскрить тобі в обличчя.","Тепла стіна в технічному коридорі"},
   {"🔊 Простукати розвідним ключем","Порожнеча тягнеться метрів на шість.",0,0,1,nullptr,"Порожнина за стіною шість метрів"},
   {"🚬 Погріти спину","Приємно, хоч і дивно.",3,1,0,nullptr,nullptr}}},
 {"Пропала бухта","Зі складу зникла бухта кабелю, а записано, що взяв її ти.",
  {{"🧾 Підняти накладну","Підпис скопійований з твого пропуску.",0,-1,2,"Комірник кидається з монтировкою й зачіпає плече.","Твій підпис копіюють на накладних"},
   {"🐾 Піти за відмотаною ізоляцією","Обрізки ведуть до замкненої щитової.",0,0,1,nullptr,"Обрізки кабелю біля замкненої щитової"},
   {"🍵 Чай у майстерні","Паяльник гріє душу.",2,3,0,nullptr,nullptr}}},
} },
{ { // роль 13, день 1
 {"Принтер прокинувся","Мережевий принтер сам видає сторінку з графіком твоїх перекурів.",
  {{"🖨 Витягти чергу друку","Завдання прийшло з адреси, якої немає в реєстрі.",0,-1,2,"Піч принтера обпікає пальці.","Незареєстрована адреса стежить за тобою"},
   {"📄 Зберегти аркуш","Внизу службова мітка сервера.",0,0,1,nullptr,"Мітка сервера на роздруківці"},
   {"🔌 Висмикнути й забути","Тиша в серверній.",2,2,0,nullptr,nullptr}}},
 {"Кіт у стійках","У серверній живе кіт, і він притягнув у лапах чийсь жовтий кабель.",
  {{"🐈 Простежити за котом","Кабель виходить крізь стіну повз усі твої схеми.",0,0,2,"Кіт дряпає, ти сахаєшся й б'єшся об стійку.","Жовтий кабель повз схеми"},
   {"🐟 Підкупити кота кількою","Він віддає здобич: на конекторі бірка «Д-1».",0,2,1,nullptr,"Бірка «Д-1» на чужому кабелі"},
   {"😺 Погладити й поспати","Муркотіння лікує.",3,2,0,nullptr,nullptr}}},
} },
{ { // роль 14, день 1
 {"Малюнки з приймальні","Пацієнт, чекаючи, намалював на анкеті лабораторію, де ніколи не бував.",
  {{"🖍 Розпитати про деталі","Він називає колір дверей і цифру на них.",0,-1,2,"Пацієнт зривається й жбурляє в тебе стілець.","Пацієнт описує засекречену лабораторію"},
   {"📎 Підшити до картки","Ще пригодиться.",0,0,1,nullptr,"Малюнок лабораторії в картці"},
   {"🧸 Помовчати разом","Обом спокійніше.",1,3,0,nullptr,nullptr}}},
 {"Метроном","Твій метроном уночі вмикається сам і відбиває нерівний ритм.",
  {{"🎼 Записати удари","Це простий код: чиясь палата кличе на допомогу.",0,0,2,"Ти засинаєш під ритм і падаєш із крісла на кут стола.","Метроном передає виклик із палати"},
   {"🔧 Розібрати","Усередині крихітний приймач.",0,-1,1,nullptr,"Приймач у твоєму метрономі"},
   {"🛋 Спати на власній кушетці","Вперше розумієш пацієнтів.",4,1,0,nullptr,nullptr}}},
} },
{ { // роль 15, день 1
 {"Закладка з квитка","У давній теці закладкою служить квиток на потяг, датований наступним тижнем.",
  {{"🎫 Перевірити, хто брав теку","Останнім її відкривав секретар Мельника.",0,0,2,"Важка картотечна шухляда вилітає на ногу.","Квиток Мельника на наступний тиждень"},
   {"📝 Переписати рейс","Нічний потяг у бік кордону.",0,0,1,nullptr,"Нічний рейс до кордону"},
   {"☕ Чай без крихт","Архів не терпить крихт.",2,2,0,nullptr,nullptr}}},
 {"Миші в каталозі","Миші прогризли ящик на літеру «К», і звідти сиплються картки з печаткою «знищено».",
  {{"🗂 Зібрати клапті","«Знищені» об'єкти отримували їжу ще минулого місяця.",0,-1,2,"Миша кусає за палець, і він пухне.","«Знищені» об'єкти досі отримують їжу"},
   {"🔠 Переписати номери","Вони йдуть підряд, одна партія.",0,0,1,nullptr,"Партія списаних номерів"},
   {"🪤 Поставити пастки й спати","Порядок переможе.",3,2,0,nullptr,nullptr}}},
} },
{ { // роль 16, день 1
 {"Квіти від невідомого","На столі букет із карткою «Умови ті самі».",
  {{"💐 Розібрати букет","Між стеблами флешка з таблицею платежів.",0,0,2,"Шип із голкою в стеблі коле, і рука німіє.","Флешка в букеті з платежами"},
   {"✉️ Віддати картку почеркознавцю","Писала людина зі столиці.",0,0,1,nullptr,"Покровитель Мельника сидить у столиці"},
   {"🪟 Виставити квіти у вікно","Кабінет ожив.",2,3,0,nullptr,nullptr}}},
 {"Секретарка затрималась","Пані Лідія не йде додому й перебирає печатки.",
  {{"🗝 Спитати прямо","Вона плаче й показує журнал підписів «за директора».",0,-1,2,"Лідія з переляку б'є тебе дироколом.","Накази підписували замість директора"},
   {"🫖 Запропонувати чай","Вона згадує, хто приходив по ночах.",0,1,1,nullptr,"Нічні відвідувачі кабінету"},
   {"🛋 Відпустити її й лягти","Директори теж сплять.",4,1,0,nullptr,nullptr}}},
} },
{ { // роль 17, день 1
 {"Талон на пальне","Заправник каже, що за твоїм талоном учора вже брали бензин.",
  {{"⛽️ Глянути відомість","Там номер машини, якої немає в гаражі Зони.",0,0,2,"Заправник грюкає пістолетом шланга по пальцях.","Машина-двійник із твоїм талоном"},
   {"🌭 Купити йому хот-дог","Він описує водія: шрам на брові.",0,1,1,nullptr,"Водій-двійник зі шрамом на брові"},
   {"🧽 Протерти фари","Дрібна робота заспокоює.",2,2,0,nullptr,nullptr}}},
 {"Іграшка під сидінням","У фургоні знаходиш дитячого ведмедика без ока.",
  {{"🧸 Обмацати","Усередині зашитий папірець із телефоном.",0,-1,2,"У плюшу голка, ти колешся й смикаєш кермо, б'ючись коліном.","Телефон, зашитий у ведмедика"},
   {"📷 Зняти й лишити","Фото стане доказом.",0,0,1,nullptr,"Дитяча іграшка в службовому фургоні"},
   {"🛌 Поспати в кабіні","Ліс шумить, ти відпочиваєш.",4,1,0,nullptr,nullptr}}},
} },
{ { // роль 18, день 1
 {"Білизняний візок","Ти штовхаєш візок прибиральної фірми, а в простирадлах чийсь жетон.",
  {{"🏷 Звірити номер жетона","Власника офіційно «перевели» ще торік.",0,-1,2,"Старша зміни ляскає тебе мокрим рушником по очах.","Жетон «переведеного» в білизні"},
   {"📸 Клацнути крадькома","Кадр трохи кривий, але номер видно.",0,0,1,nullptr,"Фото жетона з прачечної"},
   {"🧺 Доробити зміну","Легенда тримається.",2,2,0,nullptr,nullptr}}},
 {"Диктофон сів","Батарейки диктофона здохли, а запасні тільки в кімнаті охорони.",
  {{"🔋 Позичити в охорони","Поки береш, чуєш розмову про «журналістів із минулого разу».",0,-1,2,"Охоронець зачиняє шухляду разом із твоєю рукою.","Тут уже був журналіст до тебе"},
   {"✏️ Записати все в блокнот","Олівець не сідає.",0,1,1,nullptr,"Блокнот із першими спостереженнями"},
   {"🛌 Виспатися","Сенсація почекає.",3,2,0,nullptr,nullptr}}},
} },
{ { // роль 19, день 1
 {"Екскурсія за сценарієм","Тебе водять маршрутом, де навіть калюжа кави виглядає поставленою.",
  {{"🚻 «Заблукати» по дорозі","За сусідніми дверима зовсім інша Зона: іржа й ґрати.",0,0,2,"Провідник хапає тебе за плече й прикладає до одвірка.","За парадним маршрутом сховане крило"},
   {"⏱ Засікти паузи","Перед кожними дверима чекають на сигнал.",0,0,1,nullptr,"Екскурсію ведуть за сигналами"},
   {"🍵 Насолодитися чаєм","Чай принаймні справжній.",2,2,0,nullptr,nullptr}}},
 {"Стара скарга","У твоєму портфелі опиняється скарга п'ятирічної давнини, яку ніхто не розглянув.",
  {{"📜 Знайти автора","Його прізвище стерте з усіх списків.",0,-1,2,"У гардеробі на тебе падає важка вішалка.","Автор скарги зник зі списків"},
   {"🖇 Долучити до перевірки","Тепер вона офіційна.",0,1,1,nullptr,"Стара скарга офіційно зареєстрована"},
   {"🛏 Відкласти до ранку","Інспектору теж треба спати.",4,1,0,nullptr,nullptr}}},
} },
{ { // роль 20, день 1
 {"Бейдж із чужим фото","Тобі видали бейдж, а під твоєю наклейкою чиєсь старе фото.",
  {{"🪪 Відклеїти обережно","Торішній стажер. У списку випускників його немає.",0,-1,2,"Бейдж гострим краєм розпанахує палець.","Торішній стажер зник"},
   {"❓ Спитати у вахтера","«А, той допитливий», каже вахтер і замовкає.",0,0,1,nullptr,"Вахтер пам'ятає допитливого стажера"},
   {"🍫 З'їсти шоколадку","Глюкоза для практиканта.",2,2,0,nullptr,nullptr}}},
 {"Забутий у вбиральні","Тебе випадково замикають на поверсі після зміни.",
  {{"🕯 Обійти поверх","В одному кабінеті ріжуть папери й не бачать тебе.",0,0,2,"Вмикається нічна сигналізація, ти тікаєш і злітаєш зі сходинки.","Нічне знищення паперів на поверсі"},
   {"📞 Подзвонити вахтеру","Поки чекаєш, переписуєш розклад із дверей.",0,0,1,nullptr,"Розклад нічних змін поверху"},
   {"🛋 Заснути на диванчику","Стажерам не звикати.",3,2,0,nullptr,nullptr}}},
} },
{ { // роль 21, день 1
 {"Порожній вогнегасник","Балон легкий, хоча бирка каже, що його заправили вчора.",
  {{"🧯 Перевірити всі на поверсі","Порожні тільки біля архіву.",0,0,2,"Балон зривається з гачка на ступню.","Вогнегасники біля архіву спорожнили"},
   {"🏷 Зняти бирку","Фірми з таким штампом не існує.",0,0,1,nullptr,"Фальшиві бирки заправки"},
   {"💪 Підтягнутися на турніку","Форма понад усе.",2,2,0,nullptr,nullptr}}},
 {"Депо грає в доміно","Напарник за кісточками розповідає, що старий начкар звільнився за добу.",
  {{"🁢 Розпитати, чому","Той не хотів підписувати «планове спалювання».",0,-1,2,"Напарник психує й перевертає стіл тобі на коліна.","Начкар відмовився від планового спалювання"},
   {"🎲 Виграти партію","На програшному листку він креслить, де ключі.",0,1,1,nullptr,"Де лежать запасні ключі депо"},
   {"😴 Відбій у депо","Поки тихо.",4,1,0,nullptr,nullptr}}},
} },
{ { // роль 22, день 1
 {"Прогноз якого не було","Зовнішня станція передає погоду, і в ній твоє прізвище між містами.",
  {{"📼 Записати й прокрутити повільно","Під шумом сховані координати.",0,-1,2,"Котушка заклинює й шмагає плівкою по очах.","Координати під прогнозом погоди"},
   {"🗺 Відмітити міста на мапі","Виходить коло навколо Зони.",0,0,1,nullptr,"Міста з прогнозу оточують Зону"},
   {"☕ Зробити тихіше","Вуха відпочивають.",2,2,0,nullptr,nullptr}}},
 {"Дитяча рація","З ефіру чути, як хтось грає на губній гармошці.",
  {{"🎵 Відповісти свистом","Гармошка повторює й вистукує номер кімнати.",0,1,2,"Фонить так, що з носа йде кров.","Гармоніст сидить у кімнаті 14"},
   {"📡 Виміряти силу сигналу","Він зовсім близько, під підлогою.",0,0,1,nullptr,"Слабкий передавач під підлогою"},
   {"🎧 Просто послухати","Давно не чув нічого живого.",1,4,0,nullptr,nullptr}}},
} },
{ { // роль 23, день 1
 {"Сушарка гуде","У пральні стара прачка дивиться на тебе довше, ніж треба.",
  {{"🧺 Заговорити з нею","Вона бачила «високого хлопця» і впізнала твої очі.",0,1,2,"Гарячі дверцята сушарки обпікають лікоть.","Прачка бачила високого хлопця"},
   {"🧦 Перебрати мішок із крила С","Наволочки подерті нігтями.",0,-1,1,nullptr,"Подерта білизна з крила С"},
   {"🍵 Випити чаю з прачками","Тебе прийняли за свою.",3,1,0,nullptr,nullptr}}},
 {"Листи в матраці","У гуртожитку твій матрац шарудить.",
  {{"✉️ Розпороти шов","Листи попередньої прачки про замовників, які платять готівкою.",0,-1,2,"Ржава пружина розриває долоню.","Листи про замовників із готівкою"},
   {"📷 Дістати фото брата й порівняти","На звороті одного листа той самий гірський значок.",0,2,1,nullptr,"Значок брата на чужому листі"},
   {"🛏 Лягти не чіпаючи","Завтра знову зміна.",3,2,0,nullptr,nullptr}}},
} },
{ { // роль 24, день 1
 {"Дискета з минулого","Хтось устромив у тебе дискету з написом «резерв».",
  {{"💾 Прочитати сектори","Там твоя копія, стерта й переписана кимось іншим.",0,-2,2,"Подряпана дискета дряпає головку, і половина пам'яті гуде.","Твою копію вже переписували"},
   {"📛 Зчитати лише назву","Дата старша за саму Зону.",0,0,1,nullptr,"Дискета старша за Зону"},
   {"🌀 Виплюнути її","Чужого не треба.",2,2,0,nullptr,nullptr}}},
 {"Лаборант і пасьянс","Нічний черговий розкладає на тобі пасьянс і бурмоче.",
  {{"🃏 Підкинути потрібну карту","Від радості він диктує пароль мережі вголос.",0,1,2,"Він здогадується про шахрайство й б'є кулаком по монітору.","Пароль мережі від нічного чергового"},
   {"👂 Слухати скарги","Йому затримують «доплату за мовчання».",0,0,1,nullptr,"Черговим доплачують за мовчання"},
   {"🔋 Дати процесору охолонути","Тиша у вентиляторах.",3,1,0,nullptr,nullptr}}},
} },
{ { // роль 25, день 1
 {"Рівень кислоти","Датчик показує повний бак, а твоя спина вже суха.",
  {{"🌊 Роздивитися злив","Кислоту зливають у каністри, мабуть, на продаж.",0,0,2,"Злив відкривається різко, і тебе притискає решіткою.","Кислоту з бака крадуть"},
   {"👃 Винюхати трубу","Пахне дешевим розчинником: долили підробку.",0,0,1,nullptr,"У бак доливають підробку"},
   {"🦎 Погрітися на решітці","Луска гоїться.",3,1,0,nullptr,nullptr}}},
 {"Радіо техніків","За стіною транслюють футбол і між голами говорять про тебе.",
  {{"📻 Припасти до стіни","Вони ставлять гроші, скільки ти протримаєшся на наступному тесті.",0,-2,2,"Ти б'єш хвостом від люті, і спрацьовують шокери.","Техніки роблять ставки на тести"},
   {"⚽️ Просто дослухати матч","Навіть ящірам буває цікаво.",0,4,0,nullptr,nullptr},
   {"🗓 Запам'ятати дату тесту","Тепер ти не будеш заскочений.",0,0,1,nullptr,"Дата незаконного тесту"}}},
} },
{ { // роль 26, день 1
 {"Зуб у стіні","У бетоні застряг золотий зуб, якого ти не лишав.",
  {{"🦷 Витягти його з товщі","За ним порожнина з чужими речами.",0,0,2,"Арматура в стіні рве тобі бік.","Схованка з речами за стіною"},
   {"🕳 Забрати в кишеньковий вимір","Там він не загубиться.",0,0,1,nullptr,"Золотий зуб зниклої людини"},
   {"🌫 Просочитися глибше","Прохолода й тиша.",3,1,0,nullptr,nullptr}}},
 {"Нічний маляр","Робітник фарбує твою камеру білою фарбою і свистить марш.",
  {{"🎶 Прислухатися до маршу","Ти знаєш слова. Їх співали у твоєму полку.",0,-1,2,"Він обертається з лампою, і світло обпікає тебе.","Ти пам'ятаєш марш свого полку"},
   {"🖌 Проступити плямою під фарбою","Він тікає й губить наряд на роботи.",0,1,1,nullptr,"Наряд на світлову пастку"},
   {"🌑 Чекати, доки піде","Фарба сохне, ти відпочиваєш.",2,2,0,nullptr,nullptr}}},
} },
{ { // роль 27, день 1
 {"Дитячий свисток","У вольєрі опиняється пластиковий свисток.",
  {{"🫁 Дмухнути","На звук прибігає лаборант із їжею та журналом під пахвою.",0,0,2,"Свист повертається луною, і він оглушує тебе до болю.","Зграю привчають до свистка"},
   {"👃 Обнюхати","Пахне водієм фургона.",0,0,1,nullptr,"Свисток пахне водієм фургона"},
   {"🐾 Ганяти його по підлозі","Навіть хижакам треба гратися.",1,3,0,nullptr,nullptr}}},
 {"Два лаборанти сваряться","У темряві вони шепочуть, думаючи, що ти не розумієш слів.",
  {{"🦻 Запам'ятати обидва голоси","Тепер можеш відтворити, хто кому винен.",0,0,2,"Один жбурляє термос і влучає тобі в морду.","Борг одного лаборанта іншому за вивіз"},
   {"🔁 Тихо повторити останнє слово","Вони тікають і губить ключ.",0,2,1,nullptr,"Ключ від вольєра в коридорі"},
   {"💤 Вкритися туманом","Сон зграї.",3,1,0,nullptr,nullptr}}},
} },
{ { // роль 28, день 1
 {"Монета з діркою","У тебе кидають саморобний жетон із металевої шайби.",
  {{"🪙 Видати «те, що він ховає»","У чашку падає розчинена друкарська фарба з підроблених бланків.",0,0,2,"Шайба клинить механізм, і тебе б'ють кулаком по склу.","Фарба з підроблених бланків"},
   {"📎 Зберегти шайбу в лотку","На ній маркування майстерні Зони.",0,0,1,nullptr,"Шайбу зробили в майстерні Зони"},
   {"☕ Налити звичайний чай","Клієнт задоволений, ти цілий.",2,2,0,nullptr,nullptr}}},
 {"Прибиральник-філософ","Вночі чоловік зі шваброю просить «чашку того, що пив мій друг востаннє».",
  {{"🥃 Виконати точно","Гіркий чай зі снодійним. Він ставить чашку й мовчить.",0,-1,2,"Він розпачливо перевертає тебе на бік.","Друг прибиральника випив снодійне"},
   {"🍵 Налити ромашку й «вислухати»","Він розповідає, де друга бачили востаннє.",0,2,1,nullptr,"Зниклого бачили біля рефрижератора"},
   {"🔌 Перейти в нічний режим","Компресор відпочиває.",3,1,0,nullptr,nullptr}}},
} }
};

struct ScpPlayer {
    long long id; int num; std::string name;
    int role, day, step, hp, mind, key, open, shield, evOff, endings;   // open — чи чекає сцена на вибір
    std::string lastDate, clues;                                // clues — номери зачіпок через кому
    int brave, self, moves;      // стиль гри: ризиковані вибори, «берегти себе», усього виборів
    ScpPlayer() : id(0), num(0), role(-1), day(0), step(0), hp(0), mind(0), key(0),
                  open(0), shield(0), evOff(0), endings(0), brave(0), self(0), moves(0) {}
};

static std::string scpPath(const std::string& dir, long long chatId) {
    return dataPath(dir, "scp4_" + std::to_string(chatId) + ".txt");
}

static std::vector<ScpPlayer> scpLoad(const std::string& path) {
    std::vector<ScpPlayer> v;
    std::ifstream f(path.c_str());
    std::string line;
    while (std::getline(f, line)) {
        std::vector<std::string> p = splitBar(trim(line), 18);
        if (p.size() < 15) continue;
        ScpPlayer s;
        s.id = std::strtoll(p[0].c_str(), nullptr, 10);
        int* const n[11] = { &s.num, &s.role, &s.day, &s.step, &s.hp, &s.mind, &s.key,
                             &s.open, &s.shield, &s.evOff, &s.endings };
        for (int i = 0; i < 11; ++i) *n[i] = atoi(p[i + 1].c_str());
        s.lastDate = p[12];
        s.name = p[13];
        s.clues = p[14];
        if (p.size() >= 18) { s.brave = atoi(p[15].c_str()); s.self = atoi(p[16].c_str()); s.moves = atoi(p[17].c_str()); }
        if (s.role >= SCP_ROLES || s.day < 0 || s.day > SCP_DAYS || s.step < 0 || s.step > 2 ||
            s.evOff < 0 || (s.open && s.day < 1)) { s.role = -1; s.open = 0; s.evOff = 0; }
        v.push_back(s);
    }
    return v;
}

static void scpSave(const std::string& path, const std::vector<ScpPlayer>& v) {
    std::ofstream f(path.c_str(), std::ios::trunc);
    for (size_t i = 0; i < v.size(); ++i) {
        const ScpPlayer& s = v[i];
        f << s.id << '|' << s.num << '|' << s.role << '|' << s.day << '|' << s.step << '|'
          << s.hp << '|' << s.mind << '|' << s.key << '|' << s.open << '|' << s.shield << '|'
          << s.evOff << '|' << s.endings << '|' << s.lastDate << '|' << s.name << '|' << s.clues << '|'
          << s.brave << '|' << s.self << '|' << s.moves << '\n';
    }
}

// ---------- Чому саме «нерви здають»: номер вибору (як у зачіпок) -> причина ----------
struct ScpReason { int id; const char* why; };
static const ScpReason SCP_WHY_MIND[] = {
    {7, "ти лишив D-112 самого перед камерою і не знаєш, чим це для нього скінчиться"},
    {9, "чужі речі ще теплі, а їхнього власника «перевели» за одну ніч"},
    {13, "у твоїй особовій справі написано злочин, якого ти не скоїв"},
    {16, "машина в камері знає твій номер і стежить саме за тобою"},
    {19, "у списках на «кінець місяця» є номери людей із твого блоку"},
    {20, "ти лежиш під нарами й слухаєш, як поруч б'ють твоїх"},
    {22, "під вироками людям стоять спокійні підписи директора"},
    {104, "у щитку чужий дріт: хтось навмисно випускає SCP-173"},
    {107, "голосом зниклого Савчука з тобою говорить хтось інший"},
    {109, "ти власноруч підписав брехню, навіть якщо зберіг копію"},
    {114, "машина пише від твого імені краще, ніж ти сам"},
    {116, "ти уклав угоду з тим, хто вбиває одним дотиком"},
    {121, "охорона стоїть за крок від бачка, де лежить записник"},
    {123, "ти сам віддав їм частину зібраних доказів"},
    {124, "ти пишеш код сам уночі, поки противник може дивитися крізь камеру"},
    {206, "Бурого за дверима немає, лишилася тільки тепла рація"},
    {207, "ти покинув Бурого за гермодверима"},
    {211, "голос Бурого стоїть у вухах: а раптом це не пастка"},
    {213, "«загибель» Бурого підписали ще до аварії, отже його списали навмисно"},
    {303, "із клаптиків склався графік: камери вимикають навмисно"},
    {309, "ти почув, що свідків не залишать, а ти тепер свідок"},
    {406, "розшифроване повідомлення доводить, що двері відчиняють за гроші"},
    {409, "у машини є спільник із високим допуском, і це може бути будь-хто поруч"},
    {413, "начальник охорони відчиняє твою кімнату ключем директора"},
    {420, "ти нікому не довіряєш і тягнеш усе сам"},
    {501, "за дверима ти побачив розклад, за яким вас використовують"},
    {504, "тебе оформили накладною, як звичайну річ"},
    {507, "ти побачив майстерню, де тебе виліпили"},
    {511, "людина, якій ти хотів довіритися, покликала на тебе охорону"},
    {512, "ти дізнався, що двічі був чужим знаряддям"},
    {515, "ящір сказав, що твої тести продають"},
    {517, "ти тиснешся в куток, поки поруч чути гарчання й скрегіт"},
    {601, "твоє обличчя збираються продавати, а це нові напади"},
    {603, "на знімку ти ще людина, якою більше не є"},
    {606, "твої напади влаштовують навмисно, на замовлення"},
    {616, "ти сам налякав людину і відчув, як близько був напад"},
    {617, "тебе щойно виставляли напоказ, як товар"},
    {618, "тебе везуть не в Зону, а приватній людині на віллу"},
    {712, "газ пускають щоночі, і ти дихаєш ним теж"},
    {719, "схема труб показує, що газ веде в житлові кімнати"},
    {721, "ти згадав епідемію та пацієнтів, яких не врятував"},
    {817, "ти вдаєш калюжу, поки над тобою стоять зі шприцом"},
    {821, "ти чуєш із валізи, як за тебе торгуються"},
    {901, "збої виявилися не поломкою: камери вимикає хтось свій"},
    {908, "ти біг темним коридором, не знаючи, хто там поруч"},
    {912, "механічний голос звертається саме до тебе"},
    {916, "кроки зникли, але ти так і не бачив, хто йшов за тобою"},
    {921, "зі сходів SCP-087 тягне порожнечею, якій не видно дна"},
    {926, "SCP-106 був за крок від тебе"},
    {938, "хтось невідомий читає твої відповіді під дверима"},
    {940, "ящір говорить з тобою людськими словами про машину"},
    {942, "машина на екрані явно знає, хто з нею грає"},
    {953, "ліфт привіз тебе на поверх, якого немає на жодній схемі"},
    {1002, "люди кричали від самого твого вигляду"},
    {1005, "у темряві біля щитка хтось стоїть і не озивається"},
    {1007, "у бланку написано, що тебе збираються комусь передати"},
    {1012, "службовий наказ між кадрами стосується таких, як ти"},
    {1017, "сирена реве просто в голову і не стихає"},
    {1018, "твої тести розписані наперед, як чужий товар"},
    {1024, "у тунелі під камерою є люди, про яких ніхто не говорить"},
    {1028, "за тобою стежить камера, яку поставили невідомо хто"},
    {1030, "уві сні ти знову бачиш людину, яка тебе здала"},
    {1035, "за склом ділять гроші за те, щоб на тебе дивитися"},
    {1043, "охоронці шепочуться про п'ятницю, і це явно не на добре"},
    {1051, "Кравчук мучить тебе сиреною заради розваги"},
};
static const ScpReason SCP_WHY_FAIL[] = {
    {0, "ти зрозумів, що один чужий кліп оком коштує життя"},
    {6, "з тобою експериментують, як із сировиною"},
    {10, "тебе побили за звичайне запитання"},
    {15, "сирена, гонитва й електрошокер у шию"},
    {18, "свої ж назвали тебе зрадником"},
    {19, "тебе били лежачого вдвох"},
    {21, "шкіра чорніє просто на очах"},
    {100, "дві години крику й ніч під замком без води"},
    {104, "SCP-173 опинився впритул у повній темряві"},
    {110, "тебе покарали тестом із SCP-682 за відмову брехати"},
    {115, "чумний лікар дотягнувся до тебе крізь отвір"},
    {118, "машина бачить тебе й може вдарити першою"},
    {122, "тебе побили й лишили без окулярів"},
    {201, "тебе ледь не застрелив свій же новачок"},
    {203, "пазурі SCP-939 вдарили з темряви"},
    {206, "ти міг загинути від власного заряду"},
    {213, "тебе побили й замкнули на гауптвахті"},
    {215, "ти побачив напад SCP-096 зблизька"},
    {218, "твоя єдина зброя проти машини вибухнула в руках"},
    {221, "хтось підпиляв карабін: тебе хотіли вбити"},
    {301, "директор побачив, що ти читав його сміття"},
    {306, "рука з плями вхопила тебе за ногу"},
    {310, "телефон видав тебе просто перед директором"},
    {315, "падіння в темряву на бите скло"},
    {320, "тебе викинули з кабінету разом зі стільцем"},
    {321, "удар струмом у темній щитовій"},
    {401, "тебе викрили, і охорона це знає"},
    {403, "на тебе чекали: хтось знав твій маршрут"},
    {408, "зустріч виявилася засідкою"},
    {410, "кабель спалахнув просто в руках"},
    {413, "двоє били тебе у власній кімнаті"},
    {415, "тебе спіймали із записом хабаря"},
    {421, "газ із сейфа й удар головою об стіл"},
    {425, "директор із пістолетом прийшов по тебе"},
    {501, "тебе заливали піною, поки тріскав бетон"},
    {504, "людина з переляку почала трощити тебе молотком"},
    {507, "стіна обвалилася просто на тебе"},
    {513, "струм пройшов крізь усю арматуру"},
    {516, "ящір сильніший, і твій бетон тріскає"},
    {519, "тебе притиснули бортом, і нікуди відступити"},
    {524, "бетон сковує ноги: тебе хочуть замурувати"},
    {607, "по тебе стріляють крізь віконце, як по звіру"},
    {613, "струм звалив тебе, а ти нічого не бачиш"},
    {616, "удар у спину, і ти ледь стримав напад"},
    {619, "темний ящик придавив тобі ногу"},
    {624, "тебе побили, бо почули твої кроки"},
    {701, "у тебе силою відбирають те, що тобі дорого"},
    {707, "тебе душать газом крізь маску"},
    {713, "розряд струму відкинув тебе на кушетку"},
    {715, "маска тріснула: під нею ти беззахисний"},
    {724, "твій власний аналіз вибухнув у руках"},
    {801, "тебе розрізали кришкою навпіл"},
    {810, "голка дісталася до самого ядра"},
    {813, "замикання обпалило тебе зсередини"},
    {816, "тебе ледь не порубали лопаті вентилятора"},
    {822, "тебе топчуть, щоб запхати у валізу"},
    {825, "директор застав тебе біля свого сейфа"},
    {901, "окріп із автомата обпік руки"},
    {1002, "тебе б'ють і заливають хлоркою"},
    {1003, "гермодвері впали просто на тебе"},
    {906, "удар струмом у темряві"},
    {1007, "тебе карають болем за один погляд у бланк"},
    {909, "ти знепритомнів від газу й не знаєш, скільки пролежав"},
    {1013, "екран вибухнув перед очима"},
    {915, "за спиною весь час був SCP-939"},
    {1016, "по тобі стріляють під час «навчальної» тривоги"},
    {1020, "тебе б'ють за те, що ти щось побачив"},
    {921, "щось дихало тобі в потилицю на темних сходах"},
    {925, "SCP-106 вхопив тебе за зап'ясток"},
    {1026, "ящір пробив підлогу твоєї камери"},
    {929, "тебе приспали, щоб ти не читав картки"},
    {1029, "чужий монтажник напав на тебе"},
    {931, "у тисняві тебе збили з ніг і топтали"},
    {933, "тебе придавило в коморі, де стіни не сходяться"},
    {1035, "тебе отруїли газом у замкненій камері"},
    {1036, "гаряча пара вдарила без попередження"},
    {939, "кислота з бака пропалила шкіру"},
    {944, "машина вдарила тебе струмом через клавіатуру"},
    {1046, "чужинець без бейджа прийшов із електрошокером"},
    {951, "ліфт зірвався разом із тобою"},
    {1052, "Кравчук б'є тебе, а ти за ґратами й не можеш відійти"},
    {1101, "ти сам покуштував те, чим труять людей"},
    {1104, "охорона знає, що ти лазив у ящики"},
    {1107, "тебе впіймали на підміні"},
    {1110, "газ у лабораторії ледь тебе не задушив"},
    {1113, "директор бачив, як ти фотографував"},
    {1116, "тебе придавило в темній коморі"},
    {1119, "ти обварився на очах у всієї Зони"},
    {1122, "розлючений Кравчук поруч із тобою"},
    {1125, "банкетом хотіли приспати Комітет"},
    {1201, "пацієнт прийняв тебе за ката"},
    {1204, "колега здатна приспати й тебе"},
    {1207, "ти ледь не задихнувся в диму"},
    {1210, "хтось стирав і твою пам'ять"},
    {1213, "тепер вороги знають, що ти знаєш"},
    {1216, "чужий спогад обернувся нападом"},
    {1219, "від тебе вимагали стерти пам'ять другові"},
    {1222, "фальшивий карантин викрили"},
    {1225, "твої докази намагаються знищити"},
    {1301, "у тій петлі ховається те, чого не видно"},
    {1304, "тебе спіймали за зйомкою"},
    {1307, "незнайомець з чужим іменем озброєний"},
    {1310, "на касетах видно, як карають свідків"},
    {1313, "машина дивиться на тебе з дванадцяти екранів"},
    {1316, "з твоєї посади люди зникають"},
    {1319, "тебе перевіряють, чи ти справді спиш"},
    {1322, "від тебе вимагають знищити правду"},
    {1325, "за диск тепер можуть і вбити"},
    {1401, "у стінах, які ти обслуговував, є чуже нутро"},
    {1404, "твоя лінія тримає замки всієї Зони"},
    {1407, "тебе застали над чужими рахунками"},
    {1410, "у шахті ти був не сам"},
    {1413, "машина відповідає тобі струмом"},
    {1416, "твою роботу нищать зсередини"},
    {1419, "тебе хочуть зробити отруйником"},
    {1422, "одна помилка, і відчиняться всі камери"},
    {1425, "до ранку стіну можуть замурувати разом із тобою"},
    {1501, "хтось керує твоїм обліковим записом"},
    {1504, "директор знає, що ти читав пошту"},
    {1507, "твої копії знищують швидше, ніж ти робиш"},
    {1510, "машина знає, як ти виглядаєш і де сидиш"},
    {1513, "звіти переписують просто під твоїм носом"},
    {1516, "машина пропонує тобі стати її руками"},
    {1519, "за паролі тебе готові бити"},
    {1522, "помилка в коді, і він зітре тебе першим"},
    {1525, "якщо тебе приберуть, усе мусить піти без тебе"},
    {1601, "чужий кошмар тепер сниться тобі"},
    {1604, "пацієнт уві сні бачить у тобі ворога"},
    {1607, "тебе змушують зраджувати пацієнтів"},
    {1610, "кожну сповідь слухали"},
    {1613, "сон виявився справжнім місцем"},
    {1616, "голос шепоче і тобі"},
    {1619, "ти відкрив те, чого всі боялися"},
    {1622, "тебе самого записали в хворі"},
    {1625, "свідків хочуть оголосити божевільними"},
    {1701, "з твого архіву виносять, поки ти спиш"},
    {1704, "хтось підписується мерцями"},
    {1707, "правда горить у тебе на очах"},
    {1710, "ти тримаєш прайс на живих істот"},
    {1713, "людину тримають у твоєму ж архіві"},
    {1716, "твій архів хочуть спалити разом із тобою"},
    {1719, "по твої теки прийшли озброєні"},
    {1722, "якщо знайдуть копії, тобі кінець"},
    {1725, "за годину до перевірки все можуть підмінити"},
    {1801, "тепер покупці знають твій голос"},
    {1804, "частина твоїх людей досі служить старому"},
    {1807, "машина вважає тебе своїм"},
    {1810, "тебе намагаються прибрати"},
    {1813, "твій чай отруєний"},
    {1816, "у твоїй Зоні тримають людей"},
    {1819, "старий господар не віддає крісло"},
    {1822, "машина може відкрити всі камери разом"},
    {1825, "завтра ти або переможеш, або сядеш замість нього"},
    {1901, "ти, виявляється, возиш живих"},
    {1904, "на тій дачі тебе могли побачити"},
    {1907, "твій підпис стоїть поруч із викраденими"},
    {1910, "поруч сидить той, хто здатен на все"},
    {1913, "на блокпосту могли знайти все"},
    {1916, "за тобою стежать, а ліс не порожній"},
    {1919, "за спиною те, на що не можна глянути"},
    {1922, "«останній рейс» означав твій останній"},
    {1925, "тебе шукають на трасі"},
    {2001, "тебе ледь не викрили в перший день"},
    {2004, "ти надто прямо питала"},
    {2007, "ти була за крок від провалу"},
    {2010, "тепер твоє ім'я знає більше людей"},
    {2013, "за тобою стежили до самої редакції"},
    {2016, "ти була в камері з тим, на що треба дивитися"},
    {2019, "погрожують уже твоїй мамі"},
    {2022, "машина читає статтю, поки ти пишеш"},
    {2025, "тебе хочуть зупинити будь-якою ціною"},
    {2101, "тобі раді лише на словах"},
    {2104, "тобі підсовують театр"},
    {2107, "свідки бояться тебе менше, ніж директора"},
    {2110, "тебе вже купують"},
    {2113, "ти побачив те, чого немає в жодному звіті"},
    {2116, "тебе відрізали від своїх"},
    {2119, "тебе щойно намагалися вбити"},
    {2122, "тебе хочуть прибрати чужими руками"},
    {2125, "висновок можуть вкрасти за ніч"},
    {2201, "усі тепер пам'ятають твоє обличчя"},
    {2204, "ти ледь не попався з папером"},
    {2207, "у списку людей ти бачиш знайомі номери"},
    {2210, "твій наставник зник за годину"},
    {2213, "ти вже співучасник її розслідування"},
    {2216, "тобі заборонили навіть дзвонити"},
    {2219, "ти ледь не побачив смерть людини"},
    {2222, "за мовчання платять, за відмову карають"},
    {2225, "з практики тебе можуть і не випустити"},
    {2301, "хтось палить навмисно"},
    {2304, "Зону готують горіти"},
    {2307, "ти був у вогні, а двері хтось підпер"},
    {2310, "людей замкнули, щоб згоріли"},
    {2313, "справжню пожежу вже запланували"},
    {2316, "палій ходить поруч із тобою"},
    {2319, "унизу люди без жодного виходу"},
    {2322, "тобі пообіцяли пожежу з людьми всередині"},
    {2325, "цієї ночі все можуть спалити"},
    {2401, "тебе чують і знають"},
    {2404, "передавач сидить просто у вас"},
    {2407, "людина з-під землі просить допомоги"},
    {2410, "тебе самого слухають"},
    {2413, "ефір можуть простежити до вас обох"},
    {2416, "вас відрізали від світу"},
    {2419, "ти вже не певен, чий голос чуєш"},
    {2422, "за ці записи можуть убити"},
    {2425, "один сигнал, і відступати нікуди"},
    {2501, "у теці брат значиться як номер"},
    {2504, "його речі тут, а його самого не видно"},
    {2507, "твого брата показують за гроші"},
    {2510, "він плаче, а ти за стіною"},
    {2513, "тепер твоя таємниця не лише твоя"},
    {2516, "тим фото можуть зірвати його в напад"},
    {2519, "його можуть забрати назавжди"},
    {2522, "будь-хто зі спільників може здати"},
    {2525, "один погляд може все зіпсувати"},
    {2601, "тебе можуть вимкнути посеред думки"},
    {2604, "тебе зробили знаряддям"},
    {2607, "чесність коштує тобі пам'яті"},
    {2610, "твою пам'ять стирають шматками"},
    {2613, "чужий голос ледь не став твоїм"},
    {2616, "один ти не переживеш чистки"},
    {2619, "магніт за метр від твого диска"},
    {2622, "одна команда, і загинуть люди"},
    {2625, "вранці тебе можуть стерти"},
    {2701, "тебе печуть без жодного протоколу"},
    {2704, "з тебе роблять виставу"},
    {2707, "з тебе продають шматки"},
    {2710, "тебе ріжуть на продаж"},
    {2713, "твоєю люттю хтось керує"},
    {2716, "тепер є кого втратити"},
    {2719, "тебе везуть у приватний звіринець"},
    {2722, "він хоче, щоб ти зірвався й дав привід"},
    {2725, "ранком на тебе чекає вирок"},
    {2801, "світло випалює тебе"},
    {2804, "у твоїй темряві ховали людей"},
    {2807, "тебе ловлять чужими криками"},
    {2810, "ти колись був людиною, і з тебе це зробили"},
    {2813, "хтось уперше не боїться, і її можуть покарати"},
    {2816, "ти боїшся, що не всі витримають твою темряву"},
    {2819, "тебе виставляють, як звіра"},
    {2822, "тебе хотіли знищити разом зі свідками"},
    {2825, "вони готують суцільне світло"},
    {2901, "тебе б'ють, щойно подаєш голос"},
    {2904, "чуєш, як готують пожежу"},
    {2907, "шум рве тобі вуха"},
    {2910, "зграю труять"},
    {2913, "тебе бояться навіть ті, кому несеш правду"},
    {2916, "тебе хочуть зробити вбивцею на камеру"},
    {2919, "тебе продають разом зі зграєю"},
    {2922, "тобою хочуть підслуховувати"},
    {2925, "вранці тебе можуть приспати назавжди"},
    {3001, "тебе б'ють, коли напій не подобається"},
    {3004, "тобою хочуть труїти людей"},
    {3007, "ти тримаєш у собі чужу отруту"},
    {3010, "твої напої діють сильніше, ніж ти думаєш"},
    {3013, "тебе зібралися здати на брухт"},
    {3016, "хтось хоче твоїми руками труїти"},
    {3019, "тебе продають, як решту «товару»"},
    {3022, "стільки за раз ти ще не наливав"},
    {3025, "вночі тебе можуть розібрати"},
};

static const char* scpNerveReason(int id, bool bad) {
    const ScpReason* t = bad ? SCP_WHY_FAIL : SCP_WHY_MIND;
    const size_t n = bad ? sizeof(SCP_WHY_FAIL) / sizeof(SCP_WHY_FAIL[0])
                         : sizeof(SCP_WHY_MIND) / sizeof(SCP_WHY_MIND[0]);
    for (size_t i = 0; i < n; ++i)
        if (t[i].id == id) return t[i].why;
    return nullptr;
}

// ---------- Історія ходів гравця (окремий файл, один хід = один рядок) ----------
static const size_t SCP_HIST_PAGE = 9;      // записів на сторінці (три дні)

static std::string scpPlayerFile(const std::string& dir, const char* kind, long long chatId, long long playerId) {
    return dataPath(dir, std::string(kind) + std::to_string(chatId) + "_" + std::to_string(playerId) + ".txt");
}

static void scpHistAdd(const std::string& dir, long long chatId, long long playerId, const std::string& entry) {
    std::ofstream f(scpPlayerFile(dir, "scp4hist_", chatId, playerId).c_str(), std::ios::app);
    if (f.is_open()) f << entry << '\n';
}

static void scpHistClear(const std::string& dir, long long chatId, long long playerId) {
    remove(scpPlayerFile(dir, "scp4hist_", chatId, playerId).c_str());
}

// page < 0 — остання сторінка. pages — скільки сторінок усього.
static const char* const SCP_LINE = "━━━━━━━━━━━━━━";


static std::string scpHistText(const std::string& dir, long long chatId, long long playerId, int& page, int& pages) {
    std::vector<std::string> v;
    std::ifstream f(scpPlayerFile(dir, "scp4hist_", chatId, playerId).c_str());
    std::string line;
    while (std::getline(f, line))
        if (!trim(line).empty()) v.push_back(trim(line));
    // шапка: хто я, сила й мета
    std::string who;
    const std::vector<ScpPlayer> players = scpLoad(scpPath(dir, chatId));
    for (size_t i = 0; i < players.size(); ++i)
        if (players[i].id == playerId && players[i].role >= 0 && players[i].role < SCP_ROLES)
            who = std::string("Ти — ") + SCP_ROLE_NAME[players[i].role] + "\n" + SCP_ROLE_INTRO[players[i].role] +
                  "\n" + SCP_LINE + "\n";
    pages = v.empty() ? 1 : (int)((v.size() + SCP_HIST_PAGE - 1) / SCP_HIST_PAGE);
    if (page < 0 || page >= pages) page = pages - 1;
    if (v.empty()) return who + "📜 Історія поки порожня. Зроби перший вибір.";
    std::string t = who + "📜 Твоя історія (" + std::to_string(page + 1) + "/" + std::to_string(pages) + ")";
    for (size_t i = (size_t)page * SCP_HIST_PAGE; i < v.size() && i < (size_t)(page + 1) * SCP_HIST_PAGE; ++i)
        t += "\n\n" + v[i];
    return utf8Cut(t, 7500);
}

// ---------- Одне ігрове повідомлення на гравця ----------
// Файл: id_повідомлення, id команди «фонд», клавіатура, далі текст (щоб «Назад» з історії його повернув).
struct ScpScreen {
    long long msg, cmd;
    std::string kb, text;
    ScpScreen() : msg(0), cmd(0) {}
};

static ScpScreen scpScreenLoad(const std::string& dir, long long chatId, long long playerId) {
    ScpScreen sc;
    std::ifstream f(scpPlayerFile(dir, "scp4scr_", chatId, playerId).c_str());
    std::string line;
    if (std::getline(f, line)) sc.msg = std::strtoll(line.c_str(), nullptr, 10);
    if (std::getline(f, line)) sc.cmd = std::strtoll(line.c_str(), nullptr, 10);
    std::getline(f, sc.kb);
    while (std::getline(f, line)) sc.text += line + "\n";
    sc.text = trim(sc.text);
    return sc;
}

static void scpScreenSave(const std::string& dir, long long chatId, long long playerId, const ScpScreen& sc) {
    writeTextFile(scpPlayerFile(dir, "scp4scr_", chatId, playerId),
                  std::to_string(sc.msg) + "\n" + std::to_string(sc.cmd) + "\n" + sc.kb + "\n" + sc.text);
}

static bool scpDeleteMsg(const std::string& token, long long chatId, long long msgId) {
    if (msgId == 0) return false;
    return contains(execCurl("https://api.telegram.org/bot" + token + "/deleteMessage?chat_id=" +
                             std::to_string(chatId) + "&message_id=" + std::to_string(msgId), 10), "\"ok\":true");
}

// ---------- Картинки ----------
// Папка з картинками: змінна FOND_IMG, інакше fond_img поруч із ботом.
// Немає файлу — гра просто йде без картинки.
static std::string scpImgFile(const std::string& name) {
    if (name.empty()) return "";
    std::string dir = getEnv("FOND_IMG");
    if (dir.empty()) dir = "fond_img";
    static const char* const EXT[4] = { ".jpg", ".png", ".jpeg", ".webp" };
    for (int i = 0; i < 4; ++i) {
        const std::string f = dir + "/" + name + EXT[i];
        const long long sz = fileSize(f);
        if (sz > 0 && sz <= TG_PHOTO_LIMIT) return f;
    }
    return "";
}

static long long scpSendPic(const std::string& token, long long chatId, const std::string& file) {
    std::string res;
    if (!tgUpload(token, "sendPhoto", "-F \"chat_id=" + std::to_string(chatId) + "\" -F \"photo=@" + file + "\"", 120, res)) {
        std::cerr << "⚠️ Не вдалося надіслати картинку " << file << ": " << res << std::endl;
        return 0;
    }
    const size_t p = findKey(res, "message_id");
    return p == std::string::npos ? 0 : std::strtoll(res.c_str() + p, nullptr, 10);
}

static long long scpPicLoad(const std::string& dir, long long chatId, long long playerId) {
    return std::strtoll(readTextFile(scpPlayerFile(dir, "scp4pic_", chatId, playerId)).c_str(), nullptr, 10);
}

// msgId != 0 — редагуємо це повідомлення; 0 (або редагування не вдалося) — шлемо нове й прибираємо старе.
// img — назва картинки без розширення: вона йде окремим повідомленням над текстом.
static void scpShow(const std::string& token, const std::string& dir, long long chatId, long long playerId,
                    long long msgId, const std::string& text, const std::string& kb,
                    const std::string& img = std::string()) {
    ScpScreen sc = scpScreenLoad(dir, chatId, playerId);
    const std::string shown = utf8Cut(text, 7500);
    const long long oldPic = scpPicLoad(dir, chatId, playerId);
    const std::string file = scpImgFile(img);
    long long newPic = 0;
    if (!file.empty()) newPic = scpSendPic(token, chatId, file);
    scpDeleteMsg(token, chatId, oldPic);
    if (oldPic != 0 || newPic != 0)
        writeTextFile(scpPlayerFile(dir, "scp4pic_", chatId, playerId), std::to_string(newPic));
    if (newPic != 0) {                       // текст шлемо заново, щоб він був під картинкою
        if (msgId != 0 && msgId != sc.msg) scpDeleteMsg(token, chatId, msgId);
        msgId = 0;
    }
    if (msgId == 0 || !tgEditKb(token, chatId, msgId, shown, kb)) {
        const long long sent = tgSendKb(token, chatId, shown, kb);
        if (sent == 0) return;
        scpDeleteMsg(token, chatId, sc.msg);
        msgId = sent;
    }
    sc.msg = msgId;
    sc.text = shown;
    sc.kb = kb;
    scpScreenSave(dir, chatId, playerId, sc);
}

// ---------- Оформлення ----------
static std::string scpRepeat(const char* s, int n) {
    std::string r;
    for (int i = 0; i < n; ++i) r += s;
    return r;
}

// Стан гравця — лише значки й слова
static std::string scpStats(const ScpPlayer& s) {
    const int hearts = (s.hp + 1) / 2;                 // 0..5
    const int brains = (s.mind + 1) / 2;
    const int clues  = std::min(8, s.key * 8 / SCP_KEY_NEED);
    static const char* const HP[6]   = { "Без свідомості", "Ледь тримаєшся", "Тяжко поранений", "Поранений", "Подряпини", "Здоровий" };
    static const char* const MIND[6] = { "Зламаний", "На межі", "Панікуєш", "Тривожний", "Зібраний", "Спокійний" };
    std::string t = scpRepeat("❤️", hearts) + scpRepeat("🖤", 5 - hearts) + "  " + HP[hearts] + "\n" +
                    scpRepeat("🔵", brains) + scpRepeat("⚫️", 5 - brains) + "  " + MIND[brains] + "\n" +
                    scpRepeat("🟩", clues) + scpRepeat("⬜️", 8 - clues) + "  " +
                    (s.key >= SCP_KEY_NEED ? "Доказів досить" : "Зачіпки");
    if (s.shield) t += "\n🛡 Щит";
    return t;
}

// Номер зачіпки = лінія*100 + сцена*3 + варіант. Лінії 0..8 і 11+ — ролі, 9 — події людей, 10 — події аномалій.
static const int SCP_LINE_HUMAN_EV = 9, SCP_LINE_ANOM_EV = 10;
static int scpRoleLine(int role) { return role < 9 ? role : role + 2; }
// Зачіпки власних подій: 10000 + роль*100 + (день-1)*6 + (крок-1)*3 + варіант
static const int SCP_OWN_BASE = 10000;

static const char* scpClueText(int id) {
    if (id >= SCP_OWN_BASE) {
        const int r = (id - SCP_OWN_BASE) / 100, n = (id - SCP_OWN_BASE) % 100;
        if (r >= SCP_ROLES || n / 6 >= SCP_DAYS - 1) return nullptr;
        return SCP_OWN[r][n / 6][(n % 6) / 3].o[n % 3].clue;
    }
    const int line = id / 100, scene = (id % 100) / 3, k = (id % 100) % 3;
    if (id < 0 || line > SCP_ROLES + 1) return nullptr;
    const bool isEvent = line == SCP_LINE_HUMAN_EV || line == SCP_LINE_ANOM_EV;
    if (!isEvent) return scene < SCP_DAYS ? SCP_ROLE_STORY[line < 9 ? line : line - 2][scene].o[k].clue : nullptr;
    if (scene >= SCP_EVENTS) return nullptr;
    return (line == SCP_LINE_HUMAN_EV ? SCP_EVENT : SCP_ANOM_EVENT)[scene].o[k].clue;
}

// Перелік усіх зібраних зачіпок; fresh — щойно знайдена (позначається 🆕)
static std::string scpClueList(const ScpPlayer& s, int fresh) {
    std::string t;
    size_t start = 0;
    int n = 0;
    while (start < s.clues.size()) {
        size_t end = s.clues.find(',', start);
        if (end == std::string::npos) end = s.clues.size();
        const int id = atoi(s.clues.substr(start, end - start).c_str());
        const char* c = scpClueText(id);
        if (c) { t += std::string(id == fresh ? "\n🆕 " : "\n• ") + c; ++n; }
        start = end + 1;
    }
    return n ? "📋 Твої зачіпки:" + t : std::string("📋 Зачіпок поки немає.");
}

static std::string scpWho(const ScpPlayer& s) { return "Гравець №" + std::to_string(s.num) + " · " + s.name; }

static int scpEventIndex(const ScpPlayer& s) { return (s.evOff + (s.day - 1) * 2 + s.step - 1) % SCP_EVENTS; }

static bool scpHasOwn(const ScpPlayer& s) {
    return s.step > 0 && s.day >= 1 && s.day < SCP_DAYS && SCP_OWN[s.role][s.day - 1][s.step - 1].title != nullptr;
}

static const ScpScene& scpScene(const ScpPlayer& s) {
    if (s.step == 0) return SCP_ROLE_STORY[s.role][s.day - 1];
    if (scpHasOwn(s)) return SCP_OWN[s.role][s.day - 1][s.step - 1];
    return (SCP_IS_ANOM[s.role] ? SCP_ANOM_EVENT : SCP_EVENT)[scpEventIndex(s)];
}

static int scpClueId(const ScpPlayer& s, int k) {
    if (s.step == 0) return scpRoleLine(s.role) * 100 + (s.day - 1) * 3 + k;
    if (scpHasOwn(s)) return SCP_OWN_BASE + s.role * 100 + (s.day - 1) * 6 + (s.step - 1) * 3 + k;
    return (SCP_IS_ANOM[s.role] ? SCP_LINE_ANOM_EV : SCP_LINE_HUMAN_EV) * 100 + scpEventIndex(s) * 3 + k;
}

// rНН — номер ролі з 01, dНН — день
static std::string scpTwo(int n) { return (n < 10 ? "0" : "") + std::to_string(n); }
static std::string scpRoleImg(int role) { return "r" + scpTwo(role + 1); }

static std::string scpSceneImg(const ScpPlayer& s) {
    const std::string day = scpRoleImg(s.role) + "_d" + scpTwo(s.day);
    if (s.step == 0) return day;
    if (scpHasOwn(s)) return day + (s.step == 1 ? "_day" : "_eve");
    return std::string(SCP_IS_ANOM[s.role] ? "ev_anom_" : "ev_human_") + scpTwo(scpEventIndex(s) + 1);
}

static std::string scpSceneText(const ScpPlayer& s) {
    static const char* const PART[3] = { "🌅 Ранок", "🏢 День", "🌙 Вечір" };
    const ScpScene& sc = scpScene(s);
    std::string t = std::string(SCP_LINE) + "\n" + SCP_ROLE_NAME[s.role] + " · " + s.name + "\n" +
                    "День " + std::to_string(s.day) + " з 10 · " + (s.day == SCP_DAYS ? "🏁 Фінал" : PART[s.step]) + "\n" +
                    scpRepeat("▰", s.day) + scpRepeat("▱", SCP_DAYS - s.day) + "\n" + SCP_LINE + "\n\n";
    t += std::string(s.step == 0 ? "📖 " : "⚡️ Подія: ") + sc.title + "\n\n" + sc.text;
    return t + "\n\n" + scpStats(s);
}

// ---------- Фінал визначається сам за діями гравця за дні 1–9 ----------
// Повертає: 0 перемога, 1 втеча, 2 забуття, 3 жертва, 4 темний фінал
static const int SCP_ALL_MOVES = 27;                 // 9 днів по 3 вибори
static const int SCP_KEY_ESCAPE = 26, SCP_KEY_OBLIVION = 16, SCP_NEED_BRAVE = 8;

static int scpFinalFor(const ScpPlayer& s) {
    if (s.key >= SCP_KEY_NEED) return s.brave >= SCP_NEED_BRAVE ? 3 : 0;   // доказів досить
    if (s.key >= SCP_KEY_ESCAPE) return 1;
    if (s.key >= SCP_KEY_OBLIVION) return 2;
    return 4;
}

// Післямова: як гравець поводився найчастіше
static std::string scpEpilogue(const ScpPlayer& s) {
    if (s.moves < SCP_ALL_MOVES) return "";
    const int careful = s.moves - s.brave - s.self;
    if (s.brave >= careful && s.brave >= s.self)
        return "🔥 Твій шлях: ризик. Про твої відчайдушні вчинки в Зоні ще довго шепочуться.";
    if (careful >= s.self)
        return "🔎 Твій шлях: обачність. Кожен крок був продуманий, і зібране тобою вже не заперечити.";
    return "🛡 Твій шлях: самозбереження. Багато таємниць так і лишилося за зачиненими дверима.";
}

// ---------- Рідкість персонажів ----------
// 0 звичайний, 1 рідкісний, 2 епічний, 3 легендарний
static const int SCP_RARITY[SCP_ROLES] = { 0,0,0,0,1, 2,2,2,2, 0,0,0,0,0, 1,1,2,0, 1,1,0,1,1,1, 3,3,3,2,2 };
static const int SCP_WEIGHT[4] = { 10, 5, 2, 1 };       // більше число — частіше випадає
static const char* const SCP_RARITY_NAME[4] = { "⚪️ Звичайний", "🔵 Рідкісний", "🟣 Епічний", "🟡 Легендарний" };

// ---------- Профіль (окремий файл, «скидання» його не стирає) ----------
struct ScpProfile {
    int last, brave, careful, self, clues;
    int times[SCP_ROLES], ends[SCP_ROLES], cycle[SCP_ROLES];  // ends — біти фіналів, cycle — уже випадав у цьому колі
    ScpProfile() : last(-1), brave(0), careful(0), self(0), clues(0), times(), ends(), cycle() {}
};

static ScpProfile scpProfLoad(const std::string& dir, long long chatId, long long playerId) {
    ScpProfile p;
    std::ifstream f(scpPlayerFile(dir, "prof", chatId, playerId).c_str());
    if (f >> p.last >> p.brave >> p.careful >> p.self >> p.clues)
        for (int r = 0; r < SCP_ROLES; ++r) f >> p.times[r] >> p.ends[r] >> p.cycle[r];

    // Гру почато ще до появи профілю — переносимо поточного персонажа зі збереження
    for (int r = 0; r < SCP_ROLES; ++r) if (p.times[r]) return p;
    const std::vector<ScpPlayer> v = scpLoad(scpPath(dir, chatId));
    for (size_t i = 0; i < v.size(); ++i) {
        const ScpPlayer& g = v[i];
        if (g.id != playerId || g.role < 0) continue;
        p.times[g.role] = p.cycle[g.role] = 1;
        p.last = g.role;
        p.brave = std::max(p.brave, g.brave);
        p.self = std::max(p.self, g.self);
        p.careful = std::max(p.careful, g.moves - g.brave - g.self);
        const int found = g.clues.empty() ? 0 : 1 + (int)std::count(g.clues.begin(), g.clues.end(), ',');
        p.clues = std::max(p.clues, found);
    }
    return p;
}

static void scpProfSave(const std::string& dir, long long chatId, long long playerId, const ScpProfile& p) {
    std::ofstream f(scpPlayerFile(dir, "prof", chatId, playerId).c_str(), std::ios::trunc);
    f << p.last << ' ' << p.brave << ' ' << p.careful << ' ' << p.self << ' ' << p.clues << '\n';
    for (int r = 0; r < SCP_ROLES; ++r) f << p.times[r] << ' ' << p.ends[r] << ' ' << p.cycle[r] << '\n';
}

// Нова роль: без повторів, доки не випадуть усі; шанс залежить від рідкості
static int scpPickRole(ScpProfile& p) {
    int total = 0;
    for (int r = 0; r < SCP_ROLES; ++r) if (!p.cycle[r] && r != p.last) total += SCP_WEIGHT[SCP_RARITY[r]];
    if (total == 0) {                                   // коло пройдено — починаємо нове
        for (int r = 0; r < SCP_ROLES; ++r) p.cycle[r] = 0;
        for (int r = 0; r < SCP_ROLES; ++r) if (r != p.last) total += SCP_WEIGHT[SCP_RARITY[r]];
    }
    int x = randInt(1, total), role = 0;
    for (; role < SCP_ROLES; ++role) {
        if (p.cycle[role] || role == p.last) continue;
        x -= SCP_WEIGHT[SCP_RARITY[role]];
        if (x <= 0) break;
    }
    p.cycle[role] = 1; p.last = role; ++p.times[role];
    return role;
}

struct ScpTotals { int games, played, finished, victories, fullRoles, deaths, mad, legendary; };

static ScpTotals scpTotals(const ScpProfile& p) {
    ScpTotals t = ScpTotals();
    for (int r = 0; r < SCP_ROLES; ++r) {
        t.games += p.times[r];
        if (p.times[r]) { ++t.played; if (SCP_RARITY[r] == 3) ++t.legendary; }
        const int e = p.ends[r];
        for (int b = 2; b < 7; ++b) t.finished += (e >> b) & 1;
        t.victories += (e >> 2) & 1;
        if ((e & 0x7C) == 0x7C) ++t.fullRoles;
        t.deaths += e & 1;
        t.mad += (e >> 1) & 1;
    }
    return t;
}

static std::string scpProfileText(const ScpProfile& p, const std::string& name) {
    const ScpTotals t = scpTotals(p);
    if (!t.games) return "👤 " + name + "\nПрофіль порожній. Напиши «фонд» і почни гру.";
    const char* style = (p.brave >= p.careful && p.brave >= p.self) ? "🔥 Ризикований"
                        : (p.careful >= p.self ? "🔎 Обачний" : "🛡 Бережеш себе");
    std::string out = "👤 Профіль: " + name +
        "\n\n🎮 Ігор: " + std::to_string(t.games) +
        "\n🎭 Персонажів: " + std::to_string(t.played) + " з " + std::to_string(SCP_ROLES) +
        "\n🏁 Відкрито фіналів: " + std::to_string(t.finished) + " з " + std::to_string(SCP_ROLES * 5) +
        "\n🔎 Зачіпок за весь час: " + std::to_string(p.clues) +
        "\n\n🧭 Стиль гри: " + (p.brave + p.careful + p.self ? style : "ще невідомий") +
        "\nРизик: " + std::to_string(p.brave) + " · Обачність: " + std::to_string(p.careful) +
        " · Берегти себе: " + std::to_string(p.self) + "\n\n📚 Твої персонажі:";
    static const char* const E[7] = { "💀", "🌀", "👑", "🏃", "☕", "🕯", "🖤" };
    for (int r = 0; r < SCP_ROLES; ++r) {
        if (!p.times[r]) continue;
        std::string icons;
        for (int b = 0; b < 7; ++b) if ((p.ends[r] >> b) & 1) icons += E[b];
        out += "\n" + std::string(SCP_RARITY_NAME[SCP_RARITY[r]]).substr(0, std::string(SCP_RARITY_NAME[SCP_RARITY[r]]).find(' ')) +
               " " + SCP_ROLE_NAME[r] + " ×" + std::to_string(p.times[r]) + (icons.empty() ? std::string() : "  " + icons);
    }
    return out;
}

static const int SCP_ACH_PAGES = 3;          // 0 легкі, 1 середні, 2 важкі

static std::string scpAchievements(const ScpProfile& p, int page) {
    const ScpTotals t = scpTotals(p);
    int rare = 0, anom = 0;
    for (int r = 0; r < SCP_ROLES; ++r)
        if (p.times[r]) { if (SCP_RARITY[r] == 1) ++rare; if (SCP_IS_ANOM[r]) ++anom; }
    struct A { int level; const char* title; const char* what; int have, need; };
    const A a[] = {
        { 0, "Перший крок", "зіграти першу гру", t.games, 1 },
        { 0, "Перша зачіпка", "знайти одну зачіпку", p.clues, 1 },
        { 0, "Сміливець", "зробити першу ризиковану дію", p.brave, 1 },
        { 0, "Не поспішай", "5 обачних дій", p.careful, 5 },
        { 0, "Перепочинок", "вперше поберегти себе", p.self, 1 },
        { 0, "Слідопит", "знайти 10 зачіпок", p.clues, 10 },
        { 0, "Нове обличчя", "зіграти за 3 персонажів", t.played, 3 },
        { 0, "Синя картка", "отримати рідкісного персонажа", rare, 1 },
        { 0, "По той бік скла", "зіграти за аномалію", anom, 1 },
        { 0, "Дійшов до кінця", "відкрити перший фінал", t.finished, 1 },
        { 0, "Не пощастило", "вперше загинути", t.deaths, 1 },
        { 0, "Голоси в голові", "вперше збожеволіти", t.mad, 1 },
        { 1, "Переможець", "перша перемога", t.victories, 1 },
        { 1, "Завсідник", "зіграти 10 ігор", t.games, 10 },
        { 1, "Актор", "зіграти за 10 персонажів", t.played, 10 },
        { 1, "Десять кінців", "відкрити 10 фіналів", t.finished, 10 },
        { 1, "Відчайдух", "50 ризикованих дій", p.brave, 50 },
        { 1, "Обачний", "100 обачних дій", p.careful, 100 },
        { 1, "Виживальник", "50 разів поберегти себе", p.self, 50 },
        { 1, "Детектив", "знайти 100 зачіпок", p.clues, 100 },
        { 1, "Щасливчик", "отримати легендарного персонажа", t.legendary, 1 },
        { 2, "Легенда Фонду", "перемогти за 10 персонажів", t.victories, 10 },
        { 2, "Всі обличчя", "зіграти за всіх персонажів", t.played, SCP_ROLES },
        { 2, "Повна історія", "усі 5 фіналів одного персонажа", t.fullRoles, 1 },
        { 2, "Колекціонер", "відкрити 50 фіналів", t.finished, 50 },
        { 2, "Архів пам'яті", "знайти 1000 зачіпок", p.clues, 1000 },
        { 2, "Абсолют", "відкрити всі фінали", t.finished, SCP_ROLES * 5 } };
    static const char* const LEVEL[SCP_ACH_PAGES] = { "🟢 Легкі", "🟡 Середні", "🔴 Важкі" };
    std::string open, locked;
    int done = 0, pageDone = 0, pageAll = 0;
    const int n = (int)(sizeof(a) / sizeof(a[0]));
    for (int i = 0; i < n; ++i) {
        const bool ok = a[i].have >= a[i].need;
        done += ok;
        if (a[i].level != page) continue;
        ++pageAll; pageDone += ok;
        std::string line = std::string(a[i].title) + "\n     За що: " + a[i].what;
        if (ok) open += "\n✅ " + line;
        else {
            locked += "\n🔒 " + line;
            if (a[i].need > 1) locked += " (" + std::to_string(a[i].have) + "/" + std::to_string(a[i].need) + ")";
        }
    }
    return "🏆 Досягнення: " + std::to_string(done) + " з " + std::to_string(n) + "\n" + LEVEL[page] + ": " +
           std::to_string(pageDone) + " з " + std::to_string(pageAll) + "  (сторінка " + std::to_string(page + 1) +
           "/" + std::to_string(SCP_ACH_PAGES) + ")\n" + open + (open.empty() || locked.empty() ? "" : "\n") + locked;
}

// Кнопки гортання сторінок досягнень
static BtnRow scpAchNav(long long playerId, int page) {
    BtnRow r;
    const std::string pre = "fd|" + std::to_string(playerId) + "|0|0|ach";
    if (page > 0) r.push_back(Btn("◀️ Попередня сторінка", pre + std::to_string(page - 1)));
    if (page + 1 < SCP_ACH_PAGES) r.push_back(Btn("Наступна сторінка ▶️", pre + std::to_string(page + 1)));
    return r;
}

static std::string scpBtn(const ScpPlayer& s, const std::string& act) {
    return "fd|" + std::to_string(s.id) + "|" + std::to_string(s.day) + "|" + std::to_string(s.step) + "|" + act;
}

static std::string scpFdData(long long playerId, const std::string& act, long long extra = 0) {
    return "fd|" + std::to_string(playerId) + "|" + std::to_string(extra) + "|0|" + act;
}

// Під ігровими кнопками завжди є «Історія»; коли хід на сьогодні скінчено — ще й «Видалити».
static std::string scpKb(std::vector<BtnRow> rows, long long playerId, bool canDelete) {
    BtnRow prof;
    prof.push_back(Btn("👤 Профіль", scpFdData(playerId, "prof")));
    prof.push_back(Btn("🏆 Досягнення", scpFdData(playerId, "ach")));
    rows.push_back(prof);
    BtnRow last;
    last.push_back(Btn("📜 Історія", scpFdData(playerId, "hist")));
    if (canDelete) last.push_back(Btn("🗑 Видалити повідомлення", scpFdData(playerId, "del")));
    rows.push_back(last);
    return kbJson(rows);
}

static std::string scpNextKb(const ScpPlayer& s, const char* label) {
    return scpKb(std::vector<BtnRow>(1, BtnRow(1, Btn(label, scpBtn(s, "next")))), s.id, false);
}

// Разове повідомлення (список гравців, зачіпки) з кнопкою видалення. cmdId — команда, яку теж прибрати.
static void scpSendTemp(const std::string& token, long long chatId, long long playerId, long long cmdId,
                        const std::string& text) {
    tgSendKb(token, chatId, utf8Cut(text, 7500),
             kbJson(std::vector<BtnRow>(1, BtnRow(1, Btn("🗑 Видалити повідомлення",
                                                          scpFdData(playerId, "del", cmdId))))));
}

static void scpSendDoors(const std::string& token, const std::string& dataDir, long long chatId,
                         const ScpPlayer& s) {
    BtnRow row;
    row.push_back(Btn("🚪 Перші", scpBtn(s, "d0")));
    row.push_back(Btn("🚪 Другі", scpBtn(s, "d1")));
    row.push_back(Btn("🚪 Треті", scpBtn(s, "d2")));
    scpShow(token, dataDir, chatId, s.id, 0,
            std::string(SCP_LINE) + "\n🗂 ФОНД SCP · ЗОНА-19\n" + SCP_LINE + "\n\n" + s.name +
            ", перед тобою троє дверей.\nЗа однією з них твоя доля на наступні десять днів. "
            "Яку роль отримаєш, не знає ніхто.\n\n🚪   🚪   🚪\n\nОбирай:",
            scpKb(std::vector<BtnRow>(1, row), s.id, false));
}

static void scpSendScene(const std::string& token, const std::string& dataDir, long long chatId,
                         long long msgId, std::vector<ScpPlayer>& v, size_t i) {
    ScpPlayer& s = v[i];
    std::string bonus;
    if (!s.open) {
        if (s.step == 0) {                          // новий день
            ++s.day;
            if (s.day > SCP_DAYS) s.day = SCP_DAYS;
            if (s.day > 1) {                        // нічний сон і випадковий бонус
                s.hp = std::min(SCP_MAX_HP, s.hp + 1);
                s.mind = std::min(SCP_MAX_MIND, s.mind + 1);
                if (randInt(1, 100) <= SCP_BUFF_CHANCE) {
                    const int b = randInt(0, 2);
                    if (b == 0)      { s.hp = std::min(SCP_MAX_HP, s.hp + 2);       bonus = "🎁 Бонус дня: аптечка\n\n"; }
                    else if (b == 1) { s.mind = std::min(SCP_MAX_MIND, s.mind + 2); bonus = "🎁 Бонус дня: міцна кава\n\n"; }
                    else             { s.shield = 1;                                bonus = "🎁 Бонус дня: щит від однієї рани\n\n"; }
                }
            }
        }
        s.open = 1;
    }
    const ScpScene& sc = scpScene(s);
    std::vector<BtnRow> rows;
    if (s.day == SCP_DAYS)                          // фінал гравець не обирає
        rows.push_back(BtnRow(1, Btn("🏁 Дізнатися свій фінал", scpBtn(s, "0"))));
    else
        for (int k = 0; k < 3; ++k)
            rows.push_back(BtnRow(1, Btn(sc.o[k].label, scpBtn(s, std::to_string(k)))));
    scpSave(scpPath(dataDir, chatId), v);
    scpShow(token, dataDir, chatId, s.id, msgId, bonus + scpSceneText(s), scpKb(rows, s.id, false), scpSceneImg(s));
}

static void handleScpCommand(const std::string& token, const std::string& dataDir, long long chatId,
                             const Member& m, const std::vector<std::string>& low, long long cmdId) {
    const std::string path = scpPath(dataDir, chatId);
    std::vector<ScpPlayer> v = scpLoad(path);
    if (low.size() > 1 && (low[1] == "гравці" || low[1] == "топ")) {
        std::string t = std::string(SCP_LINE) + "\n🗂 Особовий склад Фонду\n" + SCP_LINE;
        for (size_t i = 0; i < v.size(); ++i) {
            std::string medals;
            static const char* const E[7] = { "💀", "🌀", "👑", "🏃", "☕", "🕯", "🖤" };
            for (int b = 0; b < 7; ++b) if ((v[i].endings >> b) & 1) medals += E[b];
            t += "\n\n№" + std::to_string(v[i].num) + " " + v[i].name + "\n" +
                 (v[i].role < 0 ? std::string("🚪 чекає біля дверей")
                                : std::string(SCP_ROLE_NAME[v[i].role]) + " " +
                                  scpRepeat("▰", v[i].day) + scpRepeat("▱", SCP_DAYS - v[i].day)) +
                 (medals.empty() ? std::string() : "\nФінали: " + medals);
        }
        scpSendTemp(token, chatId, m.id, cmdId, v.empty() ? "Ще ніхто не грав. Напиши «фонд»." : t);
        return;
    }
    if (low.size() > 1 && startsWith(low[1], "зачіп")) {
        for (size_t k = 0; k < v.size(); ++k)
            if (v[k].id == m.id && v[k].role >= 0) {
                scpSendTemp(token, chatId, m.id, cmdId,
                            scpWho(v[k]) + "\n" + SCP_ROLE_NAME[v[k].role] + "\n\n" + scpClueList(v[k], -1));
                return;
            }
        scpSendTemp(token, chatId, m.id, cmdId, "🚪 У тебе зараз немає активної гри. Напиши «фонд».");
        return;
    }
    if (low.size() > 1 && (startsWith(low[1], "проф") || startsWith(low[1], "досяг"))) {
        const ScpProfile pr = scpProfLoad(dataDir, chatId, m.id);
        if (startsWith(low[1], "проф"))
            scpSendTemp(token, chatId, m.id, cmdId, scpProfileText(pr, m.name.empty() ? m.username : m.name));
        else {
            std::vector<BtnRow> rows(1, scpAchNav(m.id, 0));
            rows.push_back(BtnRow(1, Btn("🗑 Видалити повідомлення", scpFdData(m.id, "del", cmdId))));
            tgSendKb(token, chatId, scpAchievements(pr, 0), kbJson(rows));
        }
        return;
    }
    if (low.size() > 1 && startsWith(low[1], "істор")) {
        int page = -1, pages = 1;
        const std::string t = scpHistText(dataDir, chatId, m.id, page, pages);
        scpSendTemp(token, chatId, m.id, cmdId, t);
        return;
    }
    size_t i = 0;
    while (i < v.size() && v[i].id != m.id) ++i;
    if (i == v.size()) {                 // номер — по черзі приєднання
        ScpPlayer n;
        n.id = m.id;
        n.num = (int)v.size() + 1;
        v.push_back(n);
    }
    ScpPlayer& s = v[i];
    s.name = cleanField(m.name.empty() ? m.username : m.name);
    {   // попередню команду «фонд» прибираємо, нову запам'ятовуємо
        ScpScreen sc = scpScreenLoad(dataDir, chatId, m.id);
        scpDeleteMsg(token, chatId, sc.cmd);
        sc.cmd = cmdId;
        scpScreenSave(dataDir, chatId, m.id, sc);
    }
    if (s.lastDate == dateStr(0)) {
        scpSave(path, v);
        scpShow(token, dataDir, chatId, s.id, 0, scpWho(s) + "\n⏳ На сьогодні все. Продовження завтра.",
                scpKb(std::vector<BtnRow>(), s.id, true));
        return;
    }
    if (s.role < 0) { scpSave(path, v); scpSendDoors(token, dataDir, chatId, s); return; }
    if (!s.open && s.day == 0) {         // роль уже випала, перший день ще не почато
        scpSave(path, v);
        scpShow(token, dataDir, chatId, s.id, 0,
                scpWho(s) + "\n" + SCP_ROLE_NAME[s.role] + "\n\n" + SCP_ROLE_INTRO[s.role],
                scpNextKb(s, "▶️ Почати перший день"), scpRoleImg(s.role) + "_card");
        return;
    }
    scpSendScene(token, dataDir, chatId, 0, v, i);
}

// «скидання @нік» (лише власник)
static void handleScpReset(const std::string& token, const std::string& dataDir, long long chatId,
                           const Member& owner, const std::vector<std::string>& low) {
    if (low.size() < 2) { sendMessage(token, chatId, "✍️ Напиши так: скидання @нік"); return; }
    long long id = 0;
    if (low[1] == "себе" || low[1] == "собі" || low[1] == "me") id = owner.id;
    else {
        const std::vector<Member> members = loadMembers(dataPath(dataDir, "members_" + std::to_string(chatId) + ".txt"));
        const Member* f = findMember(members, low[1]);
        if (f) id = f->id;
    }
    const std::string path = scpPath(dataDir, chatId);
    std::vector<ScpPlayer> v = scpLoad(path);
    for (size_t i = 0; i < v.size(); ++i) {
        if (v[i].id != id) continue;
        ScpPlayer fresh;
        fresh.id = v[i].id; fresh.num = v[i].num; fresh.name = v[i].name;
        v[i] = fresh;
        scpSave(path, v);
        scpHistClear(dataDir, chatId, id);
        sendMessage(token, chatId, "♻️ " + scpWho(fresh) + ": гру скинуто. Напиши «фонд», щоб почати заново.");
        return;
    }
    sendMessage(token, chatId, "⚠️ Не знайшов такого гравця в цьому чаті.");
}

static void handleScpCallback(const std::string& token, const std::string& dataDir,
                              const std::set<long long>& allowed, const std::string& chunk, size_t cbPos) {
    const std::string idPat = "\"callback_query\":{\"id\":\"";
    const std::string cbId = readJsonString(chunk, cbPos + idPat.size() - 1);
    Member from;
    const std::string chatPat = "\"chat\":{\"id\":";
    size_t cp = chunk.find(chatPat, cbPos);
    size_t mp = findKey(chunk, "message_id", cbPos);
    size_t dp = chunk.rfind("\"data\":\"");
    if (!parseUserAt(chunk, cbPos, from) || cp == std::string::npos || mp == std::string::npos ||
        dp == std::string::npos || dp < cbPos) { tgAnswerCb(token, cbId, ""); return; }
    const long long chatId = std::strtoll(chunk.c_str() + cp + chatPat.size(), nullptr, 10);
    const long long msgId = std::strtoll(chunk.c_str() + mp, nullptr, 10);
    if (chatId < 0 && !allowed.empty() && !allowed.count(chatId)) return;
    if (isIgnored(dataDir, from) || !isAllowedUsername(from.username) || !hasCmdAccess("фонд", from.username) ||
        isSilenced(dataDir, chatId)) { tgAnswerCb(token, cbId, "Зараз тобі це недоступно."); return; }

    const std::vector<std::string> p = splitBar(readJsonString(chunk, dp + 7), 5);   // fd|гравець|день|крок|дія
    if (p.size() < 5) { tgAnswerCb(token, cbId, ""); return; }
    if (std::strtoll(p[1].c_str(), nullptr, 10) != from.id) {
        tgAnswerCb(token, cbId, "Це не твоя історія. Напиши «фонд»."); return;
    }
    // --- Історія / назад / видалити: працюють завжди, навіть коли день уже завершено ---
    if (p[4] == "del") {
        const ScpScreen sc = scpScreenLoad(dataDir, chatId, from.id);
        const long long cmdId = msgId == sc.msg ? sc.cmd : std::strtoll(p[2].c_str(), nullptr, 10);
        const bool ok = scpDeleteMsg(token, chatId, msgId);
        if (msgId == sc.msg) scpDeleteMsg(token, chatId, scpPicLoad(dataDir, chatId, from.id));
        scpDeleteMsg(token, chatId, cmdId);      // чужу команду бот видалить лише якщо він адмін
        tgAnswerCb(token, cbId, ok ? "🗑 Видалено" : "Не вдалося видалити (повідомлення старше 48 год?)");
        return;
    }
    if (startsWith(p[4], "hist")) {              // hist — остання сторінка, hist0, hist1...
        int page = p[4].size() > 4 ? atoi(p[4].c_str() + 4) : -1, pages = 1;
        const std::string t = scpHistText(dataDir, chatId, from.id, page, pages);
        std::vector<BtnRow> rows;
        BtnRow nav;
        if (page > 0) nav.push_back(Btn("◀️ Раніше", scpFdData(from.id, "hist" + std::to_string(page - 1))));
        if (page + 1 < pages) nav.push_back(Btn("Пізніше ▶️", scpFdData(from.id, "hist" + std::to_string(page + 1))));
        if (!nav.empty()) rows.push_back(nav);
        const ScpScreen sc = scpScreenLoad(dataDir, chatId, from.id);
        const Btn last = msgId == sc.msg ? Btn("⬅️ Назад", scpFdData(from.id, "back"))
                                         : Btn("🗑 Видалити повідомлення", scpFdData(from.id, "del"));
        rows.push_back(BtnRow(1, last));
        tgAnswerCb(token, cbId, "");
        tgEditKb(token, chatId, msgId, t, kbJson(rows));
        return;
    }
    if (p[4] == "prof" || startsWith(p[4], "ach")) {       // профіль і досягнення
        const bool prof = p[4] == "prof";
        const ScpProfile pr = scpProfLoad(dataDir, chatId, from.id);
        int page = prof || p[4].size() < 4 ? 0 : atoi(p[4].c_str() + 3);
        if (page < 0 || page >= SCP_ACH_PAGES) page = 0;
        const std::string t = prof ? scpProfileText(pr, from.name.empty() ? from.username : from.name)
                                   : scpAchievements(pr, page);
        const ScpScreen sc = scpScreenLoad(dataDir, chatId, from.id);
        BtnRow nav;
        nav.push_back(Btn("📜 Історія", scpFdData(from.id, "hist")));
        nav.push_back(prof ? Btn("🏆 Досягнення", scpFdData(from.id, "ach"))
                           : Btn("👤 Профіль", scpFdData(from.id, "prof")));
        std::vector<BtnRow> rows;
        if (!prof) rows.push_back(scpAchNav(from.id, page));
        rows.push_back(nav);
        rows.push_back(BtnRow(1, msgId == sc.msg ? Btn("⬅️ Назад", scpFdData(from.id, "back"))
                                                 : Btn("🗑 Видалити повідомлення", scpFdData(from.id, "del"))));
        tgAnswerCb(token, cbId, "");
        tgEditKb(token, chatId, msgId, utf8Cut(t, 7500), kbJson(rows));
        return;
    }
    if (p[4] == "back") {
        const ScpScreen sc = scpScreenLoad(dataDir, chatId, from.id);
        tgAnswerCb(token, cbId, "");
        if (msgId == sc.msg && !sc.text.empty()) tgEditKb(token, chatId, msgId, sc.text, sc.kb);
        return;
    }
    const std::string path = scpPath(dataDir, chatId);
    std::vector<ScpPlayer> v = scpLoad(path);
    size_t i = 0;
    while (i < v.size() && v[i].id != from.id) ++i;
    const std::string act = p[4];
    const bool door = act.size() == 2 && act[0] == 'd';
    const bool next = act == "next";
    if (i == v.size() || v[i].lastDate == dateStr(0) || v[i].day != atoi(p[2].c_str()) ||
        v[i].step != atoi(p[3].c_str()) || (door ? v[i].role >= 0 : v[i].role < 0) ||
        (!door && (next ? v[i].open != 0 : v[i].open == 0))) {
        tgAnswerCb(token, cbId, "Цей хід уже неактуальний."); return;
    }
    ScpPlayer& s = v[i];

    if (door) {                       // двері -> випадкова роль
        tgAnswerCb(token, cbId, "Двері відчиняються...");
        scpHistClear(dataDir, chatId, from.id);      // нова гра — нова історія
        ScpProfile pr = scpProfLoad(dataDir, chatId, from.id);
        s.role = scpPickRole(pr);
        scpProfSave(dataDir, chatId, from.id, pr);
        s.clues.clear();
        s.day = s.step = s.open = s.shield = 0;
        s.evOff = randInt(0, SCP_EVENTS - 1);
        s.hp = SCP_ROLE_STAT[s.role][0];
        s.mind = SCP_ROLE_STAT[s.role][1];
        s.key = 0;
        s.brave = s.self = s.moves = 0;
        scpSave(path, v);
        scpShow(token, dataDir, chatId, s.id, msgId,
                 std::string(SCP_LINE) + "\n🚪 За дверима твоя роль:\n\n" + SCP_ROLE_NAME[s.role] + "\n" +
                 SCP_RARITY_NAME[SCP_RARITY[s.role]] + "\n" + SCP_LINE +
                 "\n\n" + SCP_ROLE_INTRO[s.role] + "\n\n" + scpStats(s) +
                 "\n\n🧭 Фінал ти не обираєш: його визначать твої дії за дев'ять днів." ,
                 scpNextKb(s, "▶️ Почати перший день"), scpRoleImg(s.role) + "_card");
        return;
    }
    if (next) {
        tgAnswerCb(token, cbId, "");
        scpSendScene(token, dataDir, chatId, msgId, v, i);
        return;
    }
    const bool finale = s.day == SCP_DAYS;
    if (act.size() != 1 || act[0] < '0' || act[0] > (finale ? '4' : '2')) { tgAnswerCb(token, cbId, ""); return; }
    const int k = finale ? scpFinalFor(s) : act[0] - '0';
    const ScpOpt& o = k < 3 ? scpScene(s).o[k] : SCP_EXTRA_FINAL[s.role][k - 3];
    tgAnswerCb(token, cbId, "");

    const bool bad = o.bad != nullptr && randInt(1, 100) <= SCP_RISK;
    std::string result = bad ? o.bad : o.text;
    int dhp = bad ? -4 : o.hp;
    const int dmind = bad ? -3 : o.mind;
    const int dkey = bad ? 0 : o.key;
    // картинку визначаємо до зміни дня й кроку
    std::string img = finale ? scpRoleImg(s.role) + "_final" + std::to_string(k + 1)
                             : scpSceneImg(s) + "_v" + std::to_string(k + 1) + (bad ? "_fail" : "");
    // запис в історію — до зміни дня й кроку
    scpHistAdd(dataDir, chatId, s.id,
               "День " + std::to_string(s.day) + (finale ? std::string(", фінал") :
               std::string(s.step == 0 ? ", ранок" : (s.step == 1 ? ", день" : ", вечір"))) +
               " · " + scpScene(s).title + "  ➡️ " + o.label + (bad ? "  ⚠️ " : "  — ") + (bad ? o.bad : o.text));
    if (!finale) {                       // стиль гри впливає на фінали
        ++s.moves;
        if (o.bad) ++s.brave;            // ризикнув (навіть якщо пощастило)
        else if (o.key == 0) ++s.self;   // поберіг себе
    }
    ScpProfile pr = scpProfLoad(dataDir, chatId, from.id);
    if (!finale) {
        if (o.bad) ++pr.brave; else if (o.key == 0) ++pr.self; else ++pr.careful;
    }
    int fresh = -1;
    if (dkey > 0 && o.clue) {
        ++pr.clues;
        fresh = scpClueId(s, k);
        s.clues += (s.clues.empty() ? "" : ",") + std::to_string(fresh);
    }
    if (dhp < 0 && s.shield) { dhp = 0; s.shield = 0; result += "\n🛡 Щит прийняв удар."; }
    const int oldHp = s.hp, oldMind = s.mind;
    s.hp = std::max(0, std::min(SCP_MAX_HP, s.hp + dhp));
    s.mind = std::max(0, std::min(SCP_MAX_MIND, s.mind + dmind));
    s.key = std::min(SCP_MAX_KEY, s.key + dkey);
    if (s.day < 5) { s.hp = std::max(1, s.hp); s.mind = std::max(1, s.mind); }   // раніше 5-го дня не гинуть

    std::string res = scpWho(s) + "\n➡️ " + o.label + "\n\n" + (bad ? "⚠️ " : "") + result;
    std::string change;
    if (s.hp < oldHp) change += "\n💔 Тебе поранено";
    if (s.hp > oldHp) change += "\n❤️‍🩹 Стало легше";
    if (s.mind < oldMind) {
        const char* why = scpNerveReason(scpClueId(s, k), bad);
        change += std::string("\n😰 Нерви здають: ") +
                  (why ? std::string(why) : "після події «" + std::string(scpScene(s).title) + "»");
    }
    if (s.mind > oldMind) change += "\n😌 Трохи спокійніше";
    if (fresh >= 0) change += std::string("\n🔎 Нова зачіпка: ") + o.clue;

    int e = -1;
    if (s.hp <= 0) e = 0;
    else if (s.mind <= 0) e = 1;
    else if (finale) e = 2 + k;

    if (e >= 0) pr.ends[s.role] |= 1 << e;
    scpProfSave(dataDir, chatId, from.id, pr);
    s.open = 0;
    if (e < 0) {
        res += (change.empty() ? std::string() : "\n" + change) + "\n\n" + scpStats(s) + "\n\n" + scpClueList(s, fresh);
        if (++s.step >= 3) {                          // день закрито
            s.step = 0;
            s.lastDate = dateStr(0);
            res += "\n\n🌙 День " + std::to_string(s.day) + " завершено. Напиши «фонд» завтра.";
            scpSave(path, v);
            scpShow(token, dataDir, chatId, s.id, msgId, res, scpKb(std::vector<BtnRow>(), s.id, true), img);
        } else {
            scpSave(path, v);
            scpShow(token, dataDir, chatId, s.id, msgId, res, scpNextKb(s, "▶️ Далі"), img);
        }
        return;
    }
    s.endings |= 1 << e;
    if (e == 0) img = "end_death";
    if (e == 1) img = "end_madness";
    if (finale && !scpEpilogue(s).empty()) res += "\n\n" + scpEpilogue(s);
    res += std::string("\n\n") + SCP_LINE + "\n" + SCP_END_TEXT[e] + "\n" + SCP_ROLE_NAME[s.role] +
           " · " + (finale ? std::string("усі десять днів пройдено") : "історія обірвалась на дні " + std::to_string(s.day)) +
           "\n" + SCP_LINE + "\n\n" + scpClueList(s, fresh) + "\n\nЗавтра напиши «фонд»: на тебе чекають нові двері.";
    s.role = -1;
    s.day = s.step = 0;
    s.lastDate = dateStr(0);
    scpSave(path, v);
    scpShow(token, dataDir, chatId, s.id, msgId, res, scpKb(std::vector<BtnRow>(), s.id, true), img);
}

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
#else
    // Київський час незалежно від налаштувань сервера (працює навіть без пакета tzdata).
    // EET = UTC+2 взимку, EEST = UTC+3 влітку; перехід: остання неділя березня / жовтня.
    setenv("TZ", "EET-2EEST,M3.5.0/3,M10.5.0/4", 1);
    tzset();
#endif

    // --- Налаштування ---
    std::string token;
    const char* envToken = getenv("TG_BOT_TOKEN");
    if (envToken) token = trim(envToken);
    if (token.empty()) token = readTextFile("token.txt");
    if (token.empty()) {
        std::cerr << "❌ Немає токена. Створіть token.txt або задайте змінну TG_BOT_TOKEN." << std::endl;
        return 1;
    }

    // Відео: cookies для Instagram (необов'язково) і видалення повідомлення з посиланням
    // (за замовчуванням ВВІМКНЕНО; вимкнути: VIDEO_DELETE_ORIGINAL=0). Стосується лише відео, не фото.
    const std::string igCookies = getEnv("IG_COOKIES");
    const bool deleteOriginal = (getEnv("VIDEO_DELETE_ORIGINAL") != "0");
    g_asFileMode = toLowerUa(getEnv("SEND_AS_FILE"));   // "", "1" (усе файлом) або "ig" (лише Instagram)

    std::set<long long> allowedChats;
    {
        std::ifstream f("allowed_chats.txt");
        std::string line;
        while (std::getline(f, line)) {
            line = trim(line);
            if (!line.empty()) allowedChats.insert(std::strtoll(line.c_str(), nullptr, 10));
        }
    }

    {
        // ALLOWED_CHATS="123456,-100987654"
        std::string env = getEnv("ALLOWED_CHATS");
        std::string num;
        for (size_t i = 0; i <= env.size(); ++i) {
            if (i == env.size() || env[i] == ',') {
                num = trim(num);
                if (!num.empty()) allowedChats.insert(std::strtoll(num.c_str(), nullptr, 10));
                num.clear();
            } else {
                num += env[i];
            }
        }
    }

    // DATA_DIR — папка постійного тому (на Northflank, напр. /data), щоб дані не губилися після рестарту
    std::string dataDir = getEnv("DATA_DIR");
    if (!dataDir.empty()) {
#ifndef _WIN32
        system(("mkdir -p \"" + dataDir + "\" 2>/dev/null").c_str());
#endif
        std::string testFile = dataDir + "/.write_test";
        std::ofstream tf(testFile.c_str(), std::ios::trunc);
        if (tf.is_open()) {
            tf << "ok";
            tf.close();
            remove(testFile.c_str());
            std::cout << "✅ DATA_DIR доступна для запису: " << dataDir << std::endl;
        } else {
            std::cerr << "❌ DATA_DIR '" << dataDir << "' НЕ доступна для запису (немає тому або прав). "
                         "Пишу в поточну папку — дані зникнуть після рестарту!" << std::endl;
            dataDir.clear();
        }
    }

    // id власника для «шпигунського» чату: змінна OWNER_CHAT_ID або файл owner_id.txt (бот сам його створює)
    spyOwnerFile() = dataPath(dataDir, "owner_id.txt");
    {
        std::string v = getEnv("OWNER_CHAT_ID");
        if (v.empty()) v = readTextFile(spyOwnerFile());
        if (allDigits(v)) spyOwnerId() = std::strtoll(v.c_str(), nullptr, 10);
        std::cout << (spyOwnerId() ? "👁 Шпигун: власник відомий" : "👁 Шпигун: власник ще не писав боту") << std::endl;
    }
    // Лічильник запусків: файл лежить у DATA_DIR. Якщо після рестарту число росте (2, 3, ...) —
    // дані реально переживають рестарт, незалежно від того, що показує /proc/mounts.
    int bootCount = 0;
    {
        const std::string bcPath = dataPath(dataDir, "boot_count.txt");
        std::string bc = readTextFile(bcPath);
        if (!bc.empty()) bootCount = std::atoi(bc.c_str());
        ++bootCount;
        writeTextFile(bcPath, std::to_string(bootCount));
        std::cout << "🔁 Запуск №" << bootCount << " (файл " << bcPath << ")" << std::endl;
    }
    const bool dataPersistent = !dataDir.empty() && (isMountPoint(dataDir) || bootCount > 1);
    if (dataDir.empty()) {
        std::cerr << "❌❌ DATA_DIR НЕ ЗАДАНО: олівці й дедлайни лежать у контейнері "
                     "і ЗНИКНУТЬ після кожного деплою. Задай DATA_DIR=/data і підключи том." << std::endl;
    } else if (!dataPersistent) {
        std::cerr << "⚠️ '" << dataDir << "': том поки не підтверджено (запуск №1 або дані не збереглися). "
                     "Перезапусти сервіс: якщо запуск буде №2 — том працює. Mount path тому має бути "
                     + dataDir << std::endl;
    } else {
        std::cout << "💾 '" << dataDir << "' — окремий том, дані переживуть деплой" << std::endl;
    }
    std::string activeChatFile = dataDir.empty() ? "active_chat.txt" : dataDir + "/active_chat.txt";
    g_dataDir = dataDir;
    adminsFilePath() = dataPath(dataDir, "admins.txt");
    loadAdmins();
    extraAllowedPath() = dataPath(dataDir, "allowed_users.txt");
    loadExtraAllowed();
    cmdAccessPath() = dataPath(dataDir, "cmd_access.txt");
    loadCmdAccess();
    std::cout << "👑 Власник: " << OWNER_DISPLAY << std::endl;
    std::cout << "👑 Адмінів: " << adminSet().size() << " (файл " << adminsFilePath() << ")" << std::endl;
    graphLoadSubs();

    // --- Створюємо файли даних при старті, якщо їх ще немає; наявні НЕ чіпаємо (дані беруться звідти) ---
    {
        std::vector<std::string> files;
        files.push_back("daily_state.txt");
        files.push_back("active_chat.txt");
        for (std::set<long long>::iterator it = allowedChats.begin(); it != allowedChats.end(); ++it) {
            std::string id = std::to_string(*it);
            files.push_back("pencils_" + id + ".txt");
            files.push_back("pencil_top_" + id + ".txt");
            files.push_back("deadlines_" + id + ".txt");
            files.push_back("members_" + id + ".txt");
            files.push_back("reminded_" + id + ".txt");
        }
        for (size_t i = 0; i < files.size(); ++i) {
            std::string fp = dataPath(dataDir, files[i]);
            if (fileSize(fp) < 0) {
                writeTextFile(fp, "");
                std::cout << "📄 Створено файл: " << fp << std::endl;
            } else {
                std::cout << "📂 Знайдено файл: " << fp << " (" << fileSize(fp) << " байт)" << std::endl;
            }
        }
        for (std::set<long long>::iterator it = allowedChats.begin(); it != allowedChats.end(); ++it) {
            std::string id = std::to_string(*it);
            std::cout << "📊 Чат " << id << ": олівців " << loadPencils(dataPath(dataDir, "pencils_" + id + ".txt")).size()
                      << ", дедлайнів " << loadDeadlines(deadlinesPath(dataDir, *it)).size() << std::endl;
        }
    }

    long long activeChatForCron = 0;
    {
        std::string s = readTextFile(activeChatFile);
        if (!s.empty()) activeChatForCron = std::strtoll(s.c_str(), nullptr, 10);
    }

    // --- Діагностика при старті (токен у лог НЕ виводиться) ---
    std::cout << "🔧 TG_BOT_TOKEN: " << (getenv("TG_BOT_TOKEN") ? "заданий" : "НЕ заданий (беру token.txt)")
              << ", довжина токена: " << token.size() << std::endl;
    std::cout << "🔧 yt-dlp: " << shortText(firstLine(runAndRead("yt-dlp --version")), 200) << std::endl;
    std::cout << "🔧 ffmpeg: " << shortText(firstLine(runAndRead("ffmpeg -version")), 200) << std::endl;
    std::cout << "🔧 gallery-dl: " << shortText(firstLine(runAndRead("gallery-dl --version")), 200) << std::endl;
    std::cout << "🔧 IG_COOKIES: " << (igCookies.empty() ? "не заданий" : igCookies)
              << ", видаляти оригінал посилання (лише відео): " << (deleteOriginal ? "так" : "ні") << std::endl;
    std::cout << "🔧 Дозволені чати (" << allowedChats.size() << "):";
    for (std::set<long long>::iterator it = allowedChats.begin(); it != allowedChats.end(); ++it)
        std::cout << " " << *it;
    std::cout << std::endl;
    std::cout << "🔧 DATA_DIR: " << (dataDir.empty() ? "не заданий" : dataDir) << std::endl;
    {
        time_t nowT = time(nullptr);
        char tb[32];
        strftime(tb, sizeof(tb), "%Y-%m-%d %H:%M:%S", localtime(&nowT));
        std::cout << "🔧 Час на сервері (TZ): " << tb << std::endl;
    }

    // Знімаємо webhook (він блокує getUpdates) і перевіряємо токен
    {
        std::string r = execCurl("https://api.telegram.org/bot" + token + "/deleteWebhook", 15);
        std::cout << "🔧 deleteWebhook: " << (contains(r, "\"ok\":true") ? "ok" : "ПОМИЛКА " + r) << std::endl;
        std::string me = execCurl("https://api.telegram.org/bot" + token + "/getMe", 15);
        if (contains(me, "\"ok\":true")) {
            size_t u = me.find("\"username\":\"");
            std::string name = (u != std::string::npos) ? readJsonString(me, u + 11) : "?";
            std::cout << "🔧 getMe: ok, бот @" << name << std::endl;
        } else {
            std::cerr << "❌ getMe: ТОКЕН НЕ ПРАЦЮЄ. Відповідь Telegram: " << (me.empty() ? "порожньо (немає інтернету або curl?)" : me) << std::endl;
        }
    }

    std::cout << "🤖 Бот «Живчик» (Івано-Франківськ - повний день) запущено!" << std::endl;

    long long offset = 0;
    const std::string stateFile = dataPath(dataDir, "daily_state.txt");
    int lastSentDay = -1, lastGreetDay = -1;
    {
        std::string st = readTextFile(stateFile);
        if (!st.empty()) sscanf(st.c_str(), "%d %d", &lastSentDay, &lastGreetDay);
    }
    time_t lastReminderCheck = 0;

    while (true) {
        // --- Видаляємо повідомлення з посиланнями, час яких настав ---
        runPendingDeletes(token);

        // --- Нагадування про дедлайни (перевірка раз на хвилину) ---
        if (time(nullptr) - lastReminderCheck >= 60) {
            lastReminderCheck = time(nullptr);
            if (!allowedChats.empty()) {
                for (std::set<long long>::iterator it = allowedChats.begin(); it != allowedChats.end(); ++it)
                    checkDeadlineReminders(token, dataDir, *it);
            } else if (activeChatForCron != 0) {
                checkDeadlineReminders(token, dataDir, activeChatForCron);
            }
        }

        // --- Щоденна розсилка погоди (07:00) ---
        time_t now = time(nullptr);
        tm ltm = *localtime(&now);
        if (ltm.tm_hour == DAILY_HOUR && lastSentDay != ltm.tm_mday) {
            if (!allowedChats.empty()) {
                lastSentDay = ltm.tm_mday;
                std::string w = buildWeather(0);
                for (std::set<long long>::iterator it = allowedChats.begin(); it != allowedChats.end(); ++it)
                    if (!isSilenced(dataDir, *it)) sendMessage(token, *it, w);
            } else if (activeChatForCron != 0) {
                lastSentDay = ltm.tm_mday;
                if (!isSilenced(dataDir, activeChatForCron)) sendMessage(token, activeChatForCron, buildWeather(0));
            }
        }

        // --- Ранкове привітання (07:30) ---
        if (ltm.tm_hour == GREET_HOUR && ltm.tm_min >= GREET_MIN && lastGreetDay != ltm.tm_mday) {
            if (!allowedChats.empty()) {
                lastGreetDay = ltm.tm_mday;
                std::string g = buildMorningGreeting();
                for (std::set<long long>::iterator it = allowedChats.begin(); it != allowedChats.end(); ++it)
                    if (!isSilenced(dataDir, *it)) sendMessage(token, *it, g);
            } else if (activeChatForCron != 0) {
                lastGreetDay = ltm.tm_mday;
                if (!isSilenced(dataDir, activeChatForCron)) sendMessage(token, activeChatForCron, buildMorningGreeting());
            }
        }

        // --- Запам'ятовуємо, що розсилки за сьогодні вже були ---
        {
            static int savedSent = -2, savedGreet = -2;
            if (savedSent != lastSentDay || savedGreet != lastGreetDay) {
                savedSent = lastSentDay; savedGreet = lastGreetDay;
                writeTextFile(stateFile, std::to_string(lastSentDay) + " " + std::to_string(lastGreetDay));
            }
        }

        // --- Підписки на графік (команда «група»): оновлення раз на 5 хв + попередження за 10 хв до відключення ---
        {
            static time_t lastGraphRefresh = 0;
            if (!graphSubs().empty()) {
                if (time(nullptr) - lastGraphRefresh >= GRAPH_REFRESH_SEC) {
                    lastGraphRefresh = time(nullptr);
                    graphRefreshSubs(token, true, 0);
                }
                graphCheckWarnings(token);
            }
        }

        // --- Long polling: curl чекає до 20 с (або 2 с, поки є повідомлення на видалення) ---
        int pollTimeout = pendingDeletes().empty() ? 20 : 2;
        std::string content = execCurl("https://api.telegram.org/bot" + token +
                                       "/getUpdates?offset=" + std::to_string(offset) +
                                       "&timeout=" + std::to_string(pollTimeout), pollTimeout + 20);

        if (content.empty()) { // немає інтернету / збій curl
            std::this_thread::sleep_for(std::chrono::seconds(3));
            continue;
        }
        if (!contains(content, "\"ok\":true")) {
            std::cerr << "⚠️ Telegram повернув помилку: " << content << std::endl;
            std::this_thread::sleep_for(std::chrono::seconds(5));
            continue;
        }

        // --- Розбиваємо відповідь на окремі апдейти ---
        std::vector<size_t> starts;
        for (size_t p = content.find("\"update_id\":"); p != std::string::npos;
             p = content.find("\"update_id\":", p + 12)) {
            starts.push_back(p);
        }

        for (size_t k = 0; k < starts.size(); ++k) {
            size_t endPos = (k + 1 < starts.size()) ? starts[k + 1] : content.size();
            std::string chunk = content.substr(starts[k], endPos - starts[k]);

            size_t idPos = findKey(chunk, "update_id");
            if (idPos == std::string::npos) continue;
            long long updateId = std::strtoll(chunk.c_str() + idPos, nullptr, 10);
            if (updateId + 1 > offset) offset = updateId + 1; // підтверджуємо апдейт

            std::cout << "📥 Апдейт " << updateId << std::endl;
            {
                // Натискання inline-кнопки (вибір дати дедлайну)
                size_t cbPos = chunk.find("\"callback_query\":{");
                if (cbPos != std::string::npos) {
                    Member cbu;
                    if (chunk.find("\"data\":\"pr|") != std::string::npos)
                        handlePromoCallback(token, dataDir, chunk, cbPos);
                    else
                    if (chunk.find("\"data\":\"rl|") != std::string::npos)
                        handleRelayCallback(token, chunk, cbPos);
                    else if (chunk.find("\"data\":\"tr|") != std::string::npos)
                        handleTranslateCallback(token, allowedChats, chunk, cbPos);
                    else if (chunk.find("\"data\":\"gr|") != std::string::npos)
                        handleGraphCallback(token, allowedChats, chunk, cbPos);
                    else if (chunk.find("\"data\":\"gs|") != std::string::npos)
                        handleGroupCallback(token, chunk, cbPos);
                    else if (chunk.find("\"data\":\"fd|") != std::string::npos)
                        handleScpCallback(token, dataDir, allowedChats, chunk, cbPos);
                    else if (parseUserAt(chunk, cbPos, cbu) && isIgnored(dataDir, cbu)) { /* ігноруємо */ }
                    else
                        handleDeadlineCallback(token, dataDir, allowedChats, chunk, cbPos);
                    continue;
                }
            }
            // Тільки звичайні повідомлення (edited_message тощо ігноруємо)
            size_t msgPos = chunk.find("\"message\":{");
            if (msgPos == std::string::npos) continue;

            const std::string chatPat = "\"chat\":{\"id\":";
            size_t chatPos = chunk.find(chatPat, msgPos);
            if (chatPos == std::string::npos) continue;
            long long chatId = std::strtoll(chunk.c_str() + chatPos + chatPat.size(), nullptr, 10);

            { Member om; if (parseUserAt(chunk, msgPos, om)) spyRememberOwner(om); }

            // --- Власник міг закрити людині доступ до пп з ботом («заборонити пп @нік») — тоді бот її не чує в пп ---
            if (chatId > 0) {
                Member pg;
                if (parseUserAt(chunk, msgPos, pg) && !hasCmdAccess("пп", pg.username)) {
                    std::cout << "🔒 пп заборонено: " << pg.id << std::endl;
                    continue;
                }
            }

            // --- Пп з ботом: стікери, гіфки, фото, відео тощо від адміна -> копіюємо в обраний чат ---
            if (chatId > 0 && chunk.find("\"reply_to_message\"") == std::string::npos &&
                hasMediaPayload(chunk, msgPos)) {
                Member ms;
                if (parseUserAt(chunk, msgPos, ms) && hasCmdAccess("чат", ms.username)) {
                    std::map<long long, long long>::iterator rt = relayTargets().find(ms.id);
                    if (rt == relayTargets().end()) {
                        sendMessage(token, chatId, "📨 Спочатку обери чат: напиши «чат» і натисни кнопку.");
                    } else {
                        size_t mp = findKey(chunk, "message_id", msgPos);
                        long long mid = (mp != std::string::npos) ? std::strtoll(chunk.c_str() + mp, nullptr, 10) : 0;
                        if (mid != 0 && copyMessageTo(token, rt->second, chatId, mid))
                            sendMessage(token, chatId, "✅ Надіслано в " + relayTitle(rt->second));
                        else
                            sendMessage(token, chatId, "❌ Не вдалося надіслати в " + relayTitle(rt->second) +
                                                       " (перевір, що бот є в цьому чаті).");
                    }
                    continue;
                }
            }

            // --- Статистика чату (лише групи): рахуємо кожне повідомлення — стікери, гіфки, фото тощо теж ---
            if (chatId < 0 && (allowedChats.empty() || allowedChats.count(chatId))) {
                Member sm;
                if (parseUserAt(chunk, msgPos, sm) && !isIgnored(dataDir, sm)) {
                    const int kind = messageKind(chunk, msgPos);
                    if (kind != SK_SKIP) {
                        statsEnsureSince(dataDir, chatId);
                        bumpStats(statsPath(dataDir, chatId), sm.id, kind);
                        touchMember(dataPath(dataDir, "members_" + std::to_string(chatId) + ".txt"), sm);
                    }
                }
            }

            // Текст повідомлення — останнє "text" у блоці (на випадок reply_to_message)
            size_t textPos = chunk.rfind("\"text\":\"");
            std::string msgText;
            // Посилання на TikTok/Instagram можуть бути в підписі до медіа (caption) або «сховані» під словом (text_link)
            std::string extraLinks;
            {
                size_t capPos = chunk.rfind("\"caption\":\"");
                bool useCap = (capPos != std::string::npos && capPos > msgPos &&
                               (textPos == std::string::npos || capPos > textPos));
                size_t anchor = std::string::npos;   // з цього місця шукаємо entities основного повідомлення
                if (useCap) {
                    extraLinks += " " + readJsonString(chunk, capPos + 10);
                    anchor = capPos;
                } else if (textPos != std::string::npos && textPos >= msgPos) {
                    // Власний текст повідомлення: спершу прибираємо вкладені reply_to_message / external_reply / quote,
                    // щоб текст повідомлення, на яке відповіли, не плутався з власним (порядок полів у Telegram може бути різний)
                    std::string own = chunk.substr(msgPos);
                    own = stripJsonObject(own, "reply_to_message");
                    own = stripJsonObject(own, "external_reply");
                    own = stripJsonObject(own, "quote");
                    size_t ot = own.find("\"text\":\"");
                    msgText = (ot != std::string::npos) ? readJsonString(own, ot + 7) : readJsonString(chunk, textPos + 7);
                    anchor = textPos;
                }
                if (anchor != std::string::npos) {
                    size_t up = anchor;
                    // якщо після тексту йде блок reply_to_message — його посилання належать іншому повідомленню
                    size_t replyPos = chunk.find("\"reply_to_message\"", anchor);
                    const size_t scanEnd = (replyPos == std::string::npos) ? chunk.size() : replyPos;
                    while ((up = chunk.find("\"url\":\"", up)) != std::string::npos && up < scanEnd) {
                        extraLinks += " " + readJsonString(chunk, up + 6);
                        up += 7;
                    }
                }
            }
            // --- Шпигунський чат: кидаємо власнику юзернейм і текст (бот далі працює як звичайно) ---
            if (chatId == SPY_CHAT_ID) spyForward(token, chunk, msgPos, chatId, msgText);
            if (msgText.empty() && extraLinks.empty()) continue;

            // --- Приватний чат з ботом: адмін обирає чат і пише — бот пересилає туди текст ---
            if (chatId > 0 && !msgText.empty()) {
                Member ps;
                if (parseUserAt(chunk, msgPos, ps) && hasCmdAccess("чат", ps.username)) {
                    ParsedMsg ppm = parseMsg(msgText);
                    if (ppm.low.size() == 1 && (ppm.low[0] == "чат" || ppm.low[0] == "chat" || ppm.low[0] == "куди")) {
                        showRelayMenu(token, chatId, ps.id);
                        continue;
                    }
                    if (ppm.low.size() >= 1 && ppm.low[0] == "вимкнути" &&
                        (ppm.low.size() == 1 || startsWith(ppm.low[1], "пересил"))) {
                        relayTargets().erase(ps.id);
                        sendMessage(token, chatId, "🚫 Пересилання вимкнено.");
                        continue;
                    }
                    std::map<long long, long long>::iterator rt = relayTargets().find(ps.id);
                    if (rt != relayTargets().end() && msgText[0] != '/') {
                        if (sendMessage(token, rt->second, msgText))
                            sendMessage(token, chatId, "✅ Надіслано в " + relayTitle(rt->second));
                        else
                            sendMessage(token, chatId, "❌ Не вдалося надіслати в " + relayTitle(rt->second) +
                                                       " (перевір, що бот є в цьому чаті).");
                        continue;
                    }
                }
            }

            // --- «група» — підписка на графік відключень. Працює лише в приватному чаті (для будь-кого),
            //     у груповому чаті ігнорується. ---
            if (chatId > 0 && !msgText.empty()) {
                ParsedMsg gp = parseMsg(msgText);
                if (!gp.low.empty() && (gp.low[0] == "група" || gp.low[0] == "групу")) {
                    Member gm;
                    if (!(parseUserAt(chunk, msgPos, gm) && isIgnored(dataDir, gm))) {
                        if (parseUserAt(chunk, msgPos, gm) && !hasCmdAccess("група", gm.username))
                            sendMessage(token, chatId, std::string("⛔ Власник (") + OWNER_DISPLAY + ") закрив тобі доступ до цієї команди.");
                        else
                            handleGroupCommand(token, chatId, gp.low);
                    }
                    continue;
                }
            }

            // Адміни можуть користуватися всіма командами в пп з ботом, навіть якщо пп немає в списку дозволених
            bool adminPrivate = false;
            if (chatId > 0) {
                Member ap;
                adminPrivate = parseUserAt(chunk, msgPos, ap) && isAdminUsername(ap.username);
            }
            if (!adminPrivate && !allowedChats.empty() && allowedChats.find(chatId) == allowedChats.end()) {
                std::cout << "⛔ Чат " << chatId << " не в списку дозволених" << std::endl;
                continue;
            }

            if (!adminPrivate && chatId != activeChatForCron) {   // пп адміна не стає чатом для розсилок
                activeChatForCron = chatId;
                writeTextFile(activeChatFile, std::to_string(chatId));
            }

            {
                // Ігнорованих користувачів бот не чує взагалі
                Member igs;
                bool gotIgs = parseUserAt(chunk, msgPos, igs);
                if (gotIgs && isIgnored(dataDir, igs)) {
                    std::cout << "🙈 Ігнорую повідомлення від " << igs.id << std::endl;
                    continue;
                }
                // Білий список: якщо ALLOWED_USERNAMES не порожній — реагуємо лише на тих, хто там є
                if (gotIgs && !isAllowedUsername(igs.username)) {
                    std::cout << "🚫 Юзернейм не в білому списку, ігнорую: " << igs.id << std::endl;
                    continue;
                }
            }

            std::cout << "📩 Отримано: " << msgText << std::endl;

            // --- Посилання на відео/фото TikTok / Instagram -> відео або фото в чаті ---
            {
                std::vector<MediaLink> vLinks = extractMediaLinks(msgText + " " + extraLinks, 3);
                if (!SILENCE_ALLOW_INSTAGRAM && isSilenced(dataDir, chatId)) {   // у тиші — лише TikTok
                    for (size_t li = vLinks.size(); li-- > 0; )
                        if (vLinks[li].source == "Instagram") vLinks.erase(vLinks.begin() + li);
                }
                if (!vLinks.empty()) {
                    { Member vg; if (parseUserAt(chunk, msgPos, vg) && !hasCmdAccess("відео", vg.username)) continue; }   // власник закрив доступ
                    Member vs;
                    std::string who;
                    if (parseUserAt(chunk, msgPos, vs)) who = vs.name.empty() ? vs.username : vs.name;
                    size_t mp = findKey(chunk, "message_id", msgPos);
                    long long msgId = (mp != std::string::npos) ? std::strtoll(chunk.c_str() + mp, nullptr, 10) : 0;
                    if (msgId != 0) {
                        static std::set<std::pair<long long, long long> > seenMsgs;
                        if (!seenMsgs.insert(std::make_pair(chatId, msgId)).second) {
                            std::cout << "♻️ Повідомлення " << msgId << " уже оброблено, пропускаю" << std::endl;
                            continue;
                        }
                        if (seenMsgs.size() > 5000) seenMsgs.clear();
                    }
                    for (size_t li = 0; li < vLinks.size(); ++li)
                        processVideoLink(token, chatId, msgId, vLinks[li].url, vLinks[li].source, who, igCookies, deleteOriginal);
                    continue;
                }
            }
            if (msgText.empty()) continue;   // підпис без посилання — не команда
            ParsedMsg pm = parseMsg(msgText);
            if (pm.low.empty()) continue;
            const std::string& w0 = pm.low[0];
            const std::string& cleanText = pm.clean;
            const std::string dlPath = deadlinesPath(dataDir, chatId);

            // --- Учасники цього чату (потрібні, щоб показувати імена в рейтингу олівців) ---
            const std::string membersPath = dataPath(dataDir, "members_" + std::to_string(chatId) + ".txt");
            Member sender;
            const bool hasSender = parseUserAt(chunk, msgPos, sender);
            if (hasSender) {
                touchMember(membersPath, sender);
                // Якщо адмін заздалегідь міняв олівець цій людині — застосовуємо зараз
                if (applyPencilPending(pencilPendingPath(dataDir, chatId),
                                       dataPath(dataDir, "pencils_" + std::to_string(chatId) + ".txt"), sender))
                    refreshPencilTopFile(dataDir, chatId,
                                         dataPath(dataDir, "pencils_" + std::to_string(chatId) + ".txt"), membersPath);
            }

            // --- Режим тиші (лише адміни) ---
            //   тиша 2 год | тиша 30 хв | тиша 1 день | тиша (без часу = 1 год) — бот мовчить, лишається лише завантаження відео
            //   тиша стоп — зняти | тиша статус — скільки лишилось
            // Для не-адмінів «тиша» — звичайне слово в розмові: ігноруємо без відповіді.
            if (w0 == "тиша" && hasSender && hasCmdAccess("тиша", sender.username)) {
                const std::string a = pm.low.size() > 1 ? pm.low[1] : "";
                const time_t nowT = time(nullptr);
                if (a == "стоп" || a == "вимкнути" || a == "вимкни" || a == "скасувати" || a == "кінець" ||
                    a == "відміна" || a == "off" || a == "stop") {
                    const bool was = isSilenced(dataDir, chatId);
                    setSilence(dataDir, chatId, 0);
                    sendMessage(token, chatId, was ? "🔔 Тишу знято — знову на зв'язку!" : "ℹ️ Тиші й так не було.");
                } else if (a == "статус" || a == "скільки") {
                    const time_t until = silenceUntil(dataDir, chatId);
                    if (until > nowT)
                        sendMessage(token, chatId, "🤫 Тиша ще " + formatMinutes((long long)(until - nowT + 59) / 60) +
                                                   " (до " + timeLabel(until) + ").");
                    else
                        sendMessage(token, chatId, "🔔 Тиша не ввімкнена.");
                } else {
                    long long mins = 0;
                    if (!parseSilenceMinutes(pm.low, 1, mins)) {
                        sendMessage(token, chatId,
                            "✍️ Формат (лише для адміністраторів):\n"
                            "тиша 2 год — мовчати 2 години\n"
                            "тиша 30 хв | тиша 1 день — інший час (максимум 7 днів; без часу = 1 год)\n"
                            "тиша стоп — зняти тишу\n"
                            "тиша статус — скільки ще лишилось");
                    } else {
                        const time_t until = nowT + (time_t)mins * 60;
                        if (!setSilence(dataDir, chatId, until))
                            sendMessage(token, chatId, "❌ Не вдалося зберегти: немає доступу до сховища (перевір DATA_DIR / том).");
                        else
                            sendMessage(token, chatId, "🤫 Тиша на " + formatMinutes(mins) + " (до " + timeLabel(until) +
                                                       "). Відповідаю лише на посилання TikTok" +
                                                       (SILENCE_ALLOW_INSTAGRAM ? "/Instagram" : "") +
                                                       ".\nЗняти: тиша стоп");
                    }
                }
                continue;
            }
            if (isSilenced(dataDir, chatId)) continue;   // у тиші бот не реагує на команди

            // --- Чекаємо текст дедлайну після «увести дедлайн» без тексту ---
            if (hasSender) {
                std::map<ChatMsg, time_t>::iterator aw = dlAwaiting().find(ChatMsg(chatId, sender.id));
                if (aw != dlAwaiting().end()) {
                    const bool fresh = (time(nullptr) - aw->second) < 600;
                    dlAwaiting().erase(aw);
                    if (fresh && msgText[0] != '/') {
                        std::string body;
                        for (size_t i = 0; i < pm.orig.size(); ++i) { if (!body.empty()) body += ' '; body += pm.orig[i]; }
                        if (!body.empty()) {
                            addDeadlineOrPick(token, dataDir, chatId, sender.id, body);
                            continue;
                        }
                    }
                }
            }

            // --- Чекаємо назву мови після кнопки «Інша мова» ---
            if (hasSender) {
                std::map<ChatMsg, ChatMsg>::iterator tw = trWaiting().find(ChatMsg(chatId, sender.id));
                if (tw != trWaiting().end()) {
                    std::map<ChatMsg, TrPick>::iterator tp = trPicks().find(tw->second);
                    if (tp == trPicks().end() || time(nullptr) - tp->second.waitSince > 600) {
                        trWaiting().erase(tw);
                    } else if (msgText[0] != '/') {
                        const ChatMsg menuKey = tw->second;
                        const std::string typed = toLowerUa(trim(msgText));
                        const std::string emptyKb2 = kbJson(std::vector<BtnRow>());
                        std::string code;
                        if (typed == "скасувати" || typed == "відміна" || typed == "cancel" || typed == "назад") {
                            trWaiting().erase(tw);
                            tgEditKb(token, menuKey.first, menuKey.second, trMenuText(tp->second.text), trMainKb());
                        } else if (findLang(typed, code)) {
                            const std::string srcText = tp->second.text;
                            trWaiting().erase(tw);
                            trPicks().erase(tp);
                            tgEditKb(token, menuKey.first, menuKey.second, "⏳ Перекладаю...", emptyKb2);
                            std::string out = translateTo(srcText, code);
                            if (out.size() > 3800) out = graphCut(out, 3800);
                            tgEditKb(token, menuKey.first, menuKey.second, out, emptyKb2);
                        } else {
                            sendMessage(token, chatId, "🤷 Не знаю такої мови. Спробуй інакше (наприклад: німецька, Spanish, ja) "
                                                       "або натисни «Назад» у меню.");
                        }
                        continue;
                    }
                }
            }

            const bool isAddVerb = (w0 == "увести" || w0 == "ввести" || w0 == "уввести" || w0 == "додати" ||
                                    w0 == "додай" || w0 == "запиши" || w0 == "записати" || w0 == "внести" ||
                                    w0 == "створити" || w0 == "створи" || w0 == "створить");
            const bool isDelVerb = (w0 == "видалити" || w0 == "видали" || w0 == "видалить" || w0 == "стерти" ||
                                    w0 == "скасувати" || w0 == "скасуй" || w0 == "скасуйте");
            const bool secondIsDeadline = pm.low.size() > 1 && startsWith(pm.low[1], "дедл");

            // --- Олівець ---
            // Також приймаємо англійські команди з меню Telegram: /pencil, /pencils_top
            const bool isPencilRoll = (w0 == "олівець") || (w0 == "pencil") ||
                (w0 == "збільшити" && pm.low.size() > 1 && startsWith(pm.low[1], "олів"));
            const bool isPencilTop = (w0 == "олівці") || (w0 == "pencils_top") ||
                ((w0 == "рейтинг" || w0 == "топ") && pm.low.size() > 1 && startsWith(pm.low[1], "олів"));
            const std::string pencilPath = dataPath(dataDir, "pencils_" + std::to_string(chatId) + ".txt");

            // Додаткові спроби олівця (видає лише власник): «дати спроби @нік 3», «дати 3 спроби @нік»,
            // «забрати спроби @нік 2»
            size_t triesKw = 0;   // де стоїть слово «спроби»: 1 або 2
            if (pm.low.size() > 1 && startsWith(pm.low[1], "спроб")) triesKw = 1;
            else if (pm.low.size() > 2 && allDigits(pm.low[1]) && startsWith(pm.low[2], "спроб")) triesKw = 2;
            const bool triesGive = (w0 == "дати" || w0 == "видати" || w0 == "надати" || w0 == "додати" || w0 == "додай");
            const bool triesTake = (w0 == "забрати" || w0 == "відняти" || w0 == "відніми" || w0 == "зняти");
            const bool isTriesCmd = triesKw != 0 && (triesGive || triesTake);

            // --- Власник міг закрити людині доступ до відкритої команди («забрати доступ погода @нік») ---
            {
                std::string gateKey;
                if (isPencilRoll) gateKey = "збільшити";
                else if (isPencilTop) gateKey = "рейтинг";
                else if ((isAddVerb || isDelVerb) && secondIsDeadline) gateKey = "дедлайн";
                else if (w0 == "добрий" && pm.low.size() > 1 && pm.low[1] == "ранок") gateKey = "ранок";
                else if (w0 == "моя" && pm.low.size() > 1 && startsWith(pm.low[1], "стат")) gateKey = "статистика";
                else if (w0 == "відключення" || w0 == "вимкнення" || w0 == "графіки") gateKey = "графік";
                else if (w0 == "переклади" || w0 == "перекласти") gateKey = "переклад";
                else if (w0 == "допомога") gateKey = "допомога";
                else if (w0 == "дистанционка") gateKey = "дистанційка";
                else gateKey = cmdKeyFromWord(w0);
                const CmdDef* gd = gateKey.empty() ? nullptr : cmdDef(gateKey);
                if (gd && gd->level == 0 && !hasCmdAccess(gateKey, hasSender ? sender.username : std::string())) {
                    sendMessage(token, chatId, std::string("⛔ Власник (") + OWNER_DISPLAY + ") закрив тобі доступ до цієї команди.");
                    continue;
                }
            }
            if (hasSender && handlePromoMessage(token, dataDir, chatId, pm, sender,
                    dataPath(dataDir, "pencils_" + std::to_string(chatId) + ".txt"), membersPath))
                continue;
            if (isPencilRoll) {
                if (!hasSender) {
                    sendMessage(token, chatId, "⚠️ Не можу визначити, хто ти.");
                } else {
                    std::string pn = sender.name.empty() ? sender.username : sender.name;
                    std::string pencilReply = rollPencil(pencilPath, sender.id, pn);
                    refreshPencilTopFile(dataDir, chatId, pencilPath, membersPath); // оновлюємо файл рейтингу
                    sendMessage(token, chatId, pencilReply);
                }
            }
            else if (isPencilTop) {
                sendMessage(token, chatId, readPencilTop(dataDir, chatId, pencilPath, membersPath));
            }
            else if ((w0 == "змінити" || w0 == "встановити" || w0 == "задати" ||
                      w0 == "додати" || w0 == "додай" || w0 == "відняти" || w0 == "відніми" || w0 == "забрати") &&
                     pm.low.size() > 1 && startsWith(pm.low[1], "олів")) {
                // Тільки адмін:
                //   змінити олівець @нік 25   — встановити точний розмір
                //   додати олівець @нік 10    — додати см до поточного
                //   відняти олівець @нік 5    — забрати см від поточного
                if (!hasSender || !hasCmdAccess("олівець", sender.username)) {
                    sendMessage(token, chatId, "⛔ Ця команда лише для адміністратора.");
                } else {
                    const bool isAdd = (w0 == "додати" || w0 == "додай");
                    const bool isSub = (w0 == "відняти" || w0 == "відніми" || w0 == "забрати");
                    std::vector<Member> members = loadMembers(membersPath);
                    const Member* f = (pm.low.size() > 2) ? findMember(members, pm.low[2]) : nullptr;
                    bool numOk = pm.low.size() > 3 && !pm.low[3].empty() && pm.low[3].size() <= 7;
                    for (size_t i = 0; numOk && i < pm.low[3].size(); ++i)
                        if (!std::isdigit((unsigned char)pm.low[3][i])) numOk = false;
                    long cm = numOk ? std::strtol(pm.low[3].c_str(), nullptr, 10) : -1;
                    // Чи схоже третє слово на нік Telegram (латиниця, цифри, _), а не на ім'я
                    bool looksLikeNick = pm.low.size() > 2 && pm.low[2].size() >= 3 && pm.low[2].size() <= 32;
                    for (size_t i = 0; looksLikeNick && i < pm.low[2].size(); ++i) {
                        const char c = pm.low[2][i];
                        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) looksLikeNick = false;
                    }
                    if (!f && numOk && cm <= 1000000 && looksLikeNick) {
                        // Людину бот ще не бачив — запам'ятовуємо зміну, застосується коли вона вперше напише
                        const char op = isAdd ? 'a' : (isSub ? 'm' : 's');
                        if (!addPencilPending(pencilPendingPath(dataDir, chatId), pm.low[2], op, cm)) {
                            sendMessage(token, chatId, "❌ Не вдалося зберегти: немає доступу до сховища (перевір DATA_DIR / том).");
                        } else {
                            sendMessage(token, chatId, std::string("🕓 @") + pm.low[2] + " ще не писав(ла) у цьому чаті. Зміну запам'ятав (" +
                                                       (isAdd ? "додати " : (isSub ? "відняти " : "встановити ")) +
                                                       std::to_string(cm) + " см), вона застосується, щойно ця людина щось напише тут.");
                        }
                    } else if (!f || !numOk || cm > 1000000) {
                        sendMessage(token, chatId,
                            "✍️ Формати (лише для адміна):\n"
                            "змінити олівець @нік 25 — встановити точний розмір\n"
                            "додати олівець @нік 10 — додати см\n"
                            "відняти олівець @нік 5 — забрати см\n"
                            "(розмір у см, від 0 до 1000000; якщо людина ще не писала в чаті, зміна застосується, коли напише)");
                    } else if (isAdd || isSub) {
                        long long res = 0;
                        if (!adjustPencil(pencilPath, f->id, isAdd ? (long long)cm : -(long long)cm, res)) {
                            sendMessage(token, chatId, "❌ Не вдалося зберегти: немає доступу до сховища (перевір DATA_DIR / том).");
                        } else {
                            refreshPencilTopFile(dataDir, chatId, pencilPath, membersPath);
                            sendMessage(token, chatId, std::string("✏️ Адмін ") + (isAdd ? "додав " : "забрав ") +
                                                       std::to_string(cm) + " см " + (isAdd ? "до" : "від") +
                                                       " олівця " + nameOf(members, f->id) +
                                                       ". Тепер: " + std::to_string(res) + " см");
                        }
                    } else if (!setPencil(pencilPath, f->id, (int)cm)) {
                        sendMessage(token, chatId, "❌ Не вдалося зберегти: немає доступу до сховища (перевір DATA_DIR / том).");
                    } else {
                        refreshPencilTopFile(dataDir, chatId, pencilPath, membersPath);
                        sendMessage(token, chatId, "✏️ Адмін встановив олівець " + nameOf(members, f->id) +
                                                   ": " + std::to_string(cm) + " см");
                    }
                }
            }
            else if (isTriesCmd) {
                // Лише власник бота:
                //   дати спроби @нік [N]     — додати N (за замовчуванням 1) додаткових спроб крутнути олівець
                //   дати спроби собі [N]     — те саме собі
                //   забрати спроби @нік [N]  — забрати спроби
                if (!hasSender || !hasCmdAccess("спроби", sender.username)) {
                    sendMessage(token, chatId, std::string("⛔ Видавати спроби олівця може лише власник бота (") + OWNER_DISPLAY + ").");
                } else {
                    std::string target;
                    long long n = 1;
                    bool nOk = true;
                    for (size_t i = 1; i < pm.low.size(); ++i) {
                        if (i == triesKw) continue;
                        if (allDigits(pm.low[i])) {
                            if (pm.low[i].size() > 6) nOk = false;
                            else n = std::strtoll(pm.low[i].c_str(), nullptr, 10);
                        } else if (target.empty()) {
                            target = pm.low[i];
                        }
                    }
                    std::vector<Member> members = loadMembers(membersPath);
                    Member selfM = sender;
                    const Member* f = nullptr;
                    if (target == "мені" || target == "собі") f = &selfM;
                    else if (!target.empty()) f = findMember(members, target);
                    bool looksLikeNick = target.size() >= 3 && target.size() <= 32;
                    for (size_t i = 0; looksLikeNick && i < target.size(); ++i) {
                        const char c = target[i];
                        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) looksLikeNick = false;
                    }
                    const std::string usage =
                        "✍️ Формати (лише для власника):\n"
                        "дати спроби @нік 3 — видати 3 додаткові спроби олівця (без числа — 1)\n"
                        "дати спроби собі 5 — собі\n"
                        "забрати спроби @нік 2 — забрати спроби\n"
                        "(додаткові спроби витрачаються, коли безкоштовна спроба на сьогодні вже використана)";
                    if (target.empty() || !nOk || n < 1 || n > 100000) {
                        sendMessage(token, chatId, usage);
                    } else if (triesGive && !f && looksLikeNick) {
                        // Людину бот ще не бачив — застосуємо, коли вона вперше напише в чаті
                        if (!addPencilPending(pencilPendingPath(dataDir, chatId), target, 't', n))
                            sendMessage(token, chatId, "❌ Не вдалося зберегти: немає доступу до сховища (перевір DATA_DIR / том).");
                        else
                            sendMessage(token, chatId, "🕓 @" + target + " ще не писав(ла) у цьому чаті. Запам'ятав: +" +
                                                       std::to_string(n) + " додаткових спроб — видам, щойно ця людина щось напише тут.");
                    } else if (!f) {
                        sendMessage(token, chatId, triesGive ? usage
                                                             : "🤷 Не знаю такого учасника в цьому чаті — не можу забрати спроби.");
                    } else {
                        long long total = 0;
                        if (!addPencilTries(pencilPath, f->id, triesGive ? n : -n, total)) {
                            sendMessage(token, chatId, "❌ Не вдалося зберегти: немає доступу до сховища (перевір DATA_DIR / том).");
                        } else {
                            refreshPencilTopFile(dataDir, chatId, pencilPath, membersPath);
                            sendMessage(token, chatId, std::string("🎟 Власник ") + (triesGive ? "видав " : "забрав у ") +
                                                       nameOf(members, f->id) + (triesGive ? " додаткових спроб олівця: +" : " спроб олівця: -") +
                                                       std::to_string(n) + "\nТепер додаткових спроб: " + std::to_string(total) +
                                                       (triesGive ? "\nНапиши «Збільшити олівець»!" : ""));
                        }
                    }
                }
            }
            else if ((w0 == "заборонити" || w0 == "дозволити") && pm.low.size() > 1 && cmdKeyFromWord(pm.low[1]) == "пп") {
                // Лише власник:  заборонити пп @нік — людина більше не може писати боту в особисті
                //                дозволити пп @нік  — повернути
                if (!hasSender || !isOwnerUsername(sender.username)) {
                    sendMessage(token, chatId, std::string("⛔ Це може лише власник бота (") + OWNER_DISPLAY + ").");
                } else if (pm.low.size() <= 2) {
                    sendMessage(token, chatId, "✍️ Формат:\nзаборонити пп @нік — заборонити писати боту в особисті\nдозволити пп @нік — дозволити знову");
                } else {
                    std::vector<Member> members = loadMembers(membersPath);
                    const Member* f = findMember(members, pm.low[2]);
                    std::string nick = f ? toLowerUa(f->username) : pm.low[2];
                    bool nickOk = !nick.empty() && nick.size() <= 32;
                    for (size_t i = 0; nickOk && i < nick.size(); ++i) {
                        const char c = nick[i];
                        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) nickOk = false;
                    }
                    if (!nickOk) {
                        sendMessage(token, chatId, "⚠️ Вкажи юзернейм, напр.: заборонити пп @username");
                    } else if (nick == OWNER_USERNAME) {
                        sendMessage(token, chatId, std::string("👑 ") + OWNER_DISPLAY + " — власник, йому заборонити не можна.");
                    } else {
                        const std::string dk = "!пп|" + nick;
                        if (w0 == "заборонити") cmdAccessSet().insert(dk); else cmdAccessSet().erase(dk);
                        const bool ok = saveCmdAccess();
                        sendMessage(token, chatId,
                            std::string(w0 == "заборонити" ? "🔒 @" + nick + " більше не може писати боту в пп."
                                                           : "🔓 @" + nick + " знову може писати боту в пп.") +
                            (ok ? "" : "\n⚠️ Не вдалося зберегти у файл (перевір DATA_DIR / том) — після рестарту зміна зникне."));
                    }
                }
            }
            else if (w0 == "посилання" && pm.low.size() == 1) {
                sendMessage(token, chatId, linksText(loadLinks(dataDir)));
            }
            else if (isAddVerb && pm.low.size() > 1 && startsWith(pm.low[1], "посил")) {
                // додати посилання <опис> <https://...>  — лише власник (або кому він дав доступ «лінки»)
                if (!hasSender || !hasCmdAccess("лінки", sender.username)) {
                    sendMessage(token, chatId, std::string("⛔ Додавати й видаляти посилання може лише власник бота (") + OWNER_DISPLAY + ").");
                } else {
                    std::vector<std::string> raw;
                    { std::string cur;
                      for (size_t i = 0; i <= msgText.size(); ++i) {
                          if (i == msgText.size() || std::isspace((unsigned char)msgText[i])) { if (!cur.empty()) { raw.push_back(cur); cur.clear(); } }
                          else cur += msgText[i];
                      } }
                    std::string url, desc;
                    for (size_t i = 2; i < raw.size(); ++i) {
                        const std::string lw = toLowerUa(raw[i]);
                        if (url.empty() && (startsWith(lw, "http://") || startsWith(lw, "https://") || startsWith(lw, "www."))) {
                            url = raw[i];
                            if (startsWith(lw, "www.")) url = "https://" + url;
                        } else {
                            desc += (desc.empty() ? "" : " ") + raw[i];
                        }
                    }
                    if (url.empty()) {
                        sendMessage(token, chatId, "✍️ Формат:\nдодати посилання Опис https://посилання\n\nВидалити: видалити посилання 1");
                    } else {
                        if (desc.empty()) desc = url;
                        if (desc.size() > 200) desc = utf8Cut(desc, 200);
                        LinkList v = loadLinks(dataDir);
                        if (v.size() >= 50) {
                            sendMessage(token, chatId, "⚠️ Уже 50 посилань — видали зайві: видалити посилання 1");
                        } else {
                            v.push_back(std::make_pair(desc, url));
                            sendMessage(token, chatId, saveLinks(dataDir, v)
                                ? "✅ Додано посилання №" + std::to_string(v.size()) + ": " + desc
                                : "❌ Не вдалося зберегти (перевір DATA_DIR / том).");
                        }
                    }
                }
            }
            else if (isDelVerb && pm.low.size() > 1 && startsWith(pm.low[1], "посил")) {
                // видалити посилання 1 [3 ...]
                if (!hasSender || !hasCmdAccess("лінки", sender.username)) {
                    sendMessage(token, chatId, std::string("⛔ Додавати й видаляти посилання може лише власник бота (") + OWNER_DISPLAY + ").");
                } else {
                    std::set<size_t> del;
                    for (size_t i = 2; i < pm.low.size(); ++i)
                        if (allDigits(pm.low[i]) && pm.low[i].size() <= 4) del.insert((size_t)std::strtoul(pm.low[i].c_str(), nullptr, 10));
                    LinkList v = loadLinks(dataDir);
                    std::string done, bad;
                    for (std::set<size_t>::reverse_iterator it = del.rbegin(); it != del.rend(); ++it) {
                        if (*it >= 1 && *it <= v.size()) { v.erase(v.begin() + (*it - 1)); done = std::to_string(*it) + (done.empty() ? "" : ", ") + done; }
                        else bad += (bad.empty() ? "" : ", ") + std::to_string(*it);
                    }
                    if (del.empty()) {
                        sendMessage(token, chatId, "✍️ Формат: видалити посилання 1 (або кілька: видалити посилання 1 3)\n\n" + linksText(v));
                    } else if (done.empty()) {
                        sendMessage(token, chatId, "⚠️ Немає посилання з таким номером: " + bad + "\n\n" + linksText(v));
                    } else {
                        const bool ok = saveLinks(dataDir, v);
                        sendMessage(token, chatId, std::string(ok ? "🗑 Видалено №" + done + (bad.empty() ? "" : " (немає: " + bad + ")")
                                                                : "⚠️ Видалено, але не вдалося зберегти у файл — після рестарту повернеться.") +
                                                   "\n\n" + linksText(v));
                    }
                }
            }
            else if ((w0 == "користувачі" || w0 == "users") && pm.low.size() == 1) {
                // Лише власник: хто що має
                if (!hasSender || !isOwnerUsername(sender.username)) {
                    sendMessage(token, chatId, std::string("⛔ Ця команда лише для власника бота (") + OWNER_DISPLAY + ").");
                } else {
                    std::string out = std::string("👑 Власник: ") + OWNER_DISPLAY + "\n";
                    out += "\n🛡 Адміни:\n";
                    for (std::set<std::string>::iterator it = adminSet().begin(); it != adminSet().end(); ++it)
                        if (*it != OWNER_USERNAME) out += "• @" + *it + "\n";
                    out += "\n🔑 Мають доступ до бота (усі разом, без повторів):\n";
                    { std::set<std::string> acc;
                      const size_t cnt = sizeof(ALLOWED_USERNAMES) / sizeof(ALLOWED_USERNAMES[0]);
                      for (size_t i = 0; i < cnt; ++i) acc.insert(toLowerUa(ALLOWED_USERNAMES[i]));
                      for (std::set<std::string>::iterator it = extraAllowedSet().begin(); it != extraAllowedSet().end(); ++it) acc.insert(*it);
                      for (std::set<std::string>::iterator it = acc.begin(); it != acc.end(); ++it)
                          if (!isAdminUsername(*it)) out += "• @" + *it + "\n";
                      if (acc.empty()) out += "—\n"; }
                    std::map<std::string, std::string> per;   // нік -> перелік змін
                    for (std::set<std::string>::iterator it = cmdAccessSet().begin(); it != cmdAccessSet().end(); ++it) {
                        const bool deny = !it->empty() && (*it)[0] == '!';
                        const std::string e = deny ? it->substr(1) : *it;
                        const size_t bar = e.find('|');
                        if (bar == std::string::npos) continue;
                        std::string& r = per[e.substr(bar + 1)];
                        r += std::string(r.empty() ? "" : ", ") + (deny ? "🚫" : "✅") + e.substr(0, bar);
                    }
                    out += "\n🎛 Окремі права на команди (✅ дано, 🚫 закрито):\n";
                    if (per.empty()) out += "—\n";
                    for (std::map<std::string, std::string>::iterator it = per.begin(); it != per.end(); ++it)
                        out += "• @" + it->first + ": " + it->second + "\n";
                    IgnoreMap ign = loadIgnoredMap(dataDir);
                    out += "\n🙈 В ігнорі:\n";
                    if (ign.empty()) out += "—\n";
                    for (IgnoreMap::iterator it = ign.begin(); it != ign.end(); ++it)
                        out += "• " + it->first + " — " + ignoreLeftLabel(it->second) + "\n";
                    if (out.size() > 3800) out = utf8Cut(out, 3800);
                    sendMessage(token, chatId, out);
                }
            }
            else if ((w0 == "власник" || w0 == "owner") && pm.low.size() == 1) {
                sendMessage(token, chatId, std::string("👑 Власник цього бота — ") + OWNER_DISPLAY +
                                           ".\nВін головніший за всіх адмінів: лише він призначає/знімає адмінів, "
                                           "дає доступ і може заігнорити будь-кого.");
            }
            else if (((w0 == "дати" || w0 == "видати" || w0 == "надати" || w0 == "додати" || w0 == "додай" ||
                       w0 == "забрати" || w0 == "зняти" || w0 == "видалити" || w0 == "прибрати") &&
                      pm.low.size() > 1 && startsWith(pm.low[1], "доступ")) ||
                     (w0 == "доступ" && hasSender && isOwnerUsername(sender.username))) {
                // Лише власник бота (@OstapUuU) — білий список, хто взагалі може користуватися ботом:
                //   дати доступ @нік  | додати доступ @нік   — додати людину за юзернеймом
                //   забрати доступ @нік | зняти доступ @нік  — прибрати
                //   доступ                                    — показати список
                if (!hasSender || !isOwnerUsername(sender.username)) {
                    sendMessage(token, chatId, std::string("⛔ Давати доступ може лише власник бота (") + OWNER_DISPLAY + ").");
                } else if (pm.low.size() > 2 && !cmdKeyFromWord(pm.low[2]).empty()) {
                    // дати доступ ігнор @нік | забрати доступ чат @нік
                    const std::string key = cmdKeyFromWord(pm.low[2]);
                    const CmdDef* def = cmdDef(key);
                    const bool grant = (w0 == "дати" || w0 == "видати" || w0 == "надати" || w0 == "додати" || w0 == "додай");
                    if (pm.low.size() <= 3) {
                        sendMessage(token, chatId, "✍️ Формат:\nдати доступ " + key + " @нік\nзабрати доступ " + key + " @нік");
                    } else {
                        std::vector<Member> members = loadMembers(membersPath);
                        const Member* f = findMember(members, pm.low[3]);
                        std::string nick = f ? toLowerUa(f->username) : pm.low[3];
                        bool nickOk = !nick.empty() && nick.size() <= 32;
                        for (size_t i = 0; nickOk && i < nick.size(); ++i) {
                            const char c = nick[i];
                            if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) nickOk = false;
                        }
                        if (!nickOk) {
                            sendMessage(token, chatId, "⚠️ Вкажи юзернейм, напр.: дати доступ " + key + " @username");
                        } else if (nick == OWNER_USERNAME) {
                            sendMessage(token, chatId, std::string("👑 ") + OWNER_DISPLAY + " — власник, у нього доступ до всього завжди.");
                        } else {
                            const std::string gk = key + "|" + nick, dk = "!" + key + "|" + nick;
                            const std::string title = def ? def->title : key.c_str();
                            if (grant) {
                                cmdAccessSet().erase(dk);
                                cmdAccessSet().insert(gk);
                                if (!isAdminUsername(nick)) { extraAllowedSet().insert(nick); saveExtraAllowed(); }   // щоб бот його слухав
                            } else {
                                cmdAccessSet().erase(gk);
                                if (def && (def->level == 0 || (def->level == 1 && isAdminUsername(nick)))) cmdAccessSet().insert(dk);
                            }
                            const bool ok = saveCmdAccess();
                            sendMessage(token, chatId,
                                std::string(grant ? "✅ @" + nick + " тепер може: " + title
                                                  : "🗑 У @" + nick + " забрано доступ: " + title) +
                                (ok ? "" : "\n⚠️ Не вдалося зберегти у файл (перевір DATA_DIR / том) — після рестарту зміна зникне."));
                        }
                    }
                } else if (w0 == "доступ" || pm.low.size() <= 2) {
                    std::string cmdList;
                    for (std::set<std::string>::iterator it = cmdAccessSet().begin(); it != cmdAccessSet().end(); ++it) {
                        const bool deny = !it->empty() && (*it)[0] == '!';
                        cmdList += std::string(deny ? "\n🚫 " : "\n🎛 ") + (deny ? it->substr(1) : *it);
                    }
                    if (!cmdList.empty()) cmdList = "\n\nДоступ до команд (команда|нік; 🚫 — закрито):" + cmdList;
                    {
                        std::string keys0, keys1, keys2;
                        for (size_t i = 0; i < CMD_DEFS_N; ++i) {
                            std::string& t = CMD_DEFS[i].level == 0 ? keys0 : (CMD_DEFS[i].level == 1 ? keys1 : keys2);
                            t += std::string(t.empty() ? "" : ", ") + CMD_DEFS[i].key;
                        }
                        cmdList += "\n\n🎛 Команди, доступом до яких можна керувати:\nтільки власник: " + keys2 +
                                   "\nадміни: " + keys1 + "\nусі: " + keys0 +
                                   "\n(дати/забрати доступ <команда> @нік; «усі» можна закрити окремим людям)";
                    }
                    std::string list;
                    const size_t cnt = sizeof(ALLOWED_USERNAMES) / sizeof(ALLOWED_USERNAMES[0]);
                    for (size_t i = 0; i < cnt; ++i) list += std::string("• @") + ALLOWED_USERNAMES[i] + " (з коду)\n";
                    for (std::set<std::string>::iterator it = extraAllowedSet().begin(); it != extraAllowedSet().end(); ++it)
                        list += "• @" + *it + "\n";
                    sendMessage(token, chatId,
                        "✍️ Формат (лише для власника):\n"
                        "дати доступ @нік — додати людину до тих, кого слухає бот\n"
                        "забрати доступ @нік — прибрати\n"
                        "дати доступ ігнор @нік — дозволити людині команду (будь-яка команда, список — у «доступ»)\n"
                        "забрати доступ чат @нік — забрати в людини команду\n\n"
                        "🔑 Доступ мають (+ адміни й власник завжди):\n" + (list.empty() ? std::string("—\n") : list) +
                        "\nℹ️ Позначка «з коду» — з масиву ALLOWED_USERNAMES, командою їх не прибрати." + cmdList);
                } else {
                    const bool grant = (w0 == "дати" || w0 == "видати" || w0 == "надати" || w0 == "додати" || w0 == "додай");
                    std::vector<Member> members = loadMembers(membersPath);
                    const Member* f = findMember(members, pm.low[2]);
                    std::string nick = f ? toLowerUa(f->username) : pm.low[2];
                    bool nickOk = !nick.empty() && nick.size() <= 32;
                    for (size_t i = 0; nickOk && i < nick.size(); ++i) {
                        const char c = nick[i];
                        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) nickOk = false;
                    }
                    if (!nickOk) {
                        sendMessage(token, chatId, "⚠️ Вкажи юзернейм у Telegram, напр.: дати доступ @username");
                    } else if (isAdminUsername(nick)) {
                        sendMessage(token, chatId, "ℹ️ @" + nick + " — адмін/власник, доступ у нього й так є.");
                    } else if (grant) {
                        if (extraAllowedSet().count(nick)) {
                            sendMessage(token, chatId, "ℹ️ @" + nick + " уже має доступ.");
                        } else {
                            extraAllowedSet().insert(nick);
                            sendMessage(token, chatId, saveExtraAllowed()
                                ? "✅ @" + nick + " тепер має доступ до бота."
                                : "⚠️ @" + nick + " отримав доступ, але не вдалося зберегти у файл (перевір DATA_DIR / том) — після рестарту зникне.");
                        }
                    } else {
                        if (!extraAllowedSet().count(nick)) {
                            sendMessage(token, chatId, "ℹ️ @" + nick + " не було в доданих командою (якщо він у ALLOWED_USERNAMES в коді — прибери його звідти).");
                        } else {
                            extraAllowedSet().erase(nick);
                            sendMessage(token, chatId, saveExtraAllowed()
                                ? "🗑 @" + nick + " більше не має доступу."
                                : "⚠️ Доступ у @" + nick + " забрано, але не вдалося зберегти у файл — після рестарту повернеться.");
                        }
                    }
                }
            }
            else if (((w0 == "дати" || w0 == "видати" || w0 == "надати" ||
                       w0 == "забрати" || w0 == "зняти" || w0 == "відняти") &&
                      pm.low.size() > 1 && startsWith(pm.low[1], "адмін")) ||
                     (w0 == "адміни" && hasSender && hasCmdAccess("адмінка", sender.username))) {
                // Лише власник бота:
                //   дати адмінку @нік      — зробити адміністратором
                //   забрати адмінку @нік   — забрати права адміністратора
                //   адміни                 — показати список адміністраторів
                if (!hasSender || !hasCmdAccess("адмінка", sender.username)) {
                    sendMessage(token, chatId, std::string("⛔ Керувати адмінами може лише власник бота (") + OWNER_DISPLAY + ").");
                } else if (w0 == "адміни" || pm.low.size() <= 2) {
                    std::string list;
                    for (std::set<std::string>::iterator it = adminSet().begin(); it != adminSet().end(); ++it)
                        list += (*it == OWNER_USERNAME ? std::string("👑 ") + OWNER_DISPLAY + " — ВЛАСНИК\n" : "• @" + *it + "\n");
                    sendMessage(token, chatId,
                        "✍️ Формат (лише для власника):\n"
                        "дати адмінку @нік — призначити адміна\n"
                        "забрати адмінку @нік — забрати права\n\n"
                        "🛡 Зараз адміни:\n" + list);
                } else {
                    const bool grant = (w0 == "дати" || w0 == "видати" || w0 == "надати");
                    std::vector<Member> members = loadMembers(membersPath);
                    const Member* f = findMember(members, pm.low[2]);
                    std::string nick = f ? toLowerUa(f->username) : pm.low[2];
                    bool nickOk = !nick.empty() && nick.size() <= 32;
                    for (size_t i = 0; nickOk && i < nick.size(); ++i) {
                        const char c = nick[i];
                        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) nickOk = false;
                    }
                    if (!nickOk) {
                        sendMessage(token, chatId, "⚠️ Вкажи нік у Telegram, напр.: дати адмінку @username");
                    } else if (nick == OWNER_USERNAME) {
                        sendMessage(token, chatId, grant ? std::string("👑 ") + OWNER_DISPLAY + " — власник, у нього і так усі права."
                                                         : std::string("⛔ У власника (") + OWNER_DISPLAY + ") не можна забрати адмінку.");
                    } else if (grant) {
                        if (adminSet().count(nick)) {
                            sendMessage(token, chatId, "ℹ️ @" + nick + " уже адмін.");
                        } else {
                            adminSet().insert(nick);
                            if (saveAdmins())
                                sendMessage(token, chatId, "✅ @" + nick + " тепер адміністратор.");
                            else
                                sendMessage(token, chatId, "⚠️ @" + nick + " став адміном, але не вдалося зберегти у файл "
                                                           "(перевір DATA_DIR / том) — після рестарту право зникне.");
                        }
                    } else {
                        if (!adminSet().count(nick)) {
                            sendMessage(token, chatId, "ℹ️ @" + nick + " і не був адміном.");
                        } else {
                            adminSet().erase(nick);
                            if (saveAdmins())
                                sendMessage(token, chatId, "🗑 @" + nick + " більше не адміністратор.");
                            else
                                sendMessage(token, chatId, "⚠️ Права в @" + nick + " забрано, але не вдалося зберегти у файл "
                                                           "(перевір DATA_DIR / том) — після рестарту вони повернуться.");
                        }
                    }
                }
            }
            else if (w0 == "ігнор" || w0 == "ігнорувати" || w0 == "бан" || w0 == "забанити" ||
                     w0 == "розбан" || w0 == "розбанити" || w0 == "розігнорувати" ||
                     (w0 == "зняти" && pm.low.size() > 1 && startsWith(pm.low[1], "ігнор"))) {
                // Тільки адмін:  ігнор @нік | бан @нік          — бот перестає реагувати на людину (назавжди)
                //                ігнор @нік 4 год | 30 хв | 1 день — ігнор на час, потім знімається сам
                //                розбан @нік | зняти ігнор @нік — знову слухає
                // Адмінів може заігнорити лише власник (@OstapUuU).
                const bool senderIsOwner = hasSender && isOwnerUsername(sender.username);
                if (!hasSender || !hasCmdAccess("ігнор", sender.username)) {
                    sendMessage(token, chatId, std::string("⛔ Ігнор і розбан доступні лише власнику бота (") + OWNER_DISPLAY +
                                               ") або тим, кому він дав доступ.");
                } else {
                    const bool unban = (w0 == "розбан" || w0 == "розбанити" || w0 == "розігнорувати" || w0 == "зняти");
                    const size_t ti = (w0 == "зняти") ? 2 : 1;
                    if (pm.low.size() <= ti) {
                        IgnoreMap ign = loadIgnoredMap(dataDir);
                        std::string list;
                        for (IgnoreMap::iterator it = ign.begin(); it != ign.end(); ++it)
                            list += "• " + it->first + " — " + ignoreLeftLabel(it->second) + "\n";
                        sendMessage(token, chatId,
                            "✍️ Формат (лише для адміна):\n"
                            "ігнор @нік — ігнорувати людину назавжди\n"
                            "ігнор @нік 4 год — ігнор на 4 години (також: 30 хв, 1 день)\n"
                            "розбан @нік — зняти ігнор\n" +
                            std::string(senderIsOwner ? "👑 Ти власник — можеш ігнорувати й адмінів.\n" : "") + "\n" +
                            (list.empty() ? std::string("Список ігнору порожній.") : "🙈 Зараз ігноруються (id / ніки):\n" + list));
                    } else {
                        long long mins = 0;
                        if (!unban && !parseSilenceMinutes(pm.low, ti + 1, mins, IGNORE_DEFAULT_MINUTES, IGNORE_MAX_MINUTES)) {
                            sendMessage(token, chatId,
                                "⚠️ Не зрозумів час. Приклади: ігнор @нік 4 год | ігнор @нік 30 хв | ігнор @нік 1 день");
                        } else {
                            sendMessage(token, chatId, setIgnored(dataDir, membersPath, pm.low[ti], !unban, mins, senderIsOwner));
                        }
                    }
                }
            }
            else if (w0 == "хелп3" || w0 == "help3" || ((w0 == "хелп" || w0 == "help") && pm.low.size() > 1 && pm.low[1] == "3")) {
                if (!hasSender || !isOwnerUsername(sender.username)) {
                    sendMessage(token, chatId, std::string("⛔ Ця довідка лише для власника бота (") + OWNER_DISPLAY + ").");
                } else {
                    sendMessage(token, chatId,
                        std::string("👑 Команди власника (") + OWNER_DISPLAY + ") — інші їх не мають:\n\n"
                        "🛡 Адміни\n"
                        "• Дати адмінку @нік / Give admin @нік — призначити адміна\n"
                        "• Забрати адмінку @нік / Зняти адміна @нік / Take admin @нік — зняти\n"
                        "• Адміни / Admins — список адмінів\n\n"
                        "🔑 Доступ до бота\n"
                        "• Дати доступ @нік / Give access @нік — додати людину (за юзернеймом), яку слухає бот\n"
                        "• Забрати доступ @нік / Take access @нік — прибрати\n"
                        "• Доступ / Access — список і виданих команд\n\n"
                        "👥 Користувачі / Users — хто адмін, хто має доступ, окремі права, ігнор\n"
                        "🔗 Посилання (додавати/видаляти можеш ти або кому дав доступ «лінки»; дивитися може кожен)\n"
                        "• Додати посилання Опис https://... — додати до списку\n"
                        "• Видалити посилання 1 (або 1 3) — забрати за номером\n"
                        "• Посилання — показати список\n\n"
                        "🔒 Особисті повідомлення боту\n"
                        "• Заборонити пп @нік — людина більше не може писати боту в пп\n"
                        "• Дозволити пп @нік — повернути\n\n"
                        "🎛 Доступ до окремих команд (ігнор, чат, олівець, тиша)\n"
                        "• Дати доступ ігнор @нік — дозволити людині ігнор і розбан\n"
                        "• Дати доступ чат @нік — дозволити пересилання в чат\n"
                        "• Забрати доступ ігнор @нік / Забрати доступ чат @нік — забрати\n\n"
                        "🙈 Тільки у власника за замовчуванням\n"
                        "• Ігнор @нік 4 год (або 30 хв, 1 день; без часу — назавжди) — навіть для адмінів\n"
                        "• Розбан @нік / Зняти ігнор @нік — зняти ігнор\n"
                        "• Чат / Chat — пересилання повідомлень, стікерів і медіа в обраний чат (у пп з ботом); Вимкнути пересилання\n\n"
                        "🎟 Олівець\n"
                        "• Дати спроби @нік 3 / Дати спроби собі 5 — додаткові спроби\n"
                        "• Забрати спроби @нік 2 — забрати спроби\n\n"
                        "🗂 Гра «Фонд»\n"
                        "• Скидання @нік — почати гру людини заново (роль, дні, фінали); «Скидання себе» — свою\n\n"
                        "ℹ️ Власник / Owner — показує, хто власник (доступна всім)");
                }
            }
            else if (w0 == "хелп2" || w0 == "help2" || ((w0 == "хелп" || w0 == "help") && pm.low.size() > 1 && pm.low[1] == "2")) {
                sendMessage(token, chatId,
                    "🛠 Додаткові команди (для адміністраторів):\n\n"
                    "🙈 1. (лише власник бота або кому він дав доступ) Ігнор @нік / Ignore @нік (або Бан / Ban @нік) — бот перестає реагувати на людину в усіх чатах; з часом — Ігнор @нік 4 год (або 30 хв, 1 день): ігнор зніметься сам. Адмінів ігнорує лише власник;\n"
                    "👀 2. Розбан / Unban @нік (або Зняти ігнор / Unignore @нік) — знову слухати людину;\n"
                    "📋 3. Ігнор / Ignore — без ніка показує список тих, кого ігнорують;\n"
                    "📨 4. Чат / Chat — (у приватному чаті з ботом) кнопки вибору чату: усе, що ти напишеш боту, він надішле в обраний чат як звичайне повідомлення;\n"
                    "📨 5. Змінити олівець / Change pencil @нік 25 — встановити точний розмір;\n"
                    "🚫 6. Вимкнути пересилання / Disable relay — зупинити пересилання (також є кнопка в меню «Чат»);\n"
                    "👑 7. Дати адмінку / Give admin @нік, Забрати адмінку / Take admin @нік, Адміни / Admins — керування адмінами (лише власник бота);\n"
                    "🎟 8. Дати спроби / Give tries @нік 3 (або Дати спроби собі 5), Забрати спроби / Take tries @нік 2 — додаткові спроби «Збільшити олівець» понад одну на день (лише власник бота);\n"
"🤫 9. Тиша / Silence 2 год (або 30 хв, 1 день / 2 hours, 30 min, 1 day; без часу — 1 год) — бот мовчить у чаті, працює лише завантаження відео; Тиша стоп — зняти; Тиша статус — скільки лишилось;\n"
                    "🔑 10. Дати доступ / Give access @нік, Забрати доступ / Take access @нік, Доступ / Access — хто може користуватися ботом; Дати доступ ігнор @нік, Забрати доступ погода @нік — доступ до будь-якої окремої команди (лише власник бота);\n"
                    "🎁 Промокоди: Додати промокод КОД 50 (термін обираєш кнопками), Промо — список із кнопкою копіювання, Промо видалити КОД;\n"
                    "👑 11. Власник / Owner — показати, хто власник бота ("
                    + std::string(OWNER_DISPLAY) + ").");
            }
            else if (w0 == "статистика" || w0 == "стата" || w0 == "стат" || w0 == "stats" ||
                     (w0 == "моя" && pm.low.size() > 1 && startsWith(pm.low[1], "стат"))) {
                // статистика            — по всьому чату
                // моя статистика / статистика я — по собі;  статистика @нік — по людині
                long long onlyId = 0;
                bool bad = false;
                std::string who;
                if (w0 == "моя") who = "я";
                else if (pm.low.size() > 1) who = pm.low[1];
                if (who == "чат" || who == "чату" || who == "всі" || who == "всього") who.clear();   // «статистика чату»
                if (!who.empty()) {
                    if (who == "я" || who == "мене" || who == "моя" || who == "мої") {
                        if (hasSender) onlyId = sender.id; else bad = true;
                    } else {
                        const Member* tf = findMember(loadMembers(membersPath), who);
                        if (tf) onlyId = tf->id; else bad = true;
                    }
                }
                if (bad) sendMessage(token, chatId, "🤷 Не знаю такого учасника в цьому чаті. Напиши: статистика @нік");
                else sendMessage(token, chatId, buildStatsText(dataDir, chatId, membersPath, onlyId));
            }
            else if (w0 == "сховище") {
                sendMessage(token, chatId,
                    "💾 Сховище даних:\n"
                    "DATA_DIR: " + (dataDir.empty() ? std::string("не заданий") : dataDir) + "\n"
                    "Запусків бота: " + std::to_string(bootCount) + " (росте після рестарту = дані зберігаються)\n"
                    "Окремий том: " + (dataPersistent ? "так, дані зберігаються між деплоями"
                                                       : "не підтверджено (перезапусти і глянь, чи зросла кількість запусків)") + "\n"
                    "Олівців у цьому чаті: " + std::to_string(loadPencils(pencilPath).size()) + "\n"
                    "Дедлайнів: " + std::to_string(loadDeadlines(dlPath).size()));
            }
            else if (w0 == "відеотест") {
                std::string imperOut = runAndRead("yt-dlp --list-impersonate-targets");
                std::string imperLine = "невідомо";
                {
                    std::string low = toLowerUa(imperOut);
                    size_t cp = low.find("chrome");
                    if (cp != std::string::npos) {
                        size_t ls = low.rfind('\n', cp);
                        size_t le = low.find('\n', cp);
                        imperLine = shortText(trim(imperOut.substr(ls == std::string::npos ? 0 : ls + 1,
                                      (le == std::string::npos ? imperOut.size() : le) - (ls == std::string::npos ? 0 : ls + 1))), 120);
                    } else imperLine = "chrome не знайдено";
                }
                sendMessage(token, chatId,
                    "🛠 Діагностика відео:\n"
                    "yt-dlp: " + shortText(firstLine(runAndRead("yt-dlp --version")), 200) + "\n"
                    "ffmpeg: " + shortText(firstLine(runAndRead("ffmpeg -version")), 200) + "\n"
                    "gallery-dl (фото Instagram): " + shortText(firstLine(runAndRead("gallery-dl --version")), 200) + "\n"
                    "Імперсонація (curl_cffi): " + imperLine + "\n"
                    "IG_COOKIES: " + (igCookies.empty() ? "не заданий" : igCookies) + "\n"
                    "Видаляти оригінал (лише відео): " + (deleteOriginal ? "так" : "ні"));
            }
            else if (isAddVerb && secondIsDeadline) {
                // "увести дедлайн Здати лабу"  -> кнопки вибору дати
                // "увести дедлайн Здати лабу 05.11 18:00" -> зберігається одразу
                std::string body;
                for (size_t i = 2; i < pm.orig.size(); ++i) { if (!body.empty()) body += ' '; body += pm.orig[i]; }
                if (body.empty()) {
                    if (hasSender) {
                        dlAwaiting()[ChatMsg(chatId, sender.id)] = time(nullptr);
                        sendMessage(token, chatId, "✍️ Напиши текст дедлайну наступним повідомленням, напр.: Здати лабу з ООП\nДату й час оберемо кнопками.");
                    } else {
                        sendMessage(token, chatId, "✍️ Напиши так: увести дедлайн <текст>\nНаприклад: увести дедлайн Здати лабу з ООП");
                    }
                } else {
                    addDeadlineOrPick(token, dataDir, chatId, hasSender ? sender.id : 0, body);
                }
            }
            else if (isDelVerb && secondIsDeadline) {
                // "видалити дедлайн 2"  |  "видалити дедлайн 1 3 5"  |  "видалити дедлайн 2-4"
                std::vector<std::string> v = loadDeadlines(dlPath);
                std::set<int> nums;
                for (size_t i = 2; i < pm.low.size(); ++i) parseNumberList(pm.low[i], nums);
                std::vector<int> okNums;
                std::string missing;
                for (std::set<int>::iterator it = nums.begin(); it != nums.end(); ++it) {
                    if (*it >= 1 && (size_t)*it <= v.size()) okNums.push_back(*it);
                    else { if (!missing.empty()) missing += ", "; missing += std::to_string(*it); }
                }
                if (okNums.empty()) {
                    sendMessage(token, chatId, "⚠️ Вкажи номери зі списку, напр.:\nвидалити дедлайн 2\nвидалити дедлайн 1 3 5\nвидалити дедлайн 2-4" +
                                               (missing.empty() ? std::string() : "\n\nТакого номера немає: " + missing));
                } else {
                    std::string gone;
                    for (size_t k = 0; k < okNums.size(); ++k)
                        gone += "• " + std::to_string(okNums[k]) + ". " + v[okNums[k] - 1] + "\n";
                    for (size_t k = okNums.size(); k-- > 0; )      // з кінця, щоб номери не з'їжджали
                        v.erase(v.begin() + (okNums[k] - 1));
                    saveDeadlines(dlPath, v);
                    std::string msg = "🗑 Видалено (" + std::to_string(okNums.size()) + "):\n" + gone;
                    if (!missing.empty()) msg += "\n⚠️ Немає номерів: " + missing + "\n";
                    msg += "\n" + formatDeadlines(v);
                    sendMessage(token, chatId, msg);
                }
            }
            else if (w0 == "скидання" || w0 == "скинути") {
                if (hasSender && isOwnerUsername(sender.username))
                    handleScpReset(token, dataDir, chatId, sender, pm.low);
                else
                    sendMessage(token, chatId, std::string("⛔ Скидати гру може лише власник (") + OWNER_DISPLAY + ").");
            }
            else if (w0 == "фонд" || w0 == "сцп" || w0 == "scp") {
                if (hasSender && hasCmdAccess("фонд", sender.username))
                {
                    const size_t mp = findKey(chunk, "message_id", msgPos);
                    const long long cmdId = mp != std::string::npos ? std::strtoll(chunk.c_str() + mp, nullptr, 10) : 0;
                    handleScpCommand(token, dataDir, chatId, sender, pm.low, cmdId);
                }
            }
            else if (w0 == "старт" || w0 == "start" || w0 == "help" || w0 == "команди" || w0 == "допомога") {
                sendMessage(token, chatId,
                    "🤖 Доступні команди бота «Живчик» (кожну можна писати й англійською):\n\n"
                    "🌤 1. Погода / Weather — прогноз на сьогодні (Івано-Франківськ);\n"
                    "📅 2. Погода завтра / Weather tomorrow — прогноз на завтра;\n"
                    "💻 3. Дистанційка / Distance — посилання на пари (Укр. мова, Дискретна математика, ООП);\n"
                    "📝 4. Увести дедлайн <текст> / Add deadline <text> (або Створити дедлайн / Create deadline) — обери місяць, число й час кнопками (або одразу з датою: 05.11 18:00); бот покаже таймер і нагадає;\n"
                    "📌 5. Дедлайн / Deadline — показати список дедлайнів (1, 2, 3…);\n"
                    "🗑 6. Видалити дедлайн <номери> / Delete deadline <numbers> (або Скасувати дедлайн / Cancel deadline) — напр. видалити дедлайн 1 3 5 або 2-4;\n"
                    "✏️ 7. Збільшити олівець / Increase pencil (або Pencil) — крутнути свій олівець раз на день (від -5 до +10 см, завжди змінюється); власник може видати додаткові спроби;\n"
                    "🏅 8. Олівці / Pencils — рейтинг олівців;\n"
                    "🌅 9. Добрий ранок / Good morning — привітатися з ботом;\n"
                    "🎬 10. Посилання на TikTok/Instagram — бот надішле відео або фото;\n"
                    "📊 11. Статистика / Stats — хто найактивніший, скільки стікерів, гіфок, повідомлень і відео від бота (Статистика @нік або Моя статистика / My stats — по одній людині);\n"
                    "💡 12. Графік / Graph — графік відключень (ЛьвівОбленерго / ПрикарпаттяОбленерго, обираєш кнопками);\n"
                    "🔔 13. Група / Group — (лише в пп з ботом) обери обленерго й групу: бот запам'ятає і сам напише, коли графік зміниться та за 10 хв до відключення; «група стоп» / «group stop» — вимкнути;\n"
                    "🌐 14. Переклад / Translate — зроби reply на повідомлення і напиши «Переклад» або «Translate»: обери мову кнопкою (Ukrainian, English, Polish, French або «Інша мова» — напишеш будь-яку);\n"
                    "ℹ️ 15. Старт / Start / Help — показати цей список команд;\n"
                    "🗂 16. Фонд / SCP — гра: троє дверей, випадкова роль і 10 днів сюжету; «фонд гравці» — список, «фонд зачіпки» — твої докази, «фонд історія» — твої ходи.");
            }
            else if (w0 == "переклад" || w0 == "переклади" || w0 == "перекласти" || w0 == "translate") {
                // reply на повідомлення + «Переклад»; або «переклад <текст>»
                std::string src = repliedText(chunk, msgPos);
                if (trim(src).empty()) {
                    for (size_t i = 1; i < pm.orig.size(); ++i) { if (!src.empty()) src += ' '; src += pm.orig[i]; }
                }
                if (trim(src).empty())
                    sendMessage(token, chatId, "🌐 Зроби reply на повідомлення з текстом і напиши «Переклад» — я запропоную обрати мову.");
                else if (!hasSender)
                    sendMessage(token, chatId, "⚠️ Не можу визначити, хто ти.");
                else
                    startTranslatePicker(token, chatId, sender.id, trim(src));
            }
            else if (w0 == "графік" || w0 == "графіки" || w0 == "відключення" || w0 == "вимкнення" || w0 == "світло") {
                sendGraphMenu(token, chatId);
            }
            else if (w0 == "дедлайн" || w0 == "дедлайни") {
                sendMessage(token, chatId, formatDeadlines(loadDeadlines(dlPath)));
            }
            else if (w0 == "добрий" && pm.low.size() > 1 && pm.low[1] == "ранок") {
                sendMessage(token, chatId, "☀️ " + buildMorningGreeting());
            }
            else if (w0 == "дистанційка" || w0 == "дистанционка" || w0 == "зум" || w0 == "zoom") {
                std::string s = "💻 Дистанційне навчання — посилання на пари:\n\n";
                const size_t cnt = sizeof(DISTANCE_LINKS) / sizeof(DISTANCE_LINKS[0]);
                for (size_t i = 0; i < cnt; ++i)
                    s += std::to_string(i + 1) + ". " + DISTANCE_LINKS[i].title + "\n" + DISTANCE_LINKS[i].url + "\n\n";
                sendMessage(token, chatId, s);
            }
            else if (w0 == "погода" || w0 == "прогноз") {
                bool isTomorrow = (cleanText.find("завтра") != std::string::npos);
                sendMessage(token, chatId, buildWeather(isTomorrow ? 1 : 0));
            }
        }
    }

    return 0;
}
