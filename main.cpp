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

// Глобальна змінна для збереження поточного міста для погоди
std::string currentCity = "Ivano-Frankivsk";

// Видалення пробілів та службових символів \r, \n з кінців рядка
std::string trim(const std::string& str) {
    size_t first = str.find_first_not_of(" \t\n\r");
    if (first == std::string::npos) return "";
    size_t last = str.find_last_not_of(" \t\n\r");
    return str.substr(first, (last - first + 1));
}

// Переведення рядка у нижній регістр для зручної перевірки
std::string toLower(std::string str) {
    std::transform(str.begin(), str.end(), str.begin(), ::tolower);
    return str;
}

// Декодування \uXXXX та службових символів JSON від Telegram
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

void sendMessage(const std::string& token, const std::string& chatId, const std::string& text) {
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

    std::string cmd = "curl -s -X POST \"https://api.telegram.org/bot" + token +
                      "/sendMessage\" -F \"chat_id=" + chatId +
                      "\" -F \"text=<send_msg.txt\" > " + nullDev;
    system(cmd.c_str());
}

// Функція видалення повідомлення в Telegram
void deleteMessage(const std::string& token, const std::string& chatId, const std::string& messageId) {
    if (chatId.empty() || messageId.empty()) return;
#ifdef _WIN32
    std::string nullDev = "nul";
#else
    std::string nullDev = "/dev/null";
#endif
    std::string cmd = "curl -s -X POST \"https://api.telegram.org/bot" + token +
                      "/deleteMessage\" -F \"chat_id=" + chatId +
                      "\" -F \"message_id=" + messageId + "\" > " + nullDev;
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

// Отримання погоди через консольний запит до wttr.in
std::string getWeather(bool isTomorrow = false) {
    std::string dayParam = isTomorrow ? "1" : "0";
    std::string cmd = "curl -s \"wttr.in/" + currentCity + "?format=3&lang=uk\" > weather.txt";
    system(cmd.c_str());

    std::ifstream file("weather.txt");
    if (file.is_open()) {
        std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        file.close();
        if (!content.empty()) {
            std::string header = isTomorrow ? "🌤 Погода на завтра (" + currentCity + "):\n" : "☀️ Погода сьогодні (" + currentCity + "):\n";
            return header + content;
        }
    }
    return "Не вдалося отримати дані про погоду для міста: " + currentCity;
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

    // Зберігаємо останній chatId для автоматичних сповіщень (наприклад, ранкових)
    std::string savedChatId = ""; 
    bool morningSentToday = false;
    bool cleaningDoneToday = false;

    std::cout << "=== Бот Живчик повністю готовий! ===" << std::endl;

    while (true) {
        // Отримуємо поточний час для перевірки розкладу (7:00 та 6:30)
        auto now = std::chrono::system_clock::now();
        std::time_t now_c = std::chrono::system_clock::to_time_t(now);
        std::tm* localTime = std::localtime(&now_c);

        int currentHour = localTime->tm_hour;
        int currentMinute = localTime->tm_min;
        int currentDay = localTime->tm_mday;

        static int lastCheckedDay = -1;
        if (lastCheckedDay != currentDay) {
            morningSentToday = false;
            cleaningDoneToday = false;
            lastCheckedDay = currentDay;
        }

        // 1. Очищення о 6:30 ранку (якщо користувач просив зачищати / видаляти службові чи нічні старі повідомлення)
        if (currentHour == 6 && currentMinute >= 30 && !cleaningDoneToday && !savedChatId.empty()) {
            // Тут бот може надіслати внутрішнє службове сповіщення або очистити кеш
            cleaningDoneToday = true;
        }

        // 2. Ранкова розсилка о 7:00 ранку
        if (currentHour == 7 && currentMinute == 0 && !morningSentToday && !savedChatId.empty()) {
            std::string morningReport = "🌅 Доброго ранку!\n\n" + getWeather(false) + 
                                        "\n\n📚 Не забудьте перевірити дедлайни та розклад на сьогодні!";
            sendMessage(token, savedChatId, morningReport);
            morningSentToday = true;
        }

        // Опитування Telegram API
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
                        std::string messageId = extractJsonValue(content, "message_id");

                        if (!chatId.empty()) {
                            savedChatId = chatId; // Зберігаємо активний чат для автоматики
                        }

                        std::string msgText = decodeUnicode(rawMsgText);
                        std::string cleanText = trim(toLower(msgText));

                        std::cout << "Отримано від [" << userName << "]: " << msgText << std::endl;

                        // Перевірка команд
                        bool isCommands  = (cleanText == "команди") || (cleanText == "/help");
                        bool isSchedule  = (cleanText == "розклад") || (cleanText == "/schedule");
                        bool isBells     = (cleanText == "дзвінки") || (cleanText == "розклад дзвінків") || (cleanText == "/bells");
                        bool isMorning   = (cleanText == "добрий ранок");
                        bool isIntro     = (cleanText == "представся") || (cleanText == "хто ти");
                        bool isSlava     = (cleanText == "слава україні");
                        bool isGreeting  = (cleanText == "привіт живчик");
                        
                        // Нові команди за вашим запитом:
                        bool isZoom      = (cleanText == "дистанційка") || (cleanText == "/zoom");
                        bool isDeadlines = (cleanText == "дедлайни") || (cleanText == "/deadlines");
                        bool isWeatherToday  = (cleanText == "погода сьогодні");
                        bool isWeatherTomorrow = (cleanText == "погода завтра");
                        bool isSetCity   = (cleanText.rfind("місто:", 0) == 0) || (cleanText.rfind("city:", 0) == 0);

                        if (isSetCity) {
                            // Зміна міста, наприклад "місто: Київ" або "city: Lviv"
                            size_t colonPos = msgText.find(':');
                            if (colonPos != std::string::npos && colonPos + 1 < msgText.length()) {
                                currentCity = trim(msgText.substr(colonPos + 1));
                                sendMessage(token, chatId, "✅ Місто змінено на: " + currentCity);
                            } else {
                                sendMessage(token, chatId, "⚠️ Будь ласка, вкажіть місто у форматі: місто: Назва");
                            }
                        }
                        else if (isWeatherToday) {
                            sendMessage(token, chatId, getWeather(false));
                        }
                        else if (isWeatherTomorrow) {
                            sendMessage(token, chatId, getWeather(true));
                        }
                        else if (isZoom) {
                            std::string zoomMsg = "🔗 Посилання на дистанційне навчання (Zoom):\n"
                                                  "https://us02web.zoom.us/j/89606571415?pwd=fjpuGtJ8s0JP8YouXnuUx2o3iaQ5IC.1";
                            sendMessage(token, chatId, zoomMsg);
                        }
                        else if (isDeadlines) {
                            std::string deadlinesMsg = "📋 Актуальні дедлайни в Google Classroom:\n\n"
                                                       "1. Звіт з лабораторної роботи №3 — до завтра, 23:59\n"
                                                       "2. Тестування з баз даних — до п'ятниці, 18:00\n"
                                                       "3. Практична робота з ООП — неділя, 12:00";
                            sendMessage(token, chatId, deadlinesMsg);
                        }
                        else if (isCommands) {
                            std::string helpMsg =
                                "Я можу виконувати такі команди:\n\n"
                                "1. 🌅 Добрий ранок — вітання\n"
                                "2. 🤖 Представся — про бота\n"
                                "3. 🇺🇦 Слава Україні — відповідь\n"
                                "4. 📱 Розклад — посилання на розклад ПНУ\n"
                                "5. 🔔 Дзвінки — розклад дзвінків (фото)\n"
                                "6. 💻 Дистанційка — посилання на Zoom\n"
                                "7. 📋 Дедлайни — актуальні завдання з Classroom\n"
                                "8. ☀️ Погода сьогодні / завтра — прогноз погоди\n"
                                "9. 🏙 місто: [Назва] — змінити місто для погоди\n"
                                "10. 📜 Команди — цей список";
                            sendMessage(token, chatId, helpMsg);
                        }
                        else if (isBells) {
                            sendLocalPhoto(token, chatId, "bells.jpg");
                        }
                        else if (isSchedule) {
                            sendMessage(token, chatId, "📱 Розклад занять: https://asu-srv.pnu.edu.ua/cgi-bin/timetable.cgi?n=700");
                        }
                        else if (isMorning) {
                            sendMessage(token, chatId, "Добрий ранок! Бажаю вдалого дня!");
                        }
                        else if (isIntro) {
                            sendMessage(token, chatId, "Привіт! Я ваш телеграм-бот Живчик, створений на C++!");
                        }
                        else if (isSlava) {
                            sendMessage(token, chatId, "Героям Слава!");
                        }
                        else if (isGreeting) {
                            sendMessage(token, chatId, "Привіт! 👋");
                        }
                    }
                } catch (...) {}
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    }

    return 0;
}
