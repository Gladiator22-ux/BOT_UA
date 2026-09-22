#include <iostream>
#include <string>
#include <stdexcept>
#include <algorithm>
#include <fstream>
#include <cstdlib>
#include <thread>
#include <chrono>
#include <ctime>
#include <cstdio>
#include <array>

#ifdef _WIN32
#include <windows.h>
#endif

std::string currentCity = "";
bool isCitySet = false;

// Функція для виконання curl запиту через popen
std::string execCurl(const std::string& url) {
    std::string cmd = "curl -s \"" + url + "\"";
    std::array<char, 128> buffer;
    std::string result = "";
    
    FILE* pipe = popen(cmd.c_str(), "r");
    if (!pipe) return "";
    
    while (fgets(buffer.data(), buffer.size(), pipe) != nullptr) {
        result += buffer.data();
    }
    pclose(pipe);
    return result;
}

// Повноцінне переведення в нижній регістр з урахуванням українських utf-8 літер
std::string toLowerUa(std::string str) {
    std::transform(str.begin(), str.end(), str.begin(), [](unsigned char c) {
        return std::tolower(c);
    });

    for (size_t i = 0; i < str.length() - 1; ++i) {
        unsigned char b1 = str[i];
        unsigned char b2 = str[i + 1];

        // А-Я -> а-я
        if (b1 == 0xD0 && b2 >= 0x90 && b2 <= 0xAF) {
            str[i + 1] = b2 + 0x20;
        }
        else if (b1 == 0xD0 && b2 == 0x84) { str[i] = 0xD1; str[i + 1] = 0x94; } // Є -> є
        else if (b1 == 0xD0 && b2 == 0x86) { str[i] = 0xD1; str[i + 1] = 0x96; } // І -> і
        else if (b1 == 0xD0 && b2 == 0x87) { str[i] = 0xD1; str[i + 1] = 0x97; } // Ї -> ї
        else if (b1 == 0xD0 && b2 == 0x83) { str[i] = 0xD1; str[i + 1] = 0x93; } // Ґ -> ґ
        else if (b1 == 0xD0 && b2 >= 0x80 && b2 <= 0x8F) {
            str[i + 1] = b2 + 0x10; 
        }
    }
    return str;
}

// Надійна нормалізація тексту: прибирає зайві пробіли та переводить у нижній регістр
std::string normalizeText(const std::string& str) {
    size_t first = str.find_first_not_of(" \t\n\r");
    if (first == std::string::npos) return "";
    size_t last = str.find_last_not_of(" \t\n\r");
    std::string result = str.substr(first, (last - first + 1));

    return toLowerUa(result);
}

std::string decodeUnicode(const std::string& input) {
    std::string result;
    size_t len = input.length();

    for (size_t i = 0; i < len; ++i) {
        if (input[i] == '\\' && i + 1 < len) {
            if (input[i + 1] == 'u' && i + 5 < len) {
                unsigned int high = (unsigned int)std::stoul(input.substr(i + 2, 4), nullptr, 16);

                if (high >= 0xD800 && high <= 0xDBFF && i + 11 < len && input[i + 6] == '\\' && input[i + 7] == 'u') {
                    unsigned int low = (unsigned int)std::stoul(input.substr(i + 8, 4), nullptr, 16);
                    if (low >= 0xDC00 && low <= 0xDFFF) {
                        unsigned int codepoint = 0x10000 + ((high - 0xD800) << 10) + (low - 0xDC00);
                        result += (char)(0xF0 | (codepoint >> 18));
                        result += (char)(0x80 | ((codepoint >> 12) & 0x3F));
                        result += (char)(0x80 | ((codepoint >> 6) & 0x3F));
                        result += (char)(0x80 | (codepoint & 0x3F));
                        i += 11;
                        continue;
                    }
                }

                if (high <= 0x7F) {
                    result += (char)high;
                } else if (high <= 0x7FF) {
                    result += (char)(0xC0 | (high >> 6));
                    result += (char)(0x80 | (high & 0x3F));
                } else {
                    result += (char)(0xE0 | (high >> 12));
                    result += (char)(0x80 | ((high >> 6) & 0x3F));
                    result += (char)(0x80 | (high & 0x3F));
                }
                i += 5;
            } else if (input[i + 1] == 'n') {
                result += '\n';
                i += 1;
            } else if (input[i + 1] == 'r') {
                result += '\r';
                i += 1;
            } else if (input[i + 1] == 't') {
                result += '\t';
                i += 1;
            } else if (input[i + 1] == '"' || input[i + 1] == '\\' || input[i + 1] == '/') {
                result += input[i + 1];
                i += 1;
            } else {
                result += input[i];
            }
        } else {
            result += input[i];
        }
    }
    return result;
}

std::string extractJsonValue(const std::string& json, const std::string& key) {
    size_t keyPos = json.find("\"" + key + "\":");
    if (keyPos == std::string::npos) return "";

    size_t startPos = keyPos + key.length() + 3;
    while (startPos < json.length() && (json[startPos] == ' ' || json[startPos] == '"')) {
        startPos++;
    }

    size_t endPos = startPos;
    bool escaped = false;
    while (endPos < json.length()) {
        if (json[endPos] == '\\' && !escaped) {
            escaped = true;
        } else {
            if ((json[endPos] == '"' || json[endPos] == ',' || json[endPos] == '}') && !escaped) {
                break;
            }
            escaped = false;
        }
        endPos++;
    }

    if (endPos == std::string::npos) return "";
    return json.substr(startPos, endPos - startPos);
}

std::string extractChatId(const std::string& json) {
    size_t chatPos = json.find("\"chat\":");
    if (chatPos != std::string::npos) {
        std::string chatBlock = json.substr(chatPos, 200);
        return extractJsonValue(chatBlock, "id");
    }
    return "";
}

std::string extractUserName(const std::string& json) {
    size_t fromPos = json.find("\"from\":");
    if (fromPos != std::string::npos) {
        std::string fromBlock = json.substr(fromPos, 300);

        std::string fname = extractJsonValue(fromBlock, "first_name");
        if (!fname.empty()) return decodeUnicode(fname);

        std::string uname = extractJsonValue(fromBlock, "username");
        if (!uname.empty()) return decodeUnicode(uname);
    }
    return "Друже";
}

void sendMessage(const std::string& token, const std::string& chatId, const std::string& text, bool useMarkdown = true) {
    if (chatId.empty()) return;

    std::ofstream out("send_msg.txt", std::ios::binary);
    if (out.is_open()) {
        out << text;
        out.close();
    }

#ifdef _WIN32
    std::string nullDev = "nul";
#else
    std::string nullDev = "/dev/null";
#endif

    std::string parseModeParam = useMarkdown ? " -F \"parse_mode=Markdown\"" : "";
    std::string cmd = "curl -s -X POST \"https://api.telegram.org/bot" + token +
                      "/sendMessage\" -F \"chat_id=" + chatId +
                      "\"" + parseModeParam + " -F \"text=<send_msg.txt\" > " + nullDev;
    system(cmd.c_str());
}

void sendLocalPhoto(const std::string& token, const std::string& chatId, const std::string& filePath) {
    if (chatId.empty()) return;

#ifdef _WIN32
    std::string nullDev = "nul";
#else
    std::string nullDev = "/dev/null";
#endif

    std::string cmd = "curl -s -X POST \"https://api.telegram.org/bot" + token +
                      "/sendPhoto\" -F \"chat_id=" + chatId +
                      "\" -F \"photo=@" + filePath + "\" > " + nullDev;
    system(cmd.c_str());
}

std::string getWeatherFull(bool isTomorrow = false) {
    if (!isCitySet || currentCity.empty()) {
        return "⚠️ *Місто не встановлено!*\n\nНадішліть назву у форматі:\n`місто Київ` або `область Івано-Франківська`";
    }

    // Запит до wttr.in з українською мовою та форматуванням
    std::string url = "https://wttr.in/" + currentCity + "?format=Година:+%T\\nПогода:+%C\\nТемпература:+%t\\nВітер:+%w\\nОпади:+%p\\n---%0A&lang=uk";
    std::string content = execCurl(url);

    if (!content.empty() && content.find("<html>") == std::string::npos) {
        std::string header = isTomorrow ? "🌤 *Погода на завтра (" + currentCity + ")*:\n\n" : "☀️ *Погода на сьогодні (" + currentCity + ")*:\n\n";
        return header + content;
    }

    std::string fallbackContent = execCurl("https://wttr.in/" + currentCity + "?0&lang=uk");
    if (!fallbackContent.empty()) {
        return "☀️ *Прогноз погоди (" + currentCity + ")*:\n```\n" + fallbackContent + "\n```";
    }

    return "❌ Не вдалося отримати прогноз погоди для локації: *" + currentCity + "*.";
}

std::string getDeadlinesFromFile() {
    std::ifstream file("deadlines.txt");
    if (file.is_open()) {
        std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        file.close();
        if (!content.empty()) {
            return "📋 *Актуальні дедлайни (Google Classroom):*\n\n" + content;
        }
    }
    return "📋 *Дедлайни відсутні*\n(Файл `deadlines.txt` порожній або не знайдений).";
}

long long getInitialOffset(const std::string& token) {
    std::string content = execCurl("https://api.telegram.org/bot" + token + "/getUpdates?offset=-1");
    std::string lastId = extractJsonValue(content, "update_id");
    if (!lastId.empty() && lastId != "0") {
        try {
            return std::stoll(lastId) + 1;
        } catch (...) {
            return 0;
        }
    }
    return 0;
}

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
#endif

    std::string token = "8659591310:AAE6t8dnwTp6ge51kVrovxksv579zQWuycw";
    long long currentOffset = getInitialOffset(token);
    long long lastProcessedUpdateId = -1;

    std::string savedChatId = ""; 
    bool morningSentToday = false;

    std::cout << "=== Бот Живчик успішно запущено! ===" << std::endl;

    while (true) {
        auto now = std::chrono::system_clock::now();
        std::time_t now_c = std::chrono::system_clock::to_time_t(now);
        std::tm* localTime = std::localtime(&now_c);

        int currentHour = localTime->tm_hour;
        int currentMinute = localTime->tm_min;
        int currentDay = localTime->tm_mday;

        static int lastCheckedDay = -1;
        if (lastCheckedDay != currentDay) {
            morningSentToday = false;
            lastCheckedDay = currentDay;
        }

        if (currentHour == 7 && currentMinute == 0 && !morningSentToday && !savedChatId.empty() && isCitySet) {
            std::string morningReport = "🌅 *Доброго ранку!*\n\n" + getWeatherFull(false) + 
                                        "\n\n" + getDeadlinesFromFile();
            sendMessage(token, savedChatId, morningReport);
            morningSentToday = true;
        }

        std::string content = execCurl("https://api.telegram.org/bot" + token + "/getUpdates?offset=" + std::to_string(currentOffset) + "&timeout=5");

        std::string currentUpdateIdStr = extractJsonValue(content, "update_id");

        if (!currentUpdateIdStr.empty() && currentUpdateIdStr != "0") {
            try {
                long long updateId = std::stoll(currentUpdateIdStr);

                if (updateId >= currentOffset && updateId != lastProcessedUpdateId) {
                    lastProcessedUpdateId = updateId;
                    currentOffset = updateId + 1;

                    std::string rawMsgText = extractJsonValue(content, "text");
                    std::string chatId = extractChatId(content);
                    std::string userName = extractUserName(content);

                    if (!chatId.empty()) {
                        savedChatId = chatId;
                    }

                    std::string msgText = decodeUnicode(rawMsgText);
                    std::string cleanText = normalizeText(msgText); 
                    std::string lowerRaw = toLowerUa(msgText);

                    std::cout << "Отримано від [" << userName << "]: " << msgText << std::endl;

                    bool isCommands  = (cleanText == "команди") || (cleanText == "/help");
                    bool isSchedule  = (cleanText == "розклад") || (cleanText == "/schedule");
                    bool isBells     = (cleanText == "дзвінки") || (cleanText == "розклад дзвінків") || (cleanText == "/bells");
                    bool isMorning   = (cleanText == "добрий ранок");
                    bool isIntro     = (cleanText == "представся") || (cleanText == "хто ти");
                    bool isSlava     = (cleanText == "слава україні");
                    bool isGreeting  = (cleanText == "привіт живчик") || (cleanText == "привіт");
                    
                    bool isZoom          = (cleanText == "дистанційка") || (cleanText == "/zoom");
                    bool isDeadlines     = (cleanText == "дедлайни") || (cleanText == "/deadlines");
                    bool isWeatherToday  = (cleanText == "погода сьогодні");
                    bool isWeatherTomorrow = (cleanText == "погода завтра");
                    
                    // Перевірка на встановлення/зміну міста чи області незалежно від регістру та пробілів у кінці
                    bool isSetCity = (lowerRaw.rfind("місто", 0) == 0) || 
                                     (lowerRaw.rfind("city", 0) == 0) || 
                                     (lowerRaw.rfind("область", 0) == 0);

                    if (isSetCity) {
                        std::string cityArg = msgText;
                        if (lowerRaw.rfind("місто", 0) == 0) cityArg = msgText.substr(5);
                        else if (lowerRaw.rfind("область", 0) == 0) cityArg = msgText.substr(7);
                        else if (lowerRaw.rfind("city", 0) == 0) cityArg = msgText.substr(4);

                        // Очищаємо зайві пробіли / символи на початку та в кінці після слова «місто»
                        size_t firstValid = cityArg.find_first_not_of(" :\t\n\r");
                        if (firstValid != std::string::npos) {
                            std::string rawCityName = cityArg.substr(firstValid);
                            // Зрізаємо кінцеві пробіли або нові рядки
                            size_t lastValid = rawCityName.find_last_not_of(" \t\n\r");
                            if (lastValid != std::string::npos) {
                                rawCityName = rawCityName.substr(0, lastValid + 1);
                            }

                            currentCity = rawCityName;
                            if (!currentCity.empty()) {
                                currentCity[0] = toupper(currentCity[0]); // Перша літера велика для сервісу погоди
                            }
                            isCitySet = true;
                            
                            // Автоматично одразу відправляємо погоду для зручності
                            std::string replyText = "✅ Локацію змінено на: *" + currentCity + "*\n\n" + getWeatherFull(false);
                            sendMessage(token, chatId, replyText);
                        } else {
                            sendMessage(token, chatId, "⚠️ Будь ласка, вкажіть назву після слова місто/область (наприклад: `місто Київ` або `область Львівська`).");
                        }
                    }
                    else if (isWeatherToday) {
                        sendMessage(token, chatId, getWeatherFull(false));
                    }
                    else if (isWeatherTomorrow) {
                        sendMessage(token, chatId, getWeatherFull(true));
                    }
                    else if (isZoom) {
                        std::string zoomMsg = 
                            "💻 *Дистанційне навчання (Zoom)*\n\n"
                            "📊 *Предмет:* Теорія ймовірностей та математична статистика\n"
                            "🔗 *Посилання на лекцію/практичну:*\n"
                            "[Підключитись до конференції Zoom](https://us02web.zoom.us/j/89606571415?pwd=fjpuGtJ8s0JP8YouXnuUx2o3iaQ5IC.1)";
                        sendMessage(token, chatId, zoomMsg);
                    }
                    else if (isDeadlines) {
                        sendMessage(token, chatId, getDeadlinesFromFile());
                    }
                    else if (isCommands) {
                        std::string helpMsg =
                            "🤖 *Доступні команди бота:*\n\n"
                            "1. 💻 *Дистанційка* — Zoom\n"
                            "2. 📋 *Дедлайни* — Google Classroom\n"
                            "3. ☀️ *Погода сьогодні / завтра*\n"
                            "4. 🏙 *місто [Назва]* або *область [Назва]* (автозміна)\n"
                            "5. 📱 *Розклад* — розклад ПНУ\n"
                            "6. 🔔 *Дзвінки* — розклад дзвінків\n"
                            "7. 🌅 *Добрий ранок* / 🇺🇦 *Слава Україні*\n"
                            "8. 📜 *Команди*";
                        sendMessage(token, chatId, helpMsg);
                    }
                    else if (isBells) {
                        sendLocalPhoto(token, chatId, "bells.jpg");
                    }
                    else if (isSchedule) {
                        sendMessage(token, chatId, "📱 *Розклад занять ПНУ:*\nhttps://asu-srv.pnu.edu.ua/cgi-bin/timetable.cgi?n=700");
                    }
                    else if (isMorning) {
                        sendMessage(token, chatId, "Добрий ранок! Бажаю продуктивного дня! ☕️");
                    }
                    else if (isIntro) {
                        sendMessage(chatId, "Привіт! Я ваш телеграм-бот Живчик, створений на C++!");
                    }
                    else if (isSlava) {
                        sendMessage(token, chatId, "Героям Слава! 🇺🇦");
                    }
                    else if (isGreeting) {
                        sendMessage(token, chatId, "Привіт! 👋 Чим можу допомогти?");
                    }
                }
            } catch (...) {}
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    }

    return 0;
}
