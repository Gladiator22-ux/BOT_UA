// Бот «Живчик» — Івано-Франківськ, погода на сьогодні/завтра, дистанційка, дедлайни,
// ранкові привітання, олівець, передбачення, заряд, відео та фото з TikTok/Instagram.
// Збірка: C++11 і вище (Code::Blocks: Settings -> Compiler -> "Have g++ follow C++11 ISO standard").
// Потрібен curl у PATH (у Windows 10/11 він вбудований).
//
// У хмарі (Docker / Northflank) налаштування беруться зі змінних середовища:
//   TG_BOT_TOKEN, ALLOWED_CHATS (через кому), DATA_DIR (папка тому), TZ    
//   Для відео: потрібні yt-dlp і ffmpeg у PATH.
//   Для фото з Instagram: потрібен gallery-dl у PATH (pip install gallery-dl).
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
static const char* const ADMIN_USERNAMES[] = { "ostapuuu", "notyourjo4" };
static const int         DELETE_LINK_AFTER_SEC = 10;  // через скільки секунд видаляти повідомлення з посиланням на відео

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
    { "Технології розробки ігрових систем", "https://us05web.zoom.us/j/9843417032?pwd=K0wzL1hGWmNrWlVkTURMb3phb2pNUT09" }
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

// ======================= curl =======================
static std::string execCurl(const std::string& url, int maxTimeSec = 30) {
    std::string tmp = tmpName("curl_");
    std::string cmd = "curl -s --max-time " + std::to_string(maxTimeSec) + " \"" + url + "\" > " + tmp;
    int code = system(cmd.c_str());
    std::string res = (code == 0) ? readTextFile(tmp) : "";
    remove(tmp.c_str());
    return res;
}

static bool sendMessage(const std::string& token, long long chatId, const std::string& text) {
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
    return ok;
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

static bool isAdminUsername(const std::string& username) {
    const std::string u = toLowerUa(username);
    for (size_t i = 0; i < sizeof(ADMIN_USERNAMES) / sizeof(ADMIN_USERNAMES[0]); ++i)
        if (u == ADMIN_USERNAMES[i]) return true;
    return false;
}

static std::string stripPunct(const std::string& w) {
    size_t a = 0, b = w.size();
    while (a < b && (unsigned char)w[a] < 0x80 && std::ispunct((unsigned char)w[a])) ++a;
    while (b > a && (unsigned char)w[b - 1] < 0x80 && std::ispunct((unsigned char)w[b - 1])) --b;
    return w.substr(a, b - a);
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
        if (!p.clean.empty()) p.clean += ' ';
        p.clean += l;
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

// ======================= Автонагадування про дедлайни =======================
// Нагадує за добу, за годину і коли термін минув. Що вже нагадано — пам'ятає у файлі reminded_<chat>.txt
static void checkDeadlineReminders(const std::string& token, const std::string& dataDir, long long chatId) {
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

static const std::vector<std::string>& goodPredictions() {
    static const std::vector<std::string> v = {
        "Сьогодні тобі пощастить там, де ти найменше цього чекаєш.",
        "Зірки кажуть: усе, що ти відкладав, сьогодні піде легко.",
        "На тебе чекає приємна несподіванка. Не пропусти її.",
        "Твоя ідея сьогодні зайде з першого разу.",
        "Хтось сьогодні скаже тобі добре слово. Прийми його без заперечень.",
        "День буде спокійним, а вечір — особливо теплим.",
        "Те, що здавалося складним, виявиться простіше, ніж ти думав.",
        "Сьогодні ти будеш у потрібному місці в потрібний час.",
        "Тебе чекає маленька перемога. Святкуй її по-справжньому.",
        "Удача сьогодні на твоєму боці. Користуйся.",
        "Сьогодні ти зробиш більше, ніж планував, і навіть не втомишся.",
        "Хтось із друзів згадає про тебе саме тоді, коли це найпотрібніше.",
        "Сьогодні тобі хтось приємно допоможе, коли ти цього не очікуватимеш.",
        "Зірки обіцяють: складне завдання розв'яжеться швидше, ніж думалося.",
        "Вдень на тебе чекає гарна новина — слухай уважно.",
        "Сьогодні тобі вдасться домовитися про те, що здавалося неможливим.",
        "Знайдеться вільна хвилинка, щоб зробити щось саме для себе.",
        "Усе, що ти вивчиш сьогодні, надовго залишиться в пам'яті.",
        "Старий знайомий нагадає про себе, і це буде приємно.",
        "На тебе чекає вдала випадковість. Не проґав її.",
        "Сьогодні ти знайдеш відповідь на питання, яке давно турбувало.",
        "Твоя доброта повернеться до тебе несподівано й вчасно.",
        "День принесе легкість там, де був напружений клопіт.",
        "Тобі вдасться завершити справу, яка давно висіла над душею.",
        "Розмова з правильною людиною сьогодні розставить усе по місцях.",
        "Тебе помітять і оцінять. Просто роби свою справу.",
        "Вечір подарує спокій і відчуття добре прожитого дня.",
        "Добра ідея прийде тоді, коли ти найменше на це чекаєш.",
        "Сьогодні твоя інтуїція не підведе. Довіряй їй.",
        "Нова можливість постукає в двері. Відчини їй.",
        "Тебе чекає смачна їжа і гарна компанія.",
        "Сьогодні тобі вдасться все встигнути без поспіху.",
        "Малий успіх сьогодні стане початком великого.",
        "Хтось сьогодні скаже «дякую» саме тобі.",
        "Проблема, яка здавалася великою, сьогодні зменшиться до розумних розмірів.",
        "Тебе чекає приємний сюрприз у найзвичайнішому місці.",
        "Твоя наполегливість сьогодні нарешті принесе помітний результат."
    };
    return v;
}

static const std::vector<std::string>& ironicPredictions() {
    static const std::vector<std::string> v = {
        "Сьогодні ти неодмінно щось зробиш. Можливо, навіть завтра.",
        "Зірки радять: не плануй нічого важливого. Хоча вони й самі нічого не планують.",
        "Тебе чекає складний вибір: полежати ще п'ять хвилин чи ще десять.",
        "Дедлайн ближче, ніж здається, а мотивація далі, ніж хотілося б.",
        "Сьогодні ти будеш неймовірно продуктивним, поки не відкриєш телефон.",
        "Чекай на несподіванку: хтось напише в чат «є хвилинка?» і зникне.",
        "Сьогодні вдалий день, щоб почати нове життя. З понеділка.",
        "Тебе очікує зустріч із чимось неочікуваним. Скоріш за все, зі стіною.",
        "Сьогодні в тебе все під контролем. Ну, майже. Ну, трохи.",
        "Інтернет сьогодні тебе не підведе. Підведе щось інше, але сюрприз.",
        "Сьогодні ти випадково зробиш щось геніальне й нікому не розкажеш.",
        "Прогноз: хмарно, з проясненнями в розкладі та ймовірними опадами з вимог викладачів.",
        "Сьогодні ти точно почнеш усе з чистого аркуша. Після ще однієї кави.",
        "Зірки кажуть: ідея була чудова, шкода, що ти ще не розпочав.",
        "Тебе чекає продуктивний день. За умови, що він почнеться після обіду.",
        "Сьогодні ти будеш настільки зібраним, що шукатимеш ручку, яка в тебе в руці.",
        "Очікується легка паніка ввечері й швидка мобілізація о 23:50.",
        "Ти сьогодні зробиш дві справи: одну неважливу й ще одну неважливу.",
        "Вдалий день, щоб планувати. Реалізація — як вийде.",
        "Нова ідея прийде саме тоді, коли ти вже ляжеш спати.",
        "Тебе чекає щось справді важливе. Після перерви на п'ять хвилин.",
        "Сьогодні ти станеш експертом із теми, яку відкриєш на третій вкладці.",
        "Усе складеться чудово, якщо нічого не піде не так.",
        "Одна нова вкладка в браузері потягне за собою ще вісім. Це доля.",
        "Будильник сьогодні вирішить за тебе, а ти з ним не погодишся.",
        "Хтось пообіцяє «зараз скину» і зробить це наступного тижня.",
        "Сьогодні ти будеш діяти рішуче. Після того, як порадишся з усіма.",
        "Зірки радять лягти спати раніше. Ти, звісно, не послухаєш.",
        "На тебе чекає неочікувана зустріч — із завданням, про яке ти забув.",
        "Сьогодні ти ідеально складеш список справ. Виконувати його будеш потім.",
        "Тебе чекає визнання — від чату, коли ти скинеш мем.",
        "Сьогодні ти знайдеш ідеальні слова, але вже після того, як розмова закінчиться.",
        "Мотивація сьогодні буде. Просто зараз вона у відпустці.",
        "Тобі пощастить, але не в тому, у чому ти розраховував.",
        "День принесе баланс: половину зробиш, половину відкладеш.",
        "Прогноз: ясно, з імовірністю нової відмовки до 90%."
    };
    return v;
}

static const std::vector<std::string>& chargePhrases() {
    static const std::vector<std::string> v = {
        "Ти сильніший, ніж думаєш. Вперед!",
        "Не чекай ідеального моменту — створи його.",
        "Кожен великий результат починається з маленького кроку.",
        "Падати — нормально. Підводитись — обов'язково.",
        "Сьогодні ти ближче до мети, ніж учора.",
        "Не порівнюй себе з іншими. Порівнюй із собою вчорашнім.",
        "Складно? Значить, ти росте.",
        "Роби що можеш, з тим що маєш, там де ти є.",
        "Втома мине, а результат залишиться.",
        "Ти вже пройшов шлях, на який інші досі не наважились.",
        "Невдача — це просто крок, а не вирок.",
        "Дисципліна важливіша за натхнення, але натхнення теж не завадить 😉",
        "Роби сьогодні те, за що завтра скажеш собі «дякую».",
        "Маленький прогрес — теж прогрес. Продовжуй.",
        "Ти молодець. Просто не забувай про це.",
        "Ти не зобов'язаний бути ідеальним — достатньо не зупинятись.",
        "Сьогодні чудовий день, щоб зробити крок, який ти давно відкладав.",
        "Великі справи складаються з маленьких зусиль. Почни з найменшого.",
        "Ти вже впорався з усім, що було до цього дня. Впораєшся і з цим.",
        "Не бійся помилок — бійся не спробувати.",
        "Твій темп — це твій темп. Головне, що ти рухаєшся.",
        "Навіть повільний прогрес лишається прогресом.",
        "Вір у себе так, як у тебе вірять ті, хто тебе любить.",
        "Відпочинок — теж частина шляху. Не картай себе за паузу.",
        "Зроби сьогодні одну річ, яка наблизить тебе до мети.",
        "Складні періоди роблять нас міцнішими.",
        "Ти здатен на більше, ніж показують твої сумніви.",
        "Не чекай мотивації — починай, і вона прийде.",
        "Кожне «ще раз» наближає до «вийшло».",
        "Ти вчишся щодня, навіть коли цього не помічаєш.",
        "Не здавайся за крок до результату.",
        "Дихни глибоко. Усе вирішується по одному завданню за раз.",
        "Твоя наполегливість сьогодні — це подяка від тебе завтрашнього.",
        "Ти не мусиш усе знати. Тобі треба лише продовжувати вчитися.",
        "Найважче — почати. Далі вже легше.",
        "Нехай сумніви говорять, а ти роби.",
        "Не порівнюй свій перший розділ з чужим десятим.",
        "Ти виріс більше, ніж тобі здається.",
        "Маленькі перемоги теж заслуговують на святкування.",
        "Сьогодні ти можеш стати тим, ким пишатимешся завтра.",
        "Не шукай легких шляхів — шукай свій.",
        "Те, що тебе не зупинило, зробило тебе досвідченішим.",
        "Дозволь собі помилятися. Так і народжується майстерність.",
        "Ти вже довів, що вмієш триматися.",
        "Хороший день починається з хорошого рішення. Прийми його зараз.",
        "Плани змінюються, а ти гнучкий. Це твоя сила.",
        "Не вся робота видна, але вона нікуди не зникає.",
        "Спокій і послідовність перемагають поспіх.",
        "Ти маєш право на перерву і на нову спробу.",
        "Часу достатньо, якщо діяти по одному кроку.",
        "Хто йде крок за кроком, той зрештою доходить.",
        "Твоя праця не марна — результат просто ще в дорозі.",
        "Вір процесу, навіть коли він повільний.",
        "Сьогодні можна бути трохи сміливішим, ніж учора.",
        "Втома свідчить, що ти старався. Це гідно поваги.",
        "Почни з того, що найлегше, і розженешся.",
        "Ти справляєшся краще, ніж думаєш.",
        "Не обов'язково бути першим — достатньо не здаватися.",
        "Кожен експерт колись був новачком.",
        "Нехай сьогодні головним буде не результат, а зусилля.",
        "Ти вмієш більше, ніж показуєш. Дай собі шанс це довести.",
        "Правильний момент — той, який ти починаєш використовувати.",
        "Посмішка, вода й один зроблений пункт зі списку — і день уже вдалий.",
        "Ти не один: поруч є ті, хто підтримає. Не соромся просити.",
        "Вперед, Живчику! Сьогодні твій день."
    };
    return v;
}

static std::string buildMorningGreeting() {
    static int lo = -1, lw = -1;
    return pickPhrase(morningOpenings(), lo) + "\n\n" + pickPhrase(morningWishes(), lw);
}

static std::string buildPrediction() {
    static int lg = -1, li = -1;
    std::string s = (randInt(0, 1) == 0) ? pickPhrase(goodPredictions(), lg)
                                          : pickPhrase(ironicPredictions(), li);
    return "🔮 Передбачення на сьогодні:\n\n" + s +
           "\n\n🎲 Щасливе число: " + std::to_string(randInt(1, 99));
}

static std::string buildCharge() {
    static int lc = -1;
    return "⚡️ Заряд:\n\n" + pickPhrase(chargePhrases(), lc) + "\n\nУдачі! 🍀";
}

// ======================= Олівець =======================
static const int  PENCIL_MAX_GAIN     = 10;   // максимум +10 см
static const int  PENCIL_MAX_LOSS     = 5;    // максимум -5 см

struct Pencil {
    long long id; int cm; std::string lastDate;
    Pencil() : id(0), cm(0) {}
};

static std::vector<Pencil> loadPencils(const std::string& path) {
    std::vector<Pencil> v;
    std::ifstream f(path.c_str());
    std::string line;
    while (std::getline(f, line)) {
        line = trim(line);
        if (line.empty()) continue;
        std::vector<std::string> p = splitBar(line, 3);
        if (p.size() < 2) continue;
        Pencil x;
        x.id = std::strtoll(p[0].c_str(), nullptr, 10);
        x.cm = std::atoi(p[1].c_str());
        x.lastDate = p.size() > 2 ? p[2] : "";
        v.push_back(x);
    }
    return v;
}

static bool savePencils(const std::string& path, const std::vector<Pencil>& v) {
    std::ofstream f(path.c_str(), std::ios::trunc);
    if (!f.is_open()) return false;
    for (size_t i = 0; i < v.size(); ++i)
        f << v[i].id << "|" << v[i].cm << "|" << v[i].lastDate << "\n";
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

    if (p.lastDate == today) // змінити розмір можна лише раз на день
        return "✏️ " + name + ", сьогодні ти вже міряв олівець. Зараз він " +
               std::to_string(p.cm) + " см. Приходь завтра!";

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
    if (!savePencils(path, v))
        return "❌ Не вдалося зберегти олівець: немає доступу до сховища (перевір DATA_DIR / том).";

    std::string head;
    if (real > 0)      head = "📈 Олівець " + name + " виріс на +" + std::to_string(real) + " см!";
    else if (real < 0) head = "📉 Олівець " + name + " зменшився на " + std::to_string(-real) + " см...";
    else               head = "😐 Олівець " + name + " не змінився.";
    return "✏️ " + head + "\nТепер він: " + std::to_string(now) + " см";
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

// ---- Олівці для тих, кого бот ще не знає (ніколи не писав у чаті) ----
// Telegram не дає боту знайти людину за ніком, поки вона не з'явилась у чаті. Тому зміну записуємо
// у файл pencil_pending_<чат>.txt (рядок: нік|дія|см, дія: s=встановити, a=додати, m=відняти)
// і застосовуємо автоматично, коли ця людина вперше напише в чаті.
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

// host == domain або є його піддоменом (www.tiktok.com, vm.tiktok.com)
static bool hostIs(const std::string& h, const std::string& d) {
    if (h == d) return true;
    return h.size() > d.size() &&
           h.compare(h.size() - d.size(), d.size(), d) == 0 &&
           h[h.size() - d.size() - 1] == '.';
}

// URL потрапляє в командний рядок, тому пропускаємо лише безпечні символи
static bool safeUrlChars(const std::string& u) {
    static const std::string extra = "-._~:/?=&+@,#";
    for (size_t i = 0; i < u.size(); ++i) {
        unsigned char c = (unsigned char)u[i];
        if (!(std::isalnum(c) || extra.find((char)c) != std::string::npos)) return false;
    }
    return true;
}

// Шукає в тексті перше посилання на відео/фото TikTok / Instagram. source = "TikTok" або "Instagram".
static std::string extractVideoUrl(const std::string& text, std::string& source) {
    std::string cur;
    for (size_t i = 0; i <= text.size(); ++i) {
        if (i == text.size() || std::isspace((unsigned char)text[i])) {
            // прибираємо розділові знаки в кінці: "https://...)." -> "https://..."
            while (!cur.empty() && std::string(".,;:!?)>]}'").find(cur[cur.size() - 1]) != std::string::npos)
                cur.erase(cur.size() - 1);
            while (!cur.empty() && std::string("(<[{'\"").find(cur[0]) != std::string::npos) cur.erase(0, 1);
            if (startsWith(cur, "http://") || startsWith(cur, "https://")) {
                if (cur.size() < 400 && safeUrlChars(cur)) {
                    std::string host = getHost(cur);
                    if (!host.empty()) {
                        if (hostIs(host, "tiktok.com")) { source = "TikTok"; return cur; }
                        if (hostIs(host, "instagram.com") &&
                            (contains(cur, "/reel/") || contains(cur, "/reels/") ||
                             contains(cur, "/p/") || contains(cur, "/tv/"))) {
                            source = "Instagram"; return cur;
                        }
                    }
                }
            }
            cur.clear();
        } else cur += text[i];
    }
    return "";
}

static long long fileSize(const std::string& path) {
    std::ifstream f(path.c_str(), std::ios::binary | std::ios::ate);
    if (!f.is_open()) return -1;
    return (long long)f.tellg();
}

static std::string runAndRead(const std::string& cmd) {
    std::string f = tmpName("run_");
    system((cmd + " > " + f + " 2>&1").c_str());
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

// err — остання рядок помилки від yt-dlp (для діагностики)
static bool downloadVideo(const std::string& url, const std::string& outFile,
                          const std::string& cookies, std::string& err, bool impersonate = false) {
    std::string errFile = tmpName("err_");
    std::string cmd;
#ifndef _WIN32
    cmd = "timeout 180 ";
#endif
    cmd += "yt-dlp --no-playlist --socket-timeout 20 --max-filesize 49M --merge-output-format mp4 "
           "-f \"b[ext=mp4]/b\" -o \"" + outFile + "\" ";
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
    }
    return ok;
}

// Дістає посилання на mp4 з відповіді tikwm: {"code":0,"data":{...,"play":"https://...mp4",...}}
static std::string extractTikwmPlay(const std::string& resp) {
    size_t p = findKey(resp, "play");
    if (p == std::string::npos || p >= resp.size() || resp[p] != '"') return "";
    std::string u = readJsonString(resp, p);
    if (startsWith(u, "/")) u = "https://www.tikwm.com" + u;
    return u;
}

// Запасний варіант для TikTok, коли yt-dlp блокують: безкоштовний сервіс tikwm.com
static bool downloadViaTikwm(const std::string& url, const std::string& outFile, std::string& err) {
    std::string resp = runAndRead("curl -s -G --max-time 30 --data-urlencode \"url=" + url +
                                  "\" \"https://www.tikwm.com/api/\"");
    std::string mp4 = extractTikwmPlay(resp);
    if (mp4.empty()) { err = "tikwm: " + shortText(resp, 150); return false; }
    // адреса йде в командний рядок — перевіряємо
    if (!startsWith(mp4, "https://") || !safeUrlChars(mp4)) { err = "tikwm: підозріле посилання на відео"; return false; }

    std::string cmd = "curl -s -L --max-time 120 --max-filesize 52000000 -o \"" + outFile + "\" \"" + mp4 + "\"";
    system(cmd.c_str());
    long long sz = fileSize(outFile);
    if (sz < 10000)            { err = "tikwm: файл не завантажився"; return false; }
    if (sz > 49LL * 1024 * 1024) { err = "tikwm: відео більше 49 МБ"; return false; }
    return true;
}

static bool sendVideo(const std::string& token, long long chatId, const std::string& file, const std::string& caption) {
    std::string capFile = tmpName("cap_");
    std::string resFile = tmpName("res_");
    writeTextFile(capFile, caption);
    std::string cmd = "curl -s --max-time 180 -X POST \"https://api.telegram.org/bot" + token +
                      "/sendVideo\" -F \"chat_id=" + std::to_string(chatId) +
                      "\" -F \"supports_streaming=true\" -F \"video=@" + file +
                      "\" -F \"caption=<" + capFile + "\" > " + resFile;
    system(cmd.c_str());
    std::string res = readTextFile(resFile);
    remove(capFile.c_str());
    remove(resFile.c_str());
    bool ok = contains(res, "\"ok\":true");
    if (!ok) std::cerr << "⚠️ Не вдалося надіслати відео: " << res << std::endl;
    return ok;
}

// ---------- Фото ----------

// Як safeUrlChars, але дозволяє ще й '%' (у посиланнях на картинки CDN це звично)
static bool safeMediaUrl(const std::string& u) {
    static const std::string extra = "-._~:/?=&+@,#%";
    for (size_t i = 0; i < u.size(); ++i) {
        unsigned char c = (unsigned char)u[i];
        if (!(std::isalnum(c) || extra.find((char)c) != std::string::npos)) return false;
    }
    return !u.empty() && u.size() < 1500;
}

// Дістає масив "images":["https://...","https://..."] з відповіді tikwm (фото-пости TikTok)
static std::vector<std::string> extractTikwmImages(const std::string& resp) {
    std::vector<std::string> v;
    const std::string key = "\"images\":[";
    size_t p = resp.find(key);
    if (p == std::string::npos) return v;
    p += key.size();
    while (p < resp.size() && resp[p] != ']') {
        if (resp[p] == '"') {
            std::string u = readJsonString(resp, p);
            if (startsWith(u, "https://") && safeMediaUrl(u)) v.push_back(u);
            ++p; // повз відкриваючу лапку
            while (p < resp.size() && resp[p] != '"') { if (resp[p] == '\\') ++p; ++p; }
        }
        ++p;
    }
    return v;
}

static bool fetchTikwmImages(const std::string& url, std::vector<std::string>& out, std::string& err) {
    std::string resp = runAndRead("curl -s -G --max-time 30 --data-urlencode \"url=" + url +
                                  "\" \"https://www.tikwm.com/api/\"");
    out = extractTikwmImages(resp);
    if (out.empty()) { err = "tikwm: фото не знайдено (" + shortText(resp, 120) + ")"; return false; }
    return true;
}

// Instagram: потрібен gallery-dl у PATH (pip install gallery-dl). Для фото майже завжди потрібні IG_COOKIES.
static bool fetchInstagramImages(const std::string& url, const std::string& cookies,
                                 std::vector<std::string>& out) {
    std::string cmd = "gallery-dl -g ";
    if (!cookies.empty()) cmd += "--cookies \"" + cookies + "\" ";
    cmd += "\"" + url + "\"";
    std::string res = runAndRead(cmd);

    std::string cur;
    for (size_t i = 0; i <= res.size(); ++i) {
        if (i == res.size() || res[i] == '\n') {
            std::string line = trim(cur);
            cur.clear();
            if (!startsWith(line, "https://") || !safeMediaUrl(line)) continue;
            std::string path = toLowerUa(line.substr(0, line.find('?')));
            bool isImg = false;
            const char* exts[4] = {".jpg", ".jpeg", ".png", ".webp"};
            for (int k = 0; k < 4; ++k) {
                std::string e = exts[k];
                if (path.size() >= e.size() && path.compare(path.size() - e.size(), e.size(), e) == 0) isImg = true;
            }
            if (isImg) out.push_back(line);
        } else cur += res[i];
    }
    return !out.empty();
}

static bool downloadImageTo(const std::string& url, const std::string& file) {
    std::string cmd = "curl -s -L --max-time 60 --max-filesize 10000000 -o \"" + file + "\" \"" + url + "\"";
    system(cmd.c_str());
    return fileSize(file) > 1000;
}

static bool sendPhoto(const std::string& token, long long chatId, const std::string& file, const std::string& caption) {
    std::string capFile = tmpName("cap_");
    std::string resFile = tmpName("res_");
    writeTextFile(capFile, caption);
    std::string cmd = "curl -s --max-time 60 -X POST \"https://api.telegram.org/bot" + token +
                      "/sendPhoto\" -F \"chat_id=" + std::to_string(chatId) +
                      "\" -F \"photo=@" + file + "\" -F \"caption=<" + capFile + "\" > " + resFile;
    system(cmd.c_str());
    std::string res = readTextFile(resFile);
    remove(capFile.c_str());
    remove(resFile.c_str());
    bool ok = contains(res, "\"ok\":true");
    if (!ok) std::cerr << "⚠️ Не вдалося надіслати фото: " << res << std::endl;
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

// Альбом з 2–10 фото одним повідомленням
static bool sendPhotoGroup(const std::string& token, long long chatId,
                           const std::vector<std::string>& files, const std::string& caption) {
    std::string mediaFile = tmpName("media_");
    std::string resFile = tmpName("res_");

    std::string media = "[";
    for (size_t i = 0; i < files.size(); ++i) {
        if (i) media += ",";
        media += "{\"type\":\"photo\",\"media\":\"attach://p" + std::to_string(i) + "\"";
        if (i == 0 && !caption.empty()) media += ",\"caption\":\"" + jsonEscape(caption) + "\"";
        media += "}";
    }
    media += "]";
    writeTextFile(mediaFile, media);

    std::string cmd = "curl -s --max-time 120 -X POST \"https://api.telegram.org/bot" + token +
                      "/sendMediaGroup\" -F \"chat_id=" + std::to_string(chatId) +
                      "\" -F \"media=<" + mediaFile + "\"";
    for (size_t i = 0; i < files.size(); ++i)
        cmd += " -F \"p" + std::to_string(i) + "=@" + files[i] + "\"";
    cmd += " > " + resFile;
    system(cmd.c_str());

    std::string res = readTextFile(resFile);
    remove(mediaFile.c_str());
    remove(resFile.c_str());
    bool ok = contains(res, "\"ok\":true");
    if (!ok) std::cerr << "⚠️ Не вдалося надіслати альбом: " << res << std::endl;
    return ok;
}
// Качає до 10 фото й надсилає: одне — як фото, кілька — одним альбомом.
static int sendPhotoList(const std::string& token, long long chatId,
                         const std::vector<std::string>& urls, const std::string& caption) {
    std::vector<std::string> files;
    size_t n = std::min<size_t>(urls.size(), 10);
    for (size_t i = 0; i < n; ++i) {
        std::string file = tmpName("img_") + ".jpg";
        if (downloadImageTo(urls[i], file)) files.push_back(file);
        else remove(file.c_str());
    }

    int sent = 0;
    if (files.size() == 1) {
        if (sendPhoto(token, chatId, files[0], caption)) sent = 1;
    } else if (files.size() >= 2) {
        std::string cap = caption + " (" + std::to_string(files.size()) + " фото)";
        if (sendPhotoGroup(token, chatId, files, cap)) sent = (int)files.size();
        else {
            // запасний варіант: по одному
            for (size_t i = 0; i < files.size(); ++i)
                if (sendPhoto(token, chatId, files[i], i == 0 ? cap : "")) ++sent;
        }
    }
    for (size_t i = 0; i < files.size(); ++i) remove(files[i].c_str());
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

static void processVideoLink(const std::string& token, long long chatId, long long msgId,
                             const std::string& url, const std::string& source, const std::string& who,
                             const std::string& cookies, bool deleteOriginal) {
    // показуємо в чаті "надсилає відео…"
    execCurl("https://api.telegram.org/bot" + token + "/sendChatAction?chat_id=" +
             std::to_string(chatId) + "&action=upload_video", 10);

    std::string file = tmpName("vid_") + ".mp4";
    std::cout << "🎬 Качаю " << source << ": " << url << std::endl;
    std::string dlErr;
    bool got = false;
    // Фото-пост TikTok (/photo/) — відео там немає, одразу йдемо за фото
    const bool tiktokPhotoLink = (source == "TikTok" && contains(url, "/photo/"));

    if (!tiktokPhotoLink) {
        if (source == "TikTok") {
            // 1) yt-dlp з імітацією браузера (потрібен curl_cffi), 2) yt-dlp без неї, 3) запасний сервіс
            got = downloadVideo(url, file, "", dlErr, true);
            if (!got && contains(dlErr, "mpersonat")) {
                remove(file.c_str());
                got = downloadVideo(url, file, "", dlErr, false);
            }
            if (!got) {
                remove(file.c_str());
                std::cout << "↪️ yt-dlp не впорався з TikTok, пробую запасний варіант (tikwm)" << std::endl;
                std::string e2;
                if (downloadViaTikwm(url, file, e2)) got = true;
                else {
                    std::cerr << "❌ " << e2 << std::endl;
                    dlErr += "\n" + e2;
                }
            }
        } else {
            got = downloadVideo(url, file, cookies, dlErr, false);
        }
    }

    if (got) {
        std::string cap = "🎬 " + source + (who.empty() ? "" : " • від " + who);
        if (sendVideo(token, chatId, file, cap)) {
            // ВІДЕО: повідомлення з посиланням видалиться через DELETE_LINK_AFTER_SEC секунд
            if (deleteOriginal && msgId != 0)
                scheduleDelete(chatId, msgId, DELETE_LINK_AFTER_SEC);
        } else {
            sendMessage(token, chatId, "⚠️ Відео завантажено, але Telegram його не прийняв.");
        }
    } else {
        // Відео немає — можливо, це пост із фото
        std::vector<std::string> imgs;
        std::string photoErr;
        std::cout << "🖼 Відео не вийшло, шукаю фото: " << url << std::endl;
        if (source == "TikTok") fetchTikwmImages(url, imgs, photoErr);
        else fetchInstagramImages(url, cookies, imgs);

        if (!imgs.empty()) {
            std::string cap = "🖼 " + source + (who.empty() ? "" : " • від " + who);
            int n = sendPhotoList(token, chatId, imgs, cap);
            // ФОТО: посилання НЕ видаляємо
            if (n == 0)
                sendMessage(token, chatId, "⚠️ Фото знайдено, але не вдалося їх завантажити чи надіслати.");
        } else {
            if (!photoErr.empty()) dlErr += "\n" + photoErr;
            sendMessage(token, chatId,
                "⚠️ Не вдалося завантажити відео чи фото з " + source + ".\nПричина: " + shortText(dlErr, 300));
        }
    }
    remove(file.c_str());
    remove((file + ".part").c_str());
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
    if (!isAdminUsername(from.username)) { tgAnswerCb(token, cbId, "⛔ Лише для адміністратора"); return; }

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

// ======================= Ігнор (бан) користувачів =======================
// У файлі ignored.txt лежать id та/або ніки (малими літерами), по одному в рядок. Діє в усіх чатах.
static std::set<std::string> loadIgnored(const std::string& dataDir) {
    std::set<std::string> s;
    std::ifstream f(dataPath(dataDir, "ignored.txt").c_str());
    std::string line;
    while (std::getline(f, line)) {
        line = trim(line);
        if (!line.empty()) s.insert(line);
    }
    return s;
}

static void saveIgnored(const std::string& dataDir, const std::set<std::string>& s) {
    std::ofstream f(dataPath(dataDir, "ignored.txt").c_str(), std::ios::trunc);
    for (std::set<std::string>::const_iterator it = s.begin(); it != s.end(); ++it) f << *it << "\n";
}

static bool isIgnored(const std::string& dataDir, const Member& m) {
    if (isAdminUsername(m.username)) return false;      // адмінів ігнорувати не можна
    std::set<std::string> s = loadIgnored(dataDir);
    if (s.empty()) return false;
    if (s.count(std::to_string(m.id))) return true;
    return !m.username.empty() && s.count(toLowerUa(m.username)) > 0;
}

// ban=true — додати в ігнор, false — зняти. Повертає текст відповіді.
static std::string setIgnored(const std::string& dataDir, const std::string& membersPath,
                              const std::string& nickLow, bool ban) {
    std::vector<Member> members = loadMembers(membersPath);
    const Member* f = findMember(members, nickLow);
    if (isAdminUsername(nickLow) || (f && isAdminUsername(f->username)))
        return "⛔ Адміністратора ігнорувати не можна.";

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
    std::set<std::string> s = loadIgnored(dataDir);
    for (size_t i = 0; i < keys.size(); ++i) {
        if (ban) s.insert(keys[i]); else s.erase(keys[i]);
    }
    saveIgnored(dataDir, s);
    return ban ? "🙈 Тепер я ігнорую: " + shown + "\nЗняти: розбан @нік"
               : "👀 Знову слухаю: " + shown;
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
                    sendMessage(token, *it, w);
            } else if (activeChatForCron != 0) {
                lastSentDay = ltm.tm_mday;
                sendMessage(token, activeChatForCron, buildWeather(0));
            }
        }

        // --- Ранкове привітання (07:30) ---
        if (ltm.tm_hour == GREET_HOUR && ltm.tm_min >= GREET_MIN && lastGreetDay != ltm.tm_mday) {
            if (!allowedChats.empty()) {
                lastGreetDay = ltm.tm_mday;
                std::string g = buildMorningGreeting();
                for (std::set<long long>::iterator it = allowedChats.begin(); it != allowedChats.end(); ++it)
                    sendMessage(token, *it, g);
            } else if (activeChatForCron != 0) {
                lastGreetDay = ltm.tm_mday;
                sendMessage(token, activeChatForCron, buildMorningGreeting());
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
                    if (chunk.find("\"data\":\"rl|") != std::string::npos)
                        handleRelayCallback(token, chunk, cbPos);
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

            // --- Пп з ботом: стікери, гіфки, фото, відео тощо від адміна -> копіюємо в обраний чат ---
            if (chatId > 0 && chunk.find("\"reply_to_message\"") == std::string::npos &&
                hasMediaPayload(chunk, msgPos)) {
                Member ms;
                if (parseUserAt(chunk, msgPos, ms) && isAdminUsername(ms.username)) {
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

            // Текст повідомлення — останнє "text" у блоці (на випадок reply_to_message)
            size_t textPos = chunk.rfind("\"text\":\"");
            if (textPos == std::string::npos || textPos < msgPos) continue;
            std::string msgText = readJsonString(chunk, textPos + 7);
            if (msgText.empty()) continue;

            // --- Приватний чат з ботом: адмін обирає чат і пише — бот пересилає туди текст ---
            if (chatId > 0) {
                Member ps;
                if (parseUserAt(chunk, msgPos, ps) && isAdminUsername(ps.username)) {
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
                if (parseUserAt(chunk, msgPos, igs) && isIgnored(dataDir, igs)) {
                    std::cout << "🙈 Ігнорую повідомлення від " << igs.id << std::endl;
                    continue;
                }
            }

            std::cout << "📩 Отримано: " << msgText << std::endl;

            // --- Посилання на відео/фото TikTok / Instagram -> відео або фото в чаті ---
            {
                std::string vSource;
                std::string vUrl = extractVideoUrl(msgText, vSource);
                if (!vUrl.empty()) {
                    Member vs;
                    std::string who;
                    if (parseUserAt(chunk, msgPos, vs)) who = vs.name.empty() ? vs.username : vs.name;
                    size_t mp = findKey(chunk, "message_id", msgPos);
                    long long msgId = (mp != std::string::npos) ? std::strtoll(chunk.c_str() + mp, nullptr, 10) : 0;
                    processVideoLink(token, chatId, msgId, vUrl, vSource, who, igCookies, deleteOriginal);
                    continue;
                }
            }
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
                if (!hasSender || !isAdminUsername(sender.username)) {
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
            else if (w0 == "ігнор" || w0 == "ігнорувати" || w0 == "бан" || w0 == "забанити" ||
                     w0 == "розбан" || w0 == "розбанити" || w0 == "розігнорувати" ||
                     (w0 == "зняти" && pm.low.size() > 1 && startsWith(pm.low[1], "ігнор"))) {
                // Тільки адмін:  ігнор @нік | бан @нік   — бот перестає реагувати на людину
                //                розбан @нік | зняти ігнор @нік — знову слухає
                if (!hasSender || !isAdminUsername(sender.username)) {
                    sendMessage(token, chatId, "⛔ Ця команда лише для адміністратора.");
                } else {
                    const bool unban = (w0 == "розбан" || w0 == "розбанити" || w0 == "розігнорувати" || w0 == "зняти");
                    const size_t ti = (w0 == "зняти") ? 2 : 1;
                    if (pm.low.size() <= ti) {
                        std::set<std::string> ign = loadIgnored(dataDir);
                        std::string list;
                        for (std::set<std::string>::iterator it = ign.begin(); it != ign.end(); ++it)
                            list += "• " + *it + "\n";
                        sendMessage(token, chatId,
                            "✍️ Формат (лише для адміна):\nігнор @нік — ігнорувати людину\nрозбан @нік — зняти ігнор\n\n" +
                            (list.empty() ? std::string("Список ігнору порожній.") : "🙈 Зараз ігноруються (id / ніки):\n" + list));
                    } else {
                        sendMessage(token, chatId, setIgnored(dataDir, membersPath, pm.low[ti], !unban));
                    }
                }
            }
            else if (w0 == "хелп2" || w0 == "help2" || ((w0 == "хелп" || w0 == "help") && pm.low.size() > 1 && pm.low[1] == "2")) {
                sendMessage(token, chatId,
                    "🛠 Додаткові команди (для адміністраторів):\n\n"
                    "🙈 1. Ігнор @нік (або Бан @нік) — бот перестає реагувати на людину в усіх чатах;\n"
                    "👀 2. Розбан @нік (або Зняти ігнор @нік) — знову слухати людину;\n"
                    "📋 3. Ігнор — без ніка показує список тих, кого ігнорують;\n"
                    "📨 4. Чат — (у приватному чаті з ботом) кнопки вибору чату: усе, що ти напишеш боту, він надішле в обраний чат як звичайне повідомлення;\n"
                    "📨 5. Змінити олівець @нік 25 — встановити точний розмір;\n"
                    "🚫 6. Вимкнути пересилання — зупинити пересилання (також є кнопка в меню «Чат»).");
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
            else if (w0 == "передбачення" || w0 == "передбач" || w0 == "fortune") {
                sendMessage(token, chatId, buildPrediction());
            }
            else if (w0 == "заряд" || w0 == "заряди" || w0 == "charge") {
                sendMessage(token, chatId, buildCharge());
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
            else if (w0 == "старт" || w0 == "start" || w0 == "help" || w0 == "команди" || w0 == "допомога") {
                sendMessage(token, chatId,
                    "🤖 Доступні команди бота «Живчик»:\n\n"
                    "🌤 1. Погода — прогноз на сьогодні (Івано-Франківськ);\n"
                    "📅 2. Погода завтра — прогноз на завтра;\n"
                    "💻 3. Дистанційка — посилання на пари (Укр. мова, Дискретна математика, ООП);\n"
                    "📝 4. Увести дедлайн <текст> (або Створити дедлайн <текст>) — обери місяць, число й час кнопками (або одразу з датою: 05.11 18:00); бот покаже таймер і нагадає;\n"
                    "📌 5. Дедлайн — показати список дедлайнів (1, 2, 3…);\n"
                    "🗑 6. Видалити дедлайн <номери> (або Скасувати дедлайн <номери>) — напр. видалити дедлайн 1 3 5 або 2-4;\n"
                    "✏️ 7. Збільшити олівець — крутнути свій олівець (від -5 до +10 см, завжди змінюється);\n"
                    "🏅 8. Олівці — рейтинг олівців;\n"
                    "🔮 9. Передбачення — передбачення дня (підбадьорливе або з іронією);\n"
                    "⚡️ 10. Заряд — порція мотивації;\n"
                    "🌅 11. Добрий ранок — привітатися з ботом;\n"
                    "🎬 12. Посилання на TikTok/Instagram — бот надішле відео або фото;\n"
                    "ℹ️ 13. Старт — показати цей список команд.");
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
