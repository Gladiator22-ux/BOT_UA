#include <iostream>
#include <string>
#include <stdexcept>
#include <algorithm>
#include <fstream>
#include <cstdlib>
#include <thread>
#include <chrono>
#include <ctime>

#ifdef _WIN32
#include <windows.h>
#endif

// Глобальні змінні для управління містом/областю
std::string currentCity = "";
bool isCitySet = false;

// Повне очищення рядка
std::string cleanInput(const std::string& str) {
    size_t first = str.find_first_not_of(" \t\n\r");
    if (first == std::string::npos) return "";
    size_t last = str.find_last_not_of(" \t\n\r");
    std::string result = str.substr(first, (last - first + 1));

    std::transform(result.begin(), result.end(), result.begin(), ::tolower);
    return result;
}

std::string toLower(std::string str) {
    std::transform(str.begin(), str.end(), str.begin(), ::tolower);
    return str;
}

// Декодування JSON від Telegram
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

// Отримання погоди на кожну годину в гарному текстовому вигляді
std::string getWeatherFull(bool isTomorrow = false) {
    if (!isCitySet || currentCity.empty()) {
        return "⚠️ *Введіть місто чи область!*\n\nНадішліть назву у форматі:\n`місто Київ` або `область Івано-Франківська`\n*(можна й з двокрапкою: `місто: Київ`)*.";
    }

    // Запит красивого текстового формату на кожну годину з wttr.in
    // %T - час, %C - стан, %t - температура, %w - вітер, %p - опад
    std::string format = "%2D.%M.%Y %C %t Вітер: %w Опади: %p";
    std::string cmd = "curl -s \"wttr.in/" + currentCity + "?format=3&lang=uk\" > weather.txt";
    // Використаємо формат рядків на кожну годину через спеціальний рядок wttr.in
    std::string detailedCmd = "curl -s \"wttr.in/" + currentCity + "?format=%2d+%t+%C+Вітер:%w+Опади:%p\\n&lang=uk\" > weather.txt";
    
    if (isTomorrow) {
        detailedCmd = "curl -s \"wttr.in/" + currentCity + "?1&format=...&lang=uk\" > weather.txt"; // Залишимо простий розгорнутий запит на день або красивий текст
    }

    // Зробимо надійніший запит через унікальний формат погодинного прогнозу wttr.in
    std::string hourlyCmd = "curl -s \"https://wttr.in/" + currentCity + "?format=%t+%C+Вітер:%w+Опади:%p&lang=uk\" > weather.txt";
    
    // Краще за все витягнути текстовий звіт по годинах за допомогою спеціального макету wttr.in
    std::string cleanCmd = "curl -s \"https://wttr.in/" + currentCity + "?M&format=1&lang=uk\" > weather.txt";
    
    // Використаємо простий шаблон виведення погоди на кожну годину (формат v2 або спеціальний рядок)
    std::string customCmd = "curl -s \"https://wttr.in/" + currentCity + "?format=l:%%l\\n%C+%t+Вітер:%w+Опади:%p&lang=uk\" > weather.txt";
    
    // Виконаємо запит погодинного формату (wttr.in підтримує кастомні формати через format=...)
    std::string finalCmd = "curl -s \"https://wttr.in/" + currentCity + "?format=Година:+%T\\nПогода:+%C\\nТемпература:+%t\\nВітер:+%w\\nОпади:+%p\\n---%0A&lang=uk\" > weather.txt";
    system(finalCmd.c_str());

    std::ifstream file("weather.txt");
    if (file.is_open()) {
        std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        file.close();
        if (!content.empty() && content.find("<html>") == std::string::npos) {
            std::string header = isTomorrow ? "🌤 *Погода на завтра (" + currentCity + ")*:\n\n" : "☀️ *Погода на сьогодні (" + currentCity + ")*:\n\n";
            return header + content;
        }
    }

    // Резервний варіант, якщо кастомний формат не зчитався
    std::string fallbackCmd = "curl -s \"https://wttr.in/" + currentCity + "?0&lang=uk\" > weather.txt";
    system(fallbackCmd.c_str());
    std::ifstream file2("weather.txt");
    if (file2.is_open()) {
        std::string content2((std::istreambuf_iterator<char>(file2)), std::istreambuf_iterator<char>());
        file2.close();
        if (!content2.empty()) {
            return "☀️ *Прогноз погоди (" + currentCity + ")*:\n```\n" + content2 + "\n```";
        }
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
    std::string fetchCmd = "curl -s \"https://api.telegram.org/bot" + token +
                           "/getUpdates?offset=-1\" > last_msg.json";
    system(fetchCmd.c_str());

    std::ifstream file("last_msg.json");
    if (file.is_open()) {
        std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        file.close();
        std::string lastId = extractJsonValue(content, "update_id");
        if (!lastId.empty() && lastId != "0") {
            try {
                return std::stoll(lastId) + 1;
            } catch (...) {
                return 0;
            }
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

    std::cout << "=== Бот Живчик повністю готовий і оновлений! ===" << std::endl;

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

        // Ранкова розсилка о 7:00
        if (currentHour == 7 && currentMinute == 0 && !morningSentToday && !savedChatId.empty() && isCitySet) {
            std::string morningReport = "🌅 *Доброго ранку!*\n\n" + getWeatherFull(false) + 
                                        "\n\n" + getDeadlinesFromFile();
            sendMessage(token, savedChatId, morningReport);
            morningSentToday = true;
        }

        std::string fetchCmd = "curl -s \"https://api.telegram.org/bot" + token +
                               "/getUpdates?offset=" + std::to_string(currentOffset) + "&timeout=5\" > last_msg.json";
        system(fetchCmd.c_str());

        std::ifstream file("last_msg.json");
        if (file.is_open()) {
            std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
            file.close();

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
                        std::string cleanText = cleanInput(msgText); 
                        std::string lowerRawMsg = toLower(msgText);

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
                        
                        // Перевірка введення міста або області (працює як з двокрапкою, так і без: "місто Київ" або "місто: Київ")
                        bool isSetCity = (lowerRawMsg.rfind("місто", 0) == 0) || 
                                         (lowerRawMsg.rfind("city", 0) == 0) || 
                                         (lowerRawMsg.rfind("область", 0) == 0);

                        if (isSetCity) {
                            // Видаляємо слова "місто", "область", "city" та зайві пробіли/двокрапки з початку
                            std::string cityArg = msgText;
                            if (lowerRawMsg.rfind("місто", 0) == 0) cityArg = msgText.substr(5);
                            else if (lowerRawMsg.rfind("область", 0) == 0) cityArg = msgText.substr(7);
                            else if (lowerRawMsg.rfind("city", 0) == 0) cityArg = msgText.substr(4);

                            // Очищуємо від двокрапок та пробілів
                            size_t firstValid = cityArg.find_first_not_of(" :\t\n\r");
                            if (firstValid != std::string::npos) {
                                currentCity = cleanInput(cityArg.substr(firstValid));
                                if (!currentCity.empty()) {
                                    currentCity[0] = toupper(currentCity[0]);
                                }
                                isCitySet = true;
                                sendMessage(token, chatId, "✅ Локацію успішно збережено: *" + currentCity + "*\nТепер можете запитувати погоду командами «Погода сьогодні» чи «Погода завтра»!");
                            } else {
                                sendMessage(token, chatId, "⚠️ Будь ласка, вкажіть назву після слова місто/область (наприклад: `місто Київ` або `область Івано-Франківська`).");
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
                                "[Підключитись до конференції Zoom](https://us02web.zoom.us/j/89606571415?pwd=fjpuGtJ8s0JP8YouXnuUx2o3iaQ5IC.1)\n\n"
                                "📌 _(Якщо будуть посилання на інші предмети, їх можна буде додати сюди)_";
                            sendMessage(token, chatId, zoomMsg);
                        }
                        else if (isDeadlines) {
                            sendMessage(token, chatId, getDeadlinesFromFile());
                        }
                        else if (isCommands) {
                            std::string helpMsg =
                                "🤖 *Доступні команди бота:*\n\n"
                                "1. 💻 *Дистанційка* — Zoom (Теорія ймовірностей та мат. статистика)\n"
                                "2. 📋 *Дедлайни* — завдання з Google Classroom\n"
                                "3. ☀️ *Погода сьогодні / завтра* — розгорнутий прогноз на кожну годину\n"
                                "4. 🏙 *місто [Назва]* або *область [Назва]* — встановити локацію (можна без двокрапки)\n"
                                "5. 📱 *Розклад* — посилання на розклад ПНУ\n"
                                "6. 🔔 *Дзвінки* — розклад дзвінків (фото)\n"
                                "7. 🌅 *Добрий ранок* / 🇺🇦 *Слава Україні* — привітання\n"
                                "8. 📜 *Команди* — цей список";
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
                            sendMessage(token, chatId, "Привіт! Я ваш телеграм-бот Живчик, створений на C++!");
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
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    }

    return 0;
}
